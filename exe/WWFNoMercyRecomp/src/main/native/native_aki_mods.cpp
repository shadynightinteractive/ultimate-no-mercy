// native_aki_mods.cpp -- native C++ implementations of the companion AKI utilities:
//   - aki_camera: F6 free-flying camera (mouse look, WASD/Space/Ctrl/Shift movement, wheel dolly)
//   - aki_cheats: GameShark / Action Replay cheat engine with Rev 0 -> Rev 1 translation
//   - aki_quickmatch: attract/demo quick-start and staged-venue area change helper
//   - func_80001580 override: QA / Lumberjack look-at camera + free-camera matrix hook
//
// Each utility reads its live configuration from recomp::mods::get_mod_config_value()
// (populated from the manifest-only bundled .nrm files and mods.json).

#include "native_aki_mods.h"
#include "native_logic_rt.h"
#include "lift_call.h"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "librecomp/mods.hpp"
#include "recompinput/recompinput.h"

#include <cmath>
#include <cstdint>
#include <string>

extern int arcade_key_down_native(int scancode);
extern "C" void func_80001E08(uint8_t* rdram, recomp_context* ctx);

namespace {

// True when addr lies inside the KSEG0 window that maps emulated RDRAM (0x80000000-0x81FFFFFF).
inline bool is_rdram(uint32_t addr) {
    return addr >= nm::consts::Memory::kRdramBase && addr < 0x82000000u;
}

constexpr float kPi = 3.14159265f;

// SDL scancodes matching aki_camera.
constexpr int kKeyA      = 4;
constexpr int kKeyD      = 7;
constexpr int kKeyS      = 22;
constexpr int kKeyW      = 26;
constexpr int kKeySpace  = 44;
constexpr int kKeyF6     = 63;
constexpr int kKeyLCtrl  = 224;
constexpr int kKeyLShift = 225;
constexpr int kKeyRCtrl  = 228;
constexpr int kKeyRShift = 229;

constexpr uint32_t kCameraMatrixAddr = nm::addr::camera_matrix;

// Reports whether the named mod is enabled; if the mod is not installed at all, returns fallback.
bool mod_enabled_or_default(const char* mod_id, bool fallback) {
    if (!recomp::mods::get_details_for_mod(mod_id).has_value()) {
        return fallback;
    }
    return recomp::mods::is_mod_enabled(mod_id);
}

// Reads a mod config value as an unsigned integer (doubles are truncated); fallback on any other type.
uint32_t cfg_u32(const char* mod_id, const char* key, uint32_t fallback) {
    const recomp::config::ConfigValueVariant v = recomp::mods::get_mod_config_value(mod_id, key);
    if (const auto* u = std::get_if<uint32_t>(&v)) {
        return *u;
    }
    if (const auto* d = std::get_if<double>(&v)) {
        return static_cast<uint32_t>(*d);
    }
    return fallback;
}

// Reads a mod config value as a double (integers are widened); fallback on any other type.
double cfg_double(const char* mod_id, const char* key, double fallback) {
    const recomp::config::ConfigValueVariant v = recomp::mods::get_mod_config_value(mod_id, key);
    if (const auto* d = std::get_if<double>(&v)) {
        return *d;
    }
    if (const auto* u = std::get_if<uint32_t>(&v)) {
        return static_cast<double>(*u);
    }
    return fallback;
}

// Reads a mod config value as a string; returns an empty string when the key is not a string.
std::string cfg_string(const char* mod_id, const char* key) {
    const recomp::config::ConfigValueVariant v = recomp::mods::get_mod_config_value(mod_id, key);
    if (const auto* s = std::get_if<std::string>(&v)) {
        return *s;
    }
    return {};
}

// ---------------------------------------------------------------------------
// aki_camera: F6 free-flying camera
// ---------------------------------------------------------------------------
namespace cam {

constexpr float kMoveSpeed      = 6.0f;
constexpr float kFastMultiplier = 4.0f;
constexpr float kLookSpeed      = 0.0025f;
constexpr float kPitchLimit     = 1.5f;
constexpr float kWheelStep      = 40.0f;
constexpr float kWheelGlide     = 0.25f;

using Mtx4 = float[4][4];

uint32_t saved_proj = 0;
uint32_t saved_view = 0;

uint32_t active = 0;
uint32_t toggle_was_down = 0;
uint32_t needs_capture = 0;
float eye[3] = { 0.0f, 0.0f, 0.0f };
float yaw = 0.0f;
float pitch = 0.0f;
float dolly = 0.0f;

// Wraps an angle in radians into the [-pi, pi] range.
float wrap_pi(float x) {
    while (x > kPi) x -= 2.0f * kPi;
    while (x < -kPi) x += 2.0f * kPi;
    return x;
}

// Fills m with the 4x4 identity matrix.
void mtx_identity(Mtx4 m) {
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            m[i][j] = (i == j) ? 1.0f : 0.0f;
        }
    }
}

