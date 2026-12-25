// nm_render_scene.h -- Renderer-agnostic native C++ scene snapshot and Dual-Mode Renderer
// interface (Classic RT64 vs. Enhanced Native GPU).
//
// All structs here use plain host types (floats, 4x4 matrices, IDs, flags) with zero RDRAM
// addresses, zero big-endian byte-swapping, and zero F3DEX2 coupling. Classic RT64 mode
// continues submitting display lists through RT64 with zero overhead while Enhanced Native GPU
// mode (or diagnostic capture) consumes the authoritative native SceneFrame snapshot.
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

namespace nm::render {

enum class RenderBackendMode : std::uint8_t {
    ClassicRT64 = 0,     // Authentic WWF No Mercy via F3DEX2 display lists + RT64.
    EnhancedNative = 1,  // Modern native GPU renderer reading SceneFrame directly.
};

struct Vec3 {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

struct Mat4 {
    float m[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f,
    };
};

struct RenderCamera {
    Vec3 pos{};
    Vec3 target{};
    Vec3 up{ 0.0f, 1.0f, 0.0f };
    float fov_y_deg = 45.0f;
    float aspect = 16.0f / 9.0f;
    float near_z = 10.0f;
    float far_z = 10000.0f;
    std::int16_t area = 0;
    std::int16_t mode = 0;
    std::int16_t shot = 0;
    std::int16_t shake_offset = 0;
    bool valid = false;
};

inline constexpr std::size_t kWrestlerBoneCount = 19u;
inline constexpr std::size_t kMaxCapturedSkeletons = 32u;

struct RenderBone {
    Mat4 world{};
    Vec3 place{};
    bool valid = false;
};

struct RenderWrestler {
    std::int32_t slot = -1;
    std::uint16_t superstar_id = 0u;
    std::int32_t state = 0;
    Vec3 pos{};
    std::int32_t facing = 0;
    std::int16_t spirit = 0;
    std::uint8_t meter_flags = 0u;
    std::uint16_t match_flags = 0u;
    bool visible = false;
    std::uint32_t bones_valid_mask = 0u;
    std::array<RenderBone, kWrestlerBoneCount> bones{};
};

struct RenderProp {
    std::int32_t index = -1;
    std::int32_t kind = 0;
    std::int32_t holder = -1;
    std::uint16_t flags = 0u;
    Vec3 pos{};
    std::int32_t angle_x = 0;
    std::int32_t angle_y = 0;
    std::int32_t angle_z = 0;
    bool visible = false;
};

struct RenderRopeStrand {
    std::uint8_t side = 0u;
    std::uint8_t strand = 0u;
    std::int16_t kind = 0;
    std::int16_t frames = 0;
    float current_y = 0.0f;
    float current_z = 0.0f;
};

struct RenderArena {
    std::uint8_t venue_id = 0u;
    std::uint8_t venue_mode = 0u;
    std::int32_t match_area = 0;
    std::int32_t match_flags = 0;
    bool cage_active = false;
    bool has_announce_table = false;
    bool announce_table_broken = false;
    std::array<RenderRopeStrand, 12u> ropes{};
};

struct RenderEffect {
    std::int32_t kind = 0;
    Vec3 pos{};
    float scale = 1.0f;
    std::uint32_t color_rgba = 0xFFFFFFFFu;
    bool visible = false;
};

struct RenderWidget {
    std::int32_t id = -1;
    std::int16_t kind = 0;
    float x = 0.0f;
    float y = 0.0f;
    float scale_x = 1.0f;
    float scale_y = 1.0f;
    std::uint8_t alpha = 255u;
    bool visible = false;
};

struct SceneFrame {
    std::uint64_t frame_index = 0u;
    std::uint32_t match_phase = 0u;
    std::uint16_t match_frames = 0u;
    bool in_match = false;
    RenderCamera camera{};
    RenderArena arena{};
    std::vector<RenderWrestler> wrestlers;
    std::vector<RenderProp> props;
    std::vector<RenderEffect> effects;
    std::vector<RenderWidget> widgets;
};

class IRenderBackend {
public:
    virtual ~IRenderBackend() = default;
    virtual RenderBackendMode mode() const noexcept = 0;
    virtual const char* name() const noexcept = 0;
    virtual void on_frame_snapshot(const SceneFrame& frame) = 0;
};

// Lightweight double-buffered scene bridge between native C++ simulation and render backends.
// In default ClassicRT64 mode with no diagnostic capture, scene_capture_active() is false and
// all simulation hooks skip capture with a single relaxed atomic load.
class SceneBridge {
public:
    SceneBridge() {
        const char* env_mode = std::getenv("NM_RENDER_MODE");
        if (env_mode && (std::strcmp(env_mode, "enhanced") == 0 || std::strcmp(env_mode, "ENHANCED") == 0 ||
                         std::strcmp(env_mode, "aaa") == 0 || std::strcmp(env_mode, "AAA") == 0 ||
                         std::strcmp(env_mode, "1") == 0 || std::strcmp(env_mode, "2") == 0)) {
            mode_.store(static_cast<std::uint8_t>(RenderBackendMode::EnhancedNative), std::memory_order_relaxed);
            capture_enabled_.store(true, std::memory_order_relaxed);
        }
        const char* env_cap = std::getenv("NM_SCENE_CAPTURE");
        if (env_cap && env_cap[0] == '1') {
            capture_enabled_.store(true, std::memory_order_relaxed);
        }
        writing_.wrestlers.reserve(16u);
        writing_.props.reserve(8u);
        published_.wrestlers.reserve(16u);
        published_.props.reserve(8u);
    }