// Row-major 4x4 matrix product: out = a * b (out must not alias a or b).
void mtx_mul(Mtx4 out, const Mtx4 a, const Mtx4 b) {
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            out[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + a[i][3] * b[3][j];
        }
    }
}

// Copies 16 consecutive floats from emulated memory at addr into a 4x4 matrix.
void mtx_load_rdram(Mtx4 out, uint32_t addr) {
    const P<f32> src = nm::ptr<f32>(addr);
    for (int i = 0; i < 16; i++) {
        out[i / 4][i % 4] = src[i];
    }
}

// Unit forward direction of the free camera derived from the current yaw and pitch.
void forward_vector(float f[3]) {
    const float cp = std::cosf(pitch);
    f[0] = std::sinf(yaw) * cp;
    f[1] = std::sinf(pitch);
    f[2] = std::cosf(yaw) * cp;
}

// Builds the free camera's movement basis: forward f, horizontal right r, and up u = r x f.
void move_axes(float f[3], float r[3], float u[3]) {
    forward_vector(f);
    r[0] = -std::cosf(yaw);
    r[1] = 0.0f;
    r[2] = std::sinf(yaw);
    u[0] = r[1] * f[2] - r[2] * f[1];
    u[1] = r[2] * f[0] - r[0] * f[2];
    u[2] = r[0] * f[1] - r[1] * f[0];
}

// Recovers the game camera's world position c and forward direction f from its view matrix.
void game_camera(const Mtx4 view, float c[3], float f[3]) {
    for (int k = 0; k < 3; k++) {
        c[k] = -(view[3][0] * view[k][0] + view[3][1] * view[k][1] + view[3][2] * view[k][2]);
        f[k] = -view[k][2];
    }
}

// Builds a right-handed look-at view matrix from eye point 'from' toward 'at' (world up = +Y).
// Falls back to identity when the two points coincide or the view direction is vertical.
void look_at(Mtx4 out, const float from[3], const float at[3]) {
    float f[3] = { at[0] - from[0], at[1] - from[1], at[2] - from[2] };
    float len = std::sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (len < 1e-6f) {
        mtx_identity(out);
        return;
    }
    for (int k = 0; k < 3; k++) f[k] /= len;
    float r[3] = { -f[2], 0.0f, f[0] };
    len = std::sqrtf(r[0] * r[0] + r[2] * r[2]);
    if (len < 1e-6f) {
        mtx_identity(out);
        return;
    }
    r[0] /= len;
    r[2] /= len;
    const float u[3] = {
        r[1] * f[2] - r[2] * f[1],
        r[2] * f[0] - r[0] * f[2],
        r[0] * f[1] - r[1] * f[0]
    };
    mtx_identity(out);
    for (int k = 0; k < 3; k++) {
        out[k][0] = r[k];
        out[k][1] = u[k];
        out[k][2] = -f[k];
    }
    out[3][0] = -(from[0] * r[0] + from[1] * r[1] + from[2] * r[2]);
    out[3][1] = -(from[0] * u[0] + from[1] * u[1] + from[2] * u[2]);
    out[3][2] = (from[0] * f[0] + from[1] * f[1] + from[2] * f[2]);
}

// Seeds the free camera (eye, yaw, pitch) from the game's current view matrix so the
// transition into free-fly starts exactly where the game camera was.
void capture_game_view(const Mtx4 view) {
    float f[3];
    game_camera(view, eye, f);
    yaw = std::atan2f(f[0], f[2]);
    pitch = std::atan2f(f[1], std::sqrtf(f[0] * f[0] + f[2] * f[2]));
}

// Writes the free camera's view matrix, looking one unit ahead of the eye along its forward vector.
void build_free_view(Mtx4 view) {
    float f[3];
    forward_vector(f);
    const float at[3] = { eye[0] + f[0], eye[1] + f[1], eye[2] + f[2] };
    look_at(view, eye, at);
}

// Turns the free camera on or off: grabs/releases the mouse, suppresses game keyboard input,
// discards any pending mouse motion, and on enable schedules a capture of the game view.
void set_active(uint32_t on) {
    active = on;
    recompinput::set_mouse_capture_requested(on != 0);
    recompinput::set_keyboard_suppressed(on != 0);
    float drop_dx = 0.0f, drop_dy = 0.0f;
    int32_t drop_wheel = 0;
    recompinput::take_raw_mouse_motion(&drop_dx, &drop_dy, &drop_wheel);
    if (on) {
        needs_capture = 1;
        dolly = 0.0f;
    }
}

// Per-frame free-camera update: handles the F6 toggle, then applies mouse look, keyboard
// movement and the smoothed mouse-wheel dolly to the camera eye.
void on_frame() {
    if (!mod_enabled_or_default("aki_camera", true)) {
        if (active) set_active(0);
        return;
    }
    const uint32_t toggle = static_cast<uint32_t>(arcade_key_down_native(kKeyF6));
    if (toggle && !toggle_was_down) {
        set_active(!active);
    }
    toggle_was_down = toggle;
    if (!active) {
        return;
    }

    // Drain mouse input every frame; ignore it until the game view has been captured.
    float dx = 0.0f, dy = 0.0f;
    int32_t wheel = 0;
    recompinput::take_raw_mouse_motion(&dx, &dy, &wheel);
    if (needs_capture) {
        return;
    }

    // Mouse look: yaw wraps, pitch is clamped short of straight up/down.
    const float sensitivity = kLookSpeed * static_cast<float>(cfg_double("aki_camera", "mouse_sensitivity", 100.0)) / 100.0f;
    const float invert = cfg_u32("aki_camera", "invert_y", 0u) ? -1.0f : 1.0f;
    yaw = wrap_pi(yaw - dx * sensitivity);
    pitch -= dy * sensitivity * invert;
    if (pitch > kPitchLimit) pitch = kPitchLimit;
    if (pitch < -kPitchLimit) pitch = -kPitchLimit;

    // Keyboard movement: W/S move along the camera up axis, A/D strafe, Space/Ctrl move along world Y,
    // Shift multiplies the speed.
    float f[3], r[3], u[3];
    move_axes(f, r, u);
    const float lift = static_cast<float>(arcade_key_down_native(kKeyW)) - static_cast<float>(arcade_key_down_native(kKeyS));
    const float strafe = static_cast<float>(arcade_key_down_native(kKeyD)) - static_cast<float>(arcade_key_down_native(kKeyA));
    const float rise = static_cast<float>(arcade_key_down_native(kKeySpace)) -
        static_cast<float>(arcade_key_down_native(kKeyLCtrl) | arcade_key_down_native(kKeyRCtrl));
    float speed = kMoveSpeed * static_cast<float>(cfg_double("aki_camera", "move_speed", 100.0)) / 100.0f;
    if (arcade_key_down_native(kKeyLShift) | arcade_key_down_native(kKeyRShift)) {
        speed *= kFastMultiplier;
    }

    // Wheel dolly: accumulate wheel steps and glide a fraction of the remainder forward each frame.
    dolly += static_cast<float>(wheel) * kWheelStep * speed / kMoveSpeed;
    const float step = dolly * kWheelGlide;
    dolly -= step;
    if (dolly > -0.5f && dolly < 0.5f) dolly = 0.0f;

    for (int k = 0; k < 3; k++) {
        eye[k] += (u[k] * lift + r[k] * strafe) * speed + f[k] * step;
    }
    eye[1] += rise * speed;
}

// Remembers the projection and view matrix addresses the game is about to combine this frame.
void on_build(uint32_t proj, uint32_t view) {
    saved_proj = proj;
    saved_view = view;
}

// After the game has built its camera matrix: if free-fly is active, replace the combined
// view x projection matrix in emulated memory with one built from the free camera.
void on_built() {
    if (!active || !is_rdram(saved_proj) || !is_rdram(saved_view)) {
        return;
    }
    Mtx4 view, proj, prod;
    mtx_load_rdram(view, saved_view);
    mtx_load_rdram(proj, saved_proj);
    if (needs_capture) {
        capture_game_view(view);
        needs_capture = 0;
    }
    build_free_view(view);
    mtx_mul(prod, view, proj);
    const P<f32> dst = nm::ptr<f32>(kCameraMatrixAddr);
    for (int i = 0; i < 16; i++) {
        dst[i] = prod[i / 4][i % 4];
    }
}