    RenderBackendMode active_mode() const noexcept {
        return static_cast<RenderBackendMode>(mode_.load(std::memory_order_relaxed));
    }

    void set_active_mode(RenderBackendMode m) noexcept {
        mode_.store(static_cast<std::uint8_t>(m), std::memory_order_release);
        if (m == RenderBackendMode::EnhancedNative) {
            capture_enabled_.store(true, std::memory_order_release);
        }
    }

    bool scene_capture_active() const noexcept {
        return capture_enabled_.load(std::memory_order_relaxed);
    }

    void set_capture_enabled(bool enabled) noexcept {
        capture_enabled_.store(enabled, std::memory_order_release);
    }

    void register_backend(IRenderBackend* backend) noexcept {
        std::lock_guard<std::mutex> lk(mtx_);
        backend_ = backend;
        if (backend_ && backend_->mode() == RenderBackendMode::EnhancedNative) {
            capture_enabled_.store(true, std::memory_order_release);
        }
    }

    // Called by arcade_bones.cpp (bones_apply) for each bone 0..18 of a wrestler slot.
    void record_wrestler_bone(int slot, int bone_idx, const float world_mtx[16], const float place[3]) noexcept {
        if (!scene_capture_active()) return;
        if (slot < 0 || static_cast<std::size_t>(slot) >= kMaxCapturedSkeletons) return;
        if (bone_idx < 0 || static_cast<std::size_t>(bone_idx) >= kWrestlerBoneCount) return;
        auto& sk = staged_bones_[static_cast<std::size_t>(slot)];
        auto& b = sk.bones[static_cast<std::size_t>(bone_idx)];
        std::memcpy(b.world.m, world_mtx, sizeof(b.world.m));
        b.place.x = place[0];
        b.place.y = place[1];
        b.place.z = place[2];
        b.valid = true;
        sk.valid_mask |= (1u << static_cast<unsigned>(bone_idx));
    }

    void set_announce_table_state(bool present, bool broken) noexcept {
        announce_present_.store(present, std::memory_order_relaxed);
        announce_broken_.store(broken, std::memory_order_relaxed);
    }

    SceneFrame& begin_publish() noexcept {
        writing_.wrestlers.clear();
        writing_.props.clear();
        writing_.effects.clear();
        writing_.widgets.clear();
        writing_.arena.has_announce_table = announce_present_.load(std::memory_order_relaxed);
        writing_.arena.announce_table_broken = announce_broken_.load(std::memory_order_relaxed);
        return writing_;
    }

    void attach_staged_bones(RenderWrestler& dst) noexcept {
        if (dst.slot < 0 || static_cast<std::size_t>(dst.slot) >= kMaxCapturedSkeletons) return;
        auto& sk = staged_bones_[static_cast<std::size_t>(dst.slot)];
        dst.bones_valid_mask = sk.valid_mask;
        if (sk.valid_mask != 0u) {
            dst.bones = sk.bones;
            sk.valid_mask = 0u;
        }
    }

    void finish_publish() {
        writing_.frame_index = ++frame_counter_;
        IRenderBackend* cb = nullptr;
        {
            std::lock_guard<std::mutex> lk(mtx_);
            published_ = writing_;
            cb = backend_;
        }
        if (cb) {
            cb->on_frame_snapshot(published_);
        }
    }

    void copy_latest(SceneFrame& out) const {
        std::lock_guard<std::mutex> lk(mtx_);
        out = published_;
    }

private:
    struct StagedSkeleton {
        std::uint32_t valid_mask = 0u;
        std::array<RenderBone, kWrestlerBoneCount> bones{};
    };

    std::atomic<std::uint8_t> mode_{ static_cast<std::uint8_t>(RenderBackendMode::ClassicRT64) };
    std::atomic<bool> capture_enabled_{ false };
    std::atomic<bool> announce_present_{ false };
    std::atomic<bool> announce_broken_{ false };
    std::uint64_t frame_counter_ = 0u;
    std::array<StagedSkeleton, kMaxCapturedSkeletons> staged_bones_{};
    SceneFrame writing_{};
    SceneFrame published_{};
    mutable std::mutex mtx_{};
    IRenderBackend* backend_ = nullptr;
};

inline SceneBridge& bridge() noexcept {
    static SceneBridge instance{};
    return instance;
}

inline RenderBackendMode active_mode() noexcept {
    return bridge().active_mode();
}

inline bool scene_capture_active() noexcept {
    return bridge().scene_capture_active();
}

inline void record_wrestler_bone(int slot, int bone_idx, const float world_mtx[16], const float place[3]) noexcept {
    bridge().record_wrestler_bone(slot, bone_idx, world_mtx, place);
}

inline void set_announce_table_state(bool present, bool broken) noexcept {
    bridge().set_announce_table_state(present, broken);
}

}  // namespace nm::render