// QA and Lumberjack look-at view override (ported from mod/src/qa_camera.c).
// Reads eye (+4..+12) and target (+16..+24) from the camera record at cam_addr and overwrites the
// view matrix at view_addr with the matching look-at matrix; does nothing if they nearly coincide.
void apply_look_view(uint32_t cam_addr, uint32_t view_addr) {
    const P<f32> cam_rec = nm::ptr<f32>(cam_addr);
    const float ex = cam_rec[1];
    const float ey = cam_rec[2];
    const float ez = cam_rec[3];
    float lx = cam_rec[4] - ex;
    float ly = cam_rec[5] - ey;
    float lz = cam_rec[6] - ez;
    float n = std::sqrtf(lx * lx + ly * ly + lz * lz);
    if (n < 1e-3f) return;
    lx /= n; ly /= n; lz /= n;
    float rx = -lz;
    float ry = 0.0f;
    float rz = lx;
    n = std::sqrtf(rx * rx + ry * ry + rz * rz);
    if (n < 1e-3f) return;
    rx /= n; ry /= n; rz /= n;
    const float ux = ry * lz - rz * ly;
    const float uy = rz * lx - rx * lz;
    const float uz = rx * ly - ry * lx;
    const float v[16] = {
        rx, ux, -lx, 0.0f,
        ry, uy, -ly, 0.0f,
        rz, uz, -lz, 0.0f,
        -(rx * ex + ry * ey + rz * ez),
        -(ux * ex + uy * ey + uz * ez),
        (lx * ex + ly * ey + lz * ez),
        1.0f
    };
    const P<f32> dst = nm::ptr<f32>(view_addr);
    for (int i = 0; i < 16; i++) {
        dst[i] = v[i];
    }
}

}  // namespace cam

// ---------------------------------------------------------------------------
// aki_cheats: GameShark / Action Replay engine (WWF No Mercy Rev 1)
// ---------------------------------------------------------------------------
namespace cheats {

constexpr int kMaxCodes = 256;
constexpr int kMaxText = 4096;
constexpr uint32_t kReloadInterval = 30;
constexpr uint32_t kRdramStart = nm::consts::Memory::kRdramBase;
constexpr uint32_t kRdramEnd   = nm::consts::Memory::kRdramWatchEnd;

struct Code {
    uint32_t code;
    uint16_t value;
};

struct Preset {
    const char* id;
    const char* codes;
};

constexpr Preset kPresets[] = {
    { "unlock_everything",      "50000B02 0000 810BD910 FFFF" },
    { "max_championship_money", "81097EDA FFFF" },
};
constexpr int kNumPresets = static_cast<int>(sizeof(kPresets) / sizeof(kPresets[0]));

Code codes[kMaxCodes];
int num_codes = 0;
uint32_t frames_until_reload = 0;
uint32_t last_state_hash = 0;
bool loaded = false;

// Value of one hexadecimal digit, or -1 if c is not a hex digit.
int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

// 32-bit FNV-1a hash of a NUL-terminated string (used to detect config changes).
uint32_t hash_text(const char* s) {
    uint32_t h = 2166136261u;
    for (; *s != '\0'; s++) {
        h = (h ^ static_cast<uint8_t>(*s)) * 16777619u;
    }
    return h;
}

// True for the conditional code types D0/D1 (equal) and D2/D3 (not equal).
bool is_conditional(uint32_t type) {
    return type == 0xD0u || type == 0xD1u || type == 0xD2u || type == 0xD3u;
}

// True for the 8-bit (80/A0) and 16-bit (81/A1) memory write code types.
bool is_write(uint32_t type) {
    return type == 0x80u || type == 0x81u || type == 0xA0u || type == 0xA1u;
}

// Shifts a Rev 0 code address down by 0x1530 to its Rev 1 location, keeping the type byte.
// Returns false (code left untouched) when the address is outside the relocatable range.
bool translate_rev0(uint32_t* code) {
    const uint32_t addr = kRdramStart | (*code & 0x00FFFFFFu);
    if (addr < 0x80040000u || addr >= nm::addr::overlay_e_vram) {
        return false;
    }
    *code = (*code & 0xFF000000u) | ((addr - 0x1530u) & 0x00FFFFFFu);
    return true;
}

// Parses free-form text into "AAAAAAAA VVVV" address/value pairs and appends them to the code table.
// When translate is set, addresses are converted from Rev 0; codes that cannot be converted are
// dropped together with the conditional/repeater line they belong to.
void parse_codes(const char* text, bool translate) {
    const int start = num_codes;
    int count = start;
    bool drop_next = false;
    const char* p = text;

    // Each pass reads one code: two runs of hex digits separated by any non-hex characters.
    while (*p != '\0' && count < kMaxCodes) {
        uint32_t parts[2] = { 0, 0 };
        int lengths[2] = { 0, 0 };
        int n = 0;
        while (n < 2 && *p != '\0') {
            while (*p != '\0' && hex_value(*p) < 0) p++;
            if (*p == '\0') break;
            uint32_t v = 0;
            int len = 0;
            // A run longer than 8 digits is split so "AAAAAAAAVVVV" also parses.
            while (hex_value(*p) >= 0) {
                if (len == 8 && n == 0) {
                    parts[0] = v;
                    lengths[0] = 8;
                    n = 1;
                    v = 0;
                    len = 0;
                }
                v = (v << 4) | static_cast<uint32_t>(hex_value(*p));
                len++;
                p++;
            }
            parts[n] = v;
            lengths[n] = len;
            n++;
        }
        if (n < 2) break;
        if (lengths[0] != 8 || lengths[1] > 4) continue;

        // Filter and translate the code before storing it.
        uint32_t code = parts[0];
        const uint32_t type = code >> 24;

        if (drop_next) {
            drop_next = false;
            continue;
        }
        if (!is_write(type) && !is_conditional(type) && type != 0x50u) {
            continue;
        }
        // Untranslatable: also skip the line a conditional guards, and retract a preceding
        // repeater/conditional that was waiting for this line.
        if (translate && type != 0x50u && !translate_rev0(&code)) {
            if (is_conditional(type)) drop_next = true;
            if (count > start && ((codes[count - 1].code >> 24) == 0x50u || is_conditional(codes[count - 1].code >> 24))) {
                count--;
            }
            continue;
        }
        codes[count].code = code;
        codes[count].value = static_cast<uint16_t>(parts[1]);
        count++;
    }
    num_codes = count;
}

// Rebuilds the code table from the enabled presets plus the custom code text, but only when
// the configuration (text, preset toggles, code version) has actually changed.
void reload_codes() {
    const bool translate = cfg_u32("aki_cheats", "code_version", 1u) == 1u;
    uint32_t enabled = 0;
    for (int i = 0; i < kNumPresets; i++) {
        if (cfg_u32("aki_cheats", kPresets[i].id, 0u)) {
            enabled |= 1u << i;
        }
    }

    std::string text = cfg_string("aki_cheats", "codes");
    if (text.size() > static_cast<size_t>(kMaxText)) {
        text.resize(static_cast<size_t>(kMaxText));
    }

    const uint32_t h = hash_text(text.c_str()) ^ (enabled * 2654435761u) ^ static_cast<uint32_t>(translate);
    if (loaded && h == last_state_hash) {
        return;
    }
    loaded = true;
    last_state_hash = h;

    num_codes = 0;
    for (int i = 0; i < kNumPresets; i++) {
        if (enabled & (1u << i)) {
            parse_codes(kPresets[i].codes, false);
        }
    }
    parse_codes(text.c_str(), translate);
}

// True when [addr, addr + size) lies inside the 8 MB of emulated RDRAM.
bool in_rdram_range(uint32_t addr, uint32_t size) {
    return addr >= kRdramStart && addr + size <= kRdramEnd;
}

// Performs one code write: a byte for types 80/A0, otherwise a 16-bit value at the even address.
void write_value(uint32_t type, uint32_t addr, uint32_t value) {
    if (type == 0x80u || type == 0xA0u) {
        if (in_rdram_range(addr, 1u)) nm::ref<u8>(addr) = static_cast<u8>(value);
    } else {
        addr &= ~1u;
        if (in_rdram_range(addr, 2u)) nm::ref<u16>(addr) = static_cast<u16>(value);
    }
}

// Evaluates a conditional code against memory: D0/D1 test for equality, D2/D3 for inequality
// (D0/D2 compare a byte, D1/D3 a 16-bit value). Out-of-range addresses evaluate false.
bool condition_holds(uint32_t type, uint32_t addr, uint32_t value) {
    uint32_t current = 0;
    if (type == 0xD0u || type == 0xD2u) {
        if (!in_rdram_range(addr, 1u)) return false;
        current = static_cast<u8>(nm::ref<u8>(addr));
        value &= 0xFFu;
    } else {
        addr &= ~1u;
        if (!in_rdram_range(addr, 2u)) return false;
        current = static_cast<u16>(nm::ref<u16>(addr));
    }
    return (type == 0xD0u || type == 0xD1u) ? (current == value) : (current != value);
}

// Runs the whole code table once: conditionals skip the next code when false, type 50 repeats
// the following write (count, address step, value step), everything else is a plain write.
void apply_codes() {
    for (int i = 0; i < num_codes; i++) {
        const uint32_t type = codes[i].code >> 24;
        const uint32_t addr = kRdramStart | (codes[i].code & 0x00FFFFFFu);
        const uint32_t value = codes[i].value;

        if (is_conditional(type)) {
            if (!condition_holds(type, addr, value)) i++;
        } else if (type == 0x50u) {
            if (i + 1 >= num_codes) break;
            const uint32_t count = (codes[i].code >> 8) & 0xFFu;
            const uint32_t step = codes[i].code & 0xFFu;
            const uint32_t next_type = codes[i + 1].code >> 24;
            const uint32_t next_addr = kRdramStart | (codes[i + 1].code & 0x00FFFFFFu);
            const uint32_t next_value = codes[i + 1].value;
            if (is_write(next_type)) {
                for (uint32_t k = 0; k < count; k++) {
                    write_value(next_type, next_addr + k * step, next_value + k * value);
                }
            }
            i++;
        } else {
            write_value(type, addr, value);
        }
    }
}

// Per-frame cheat tick: re-reads the configuration every 30 frames and applies all codes.
void on_frame() {
    if (!mod_enabled_or_default("aki_cheats", true)) {
        return;
    }
    if (frames_until_reload == 0) {
        reload_codes();
        frames_until_reload = kReloadInterval;
    }
    frames_until_reload--;
    apply_codes();
}

}  // namespace cheats

// ---------------------------------------------------------------------------
// aki_quickmatch: attract/demo quick-start helper (WWF No Mercy Rev 1)
// ---------------------------------------------------------------------------
namespace qm {

constexpr int32_t  kIdleLimit      = 900;
constexpr uint32_t kDemoFlag       = nm::consts::MatchFlags::kBit2000000;
constexpr int32_t  kDemoMode       = -6;
constexpr int      kStagedFirst    = nm::consts::Area::kFirstBackstageArea;
constexpr int      kStagedEnd      = 20;
constexpr int      kStagedParent   = nm::consts::Area::kRingToBackstageDelta;
constexpr int      kAreaDelay      = 45;
constexpr int      kCategories     = 9;

constexpr uint8_t kVenueIds[25] = {
    0, 1, 2, 3, 4, 5, 6, 7, 8, 9,
    10, 11, 12, 13, 14, 15, 16, 17, 18, 19,
    20, 21, 22, 23, 24
};
constexpr uint8_t kLengthIds[7] = { 0, 7, 8, 6, 1, 2, 4 };

int pending_area = -1;

// True when the quick-match mod is installed, enabled, and its "enabled" option is on.
bool enabled() {
    if (!mod_enabled_or_default("aki_quickmatch", false)) {
        return false;
    }
    return cfg_u32("aki_quickmatch", "enabled", 0u) != 0u;
}

// During the skippable intro sequence, advances the front end to mode 1 so the intro is skipped.
void on_intro() {
    if (!enabled()) return;
    if (static_cast<s32>(nm::front_end_mode()) == 0 &&
        static_cast<s32>(nm::front_end_sequence()) == 0 &&
        static_cast<s32>(nm::intro_skippable()) != 0) {
        nm::front_end_mode() = 1;
    }
}

// On the title screen, pushes the idle timer to just before the attract limit and sets the
// attract counter so the next demo is the configured match category (or the next even slot).
void on_title() {
    if (!enabled()) return;
    const int32_t timer = nm::title_idle();
    if (timer < 0) return;
    if (timer < kIdleLimit - 1) {
        nm::title_idle() = kIdleLimit - 1;
    }
    const int option = static_cast<int>(cfg_u32("aki_quickmatch", "match", 0u));
    int counter = static_cast<int>(static_cast<u8>(nm::attract_counter()));
    if (option > 0 && option <= kCategories) {
        counter = (option - 1) * 2;
    } else {
        if (counter & 1) counter++;
        if (counter >= kCategories * 2) counter = 0;
    }
    nm::attract_counter() = static_cast<u8>(counter);
}

// After the demo match is set up, applies the configured venue. Staged areas (ids 10-19) start
// in their parent venue and are remembered in pending_area for a later area change.
void after_demo_setup() {
    if (!enabled()) return;
    const int opt = static_cast<int>(cfg_u32("aki_quickmatch", "venue", 0u));
    const int id = (opt > 0 && opt <= static_cast<int>(sizeof(kVenueIds))) ? static_cast<int>(kVenueIds[opt - 1]) : -1;
    pending_area = -1;
    if (id >= 0) {
        const int start = (id >= kStagedFirst && id < kStagedEnd) ? (id - kStagedParent) : id;
        nm::match_venue() = static_cast<u8>(start);
        if (start != id) {
            pending_area = id;
        }
    }
}

// Per-frame: once the demo match has run for 45 frames and no area change or fade is in
// progress, requests the pending staged-area change.
void on_frame() {
    if (pending_area < 0) return;
    if (!enabled()) {
        pending_area = -1;
        return;
    }
    if (static_cast<s32>(nm::front_end_mode()) != kDemoMode) {
        return;
    }
    const int frames = static_cast<int>(static_cast<u16>(nm::match_frames()));
    const bool busy = (static_cast<s16>(nm::area_change_pending()) != 0) || (static_cast<s8>(nm::match_fading_in()) != 0);
    if (frames >= kAreaDelay && frames < 0x8000 && !busy) {
        nm::match_wanted_area() = pending_area;
        nm::area_change_target() = pending_area;
        nm::area_change_pending() = 1;
        pending_area = -1;
    }
}

// After match init for a demo match, overrides the time limit with the configured length option.
void after_match_init() {
    if (!enabled() || (static_cast<u32>(static_cast<s32>(nm::match_flags())) & kDemoFlag) == 0u) return;
    const int opt = static_cast<int>(cfg_u32("aki_quickmatch", "length", 0u));
    if (opt >= 0 && opt < static_cast<int>(sizeof(kLengthIds))) {
        nm::time_limit() = static_cast<s8>(kLengthIds[opt]);
    }
}

}  // namespace qm

}  // namespace

namespace native {

// Public entry points: thin wrappers that forward engine hooks to the camera, cheat and
// quick-match utilities above.
void aki_camera_on_frame() { cam::on_frame(); }
void aki_camera_on_build(uint32_t proj, uint32_t view) { cam::on_build(proj, view); }
void aki_camera_on_built() { cam::on_built(); }

// Per-frame cheat engine tick.
void aki_cheats_on_frame() { cheats::on_frame(); }

// Quick-match hooks for the intro, title screen, demo setup, per-frame tick and match init.
void aki_qm_on_intro() { qm::on_intro(); }
void aki_qm_on_title() { qm::on_title(); }
void aki_qm_after_demo_setup() { qm::after_demo_setup(); }
void aki_qm_on_frame() { qm::on_frame(); }
void aki_qm_after_match_init() { qm::after_match_init(); }

// Native override of func_80001580 (view x projection -> 0x80062BA8):
// applies QA camera or Lumberjack intro camera if active, calls func_80001E08,
// then runs aki_camera free-fly override if active.
void hooks_camera_build(int32_t arg1, int32_t arg2) {
    const uint32_t proj = static_cast<uint32_t>(arg1);
    const uint32_t view = static_cast<uint32_t>(arg2);
    cam::on_build(proj, view);

    const uint32_t qa_cam = logic_qa_cam_addr();
    const uint32_t lj_cam = lumberjack_cam_addr();
    if (is_rdram(view)) {
        if (is_rdram(qa_cam) && static_cast<f32>(nm::ref<f32>(qa_cam)) != 0.0f) {
            cam::apply_look_view(qa_cam, view);
        } else if (is_rdram(lj_cam) && static_cast<f32>(nm::ref<f32>(lj_cam)) != 0.0f) {
            cam::apply_look_view(lj_cam, view);
        }
    }

    (void)native::nm_mtx_mul_f(arg2, arg1, static_cast<int32_t>(kCameraMatrixAddr));

    cam::on_built();
}

}  // namespace native
