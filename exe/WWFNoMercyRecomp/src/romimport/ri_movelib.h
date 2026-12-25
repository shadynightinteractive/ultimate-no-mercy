// ri_movelib.h (phase3, 2026-11-19): the move libraries -- the source games' own move animations and their records, in
// No Mercy's form, which imported wrestlers' moves play (content\movelib_revenge.bin, movelib_wm2000.bin).
//   movelib_revenge: the C++ twin of tools\romimport\movelib_rev.py (the Revenge ROM + the No Mercy ROM + our frozen index
//                    tools\handlers\handlers\revenge\library_index.json: IDs, base moves, Revenge file numbers).
#pragma once
#include "ri_roms.h"
#include <functional>
#include <map>
#include <optional>

namespace ri {

// The library's bytes, or empty when the Revenge (or No Mercy) ROM isn't there.
Bytes movelib_revenge(Roms& R, const fs::path& library_index_json);
// Dedicated 1-person Revenge taunt library (content\movelib_revenge_taunts.bin) for Revenge-only or
// stage/ring-only taunt animations played in standing/apron/corner taunt slots without altering
// movelib_revenge.bin's pinned move_lib.h count & stamp.
Bytes movelib_revenge_taunts(Roms& R, const fs::path& ri_data_dir);

// Python's Counter.most_common(1)[0][0] over (value, count) pairs kept in first-insertion order: the largest count, the
// first inserted among equals.
template <class K> struct OrderedCounter {
    std::vector<std::pair<K, long>> items;
    void add(const K& k, long n = 1) {
        for (auto& it : items) if (it.first == k) { it.second += n; return; }
        items.push_back({ k, n });
    }
    const K& most() const {
        size_t best = 0;
        for (size_t i = 1; i < items.size(); i++) if (items[i].second > items[best].second) best = i;
        return items[best].first;
    }
};

// gen/revanims.py byte0_table: Revenge's first byte of an animation -> No Mercy's (the most usual over the animations both
// games have, the rest of the file the same).
std::map<uint8_t, uint8_t> byte0_table(const RomFiles& NM, const RomFiles& RV);
// gen/revanims.py rec_conv: a Revenge animation record (36 bytes, file 0x20F, from file 0xE39) as No Mercy's (file 0x2BF):
// byte by byte through the most usual mapping over the animations both games have, the frames kept, the sounds by their
// own mapping (and our REC_SOUND: Nash's jackknife's thud).
struct RecConv {
    Bytes RT;
    std::vector<std::map<uint8_t, uint8_t>> conv;
    std::map<uint8_t, uint8_t> snd;
    Bytes rec(uint32_t f) const;          // REC(f): the record of Revenge animation file f, No Mercy's
};
// Learns the mappings from the two games' files.
RecConv rec_conv(const RomFiles& NM, const RomFiles& RV);

// Synchronizes a Revenge delayed-start 0xC0 grapple combo strike defender animation (where Revenge starts fd at impact
// frame W = recA[3] while No Mercy starts fa and fd simultaneously at frame 0): prepends P = (W + 1) / 2 copies of fd's
// first keyframe (shift = 2 * P ticks), updates fd's frame count header, and shifts recD's frame/sound timestamps by +shift.
// Returns the number of prepended keyframes P (0 if the pair does not use Revenge's delayed-start hit reaction).
int rev_sync_delayed_fd(const RomFiles& RV, uint32_t fa, uint32_t fd, Bytes& dd, Bytes& recD);

// ---- (worldtour, 2026-12-01) World Tour's animations as No Mercy plays them: movelib_wt.py Conv, line for line -------------
// Rules and addresses from handlers\worldtour\moves.json; the maps learned on the twins (the World Tour animations whose bytes
// past byte 0 equal a No Mercy animation's) every time, from the two ROMs.
class WtAnimConv {
public:
    WtAnimConv(const RomFiles& NM, const RomFiles& WT, const fs::path& moves_json, const std::string& game = "worldtour");
    // World Tour animation file f -> (its bytes, its 36-byte record) as No Mercy plays it
    std::pair<Bytes, Bytes> operator()(uint32_t f) const;
    struct Cand { uint32_t g; int kind; char cls; const uint8_t* key; };
private:
    const RomFiles *NM_, *WT_;
    uint32_t W0_ = 0, WRB_ = 0, N0_ = 0, NN_ = 0;
    const Bytes *WR_ = nullptr, *NR_ = nullptr;
    std::vector<int> map_bytes_;
    std::map<int, int> neutral_;
    std::optional<std::pair<int, int>> hand_;
    std::map<uint32_t, uint32_t> X_;                      // (the twins: World Tour file -> its No Mercy file)
    std::map<int, int> KIND_, HI_, SND_;
    std::map<int, std::map<int, int>> BMAP_;
    std::vector<Cand> cands_;
    const uint8_t* wrec(uint32_t f) const { return WR_->data() + WRB_ * (f - W0_); }
    const uint8_t* nrec(uint32_t g) const { return NR_->data() + 36 * (g - N0_); }
    int nearest(const uint8_t* kk, char cls) const;
    Bytes record(uint32_t f) const;
};

// A library file (NMMOVLIB 1, movelib_rev.py build's layout) of rows in order: one copy of each animation, a pair two in a
// row, a block in a row (a hold's 8, a carry's 4), a row's further roles after every other animation (the "NMLIBX01"
// extension), a block that isn't 8 long named with its length (the "NMLIBX02" extension after it).
struct LibRow { std::string id; uint32_t base = 0, ground = 0, fa = 0, fd = 0; std::vector<uint32_t> cont, fx; };
// The library file's bytes; conv gives an animation file's (bytes, record) as No Mercy plays it.
Bytes movelib_bytes(const std::vector<LibRow>& rows, const std::function<std::pair<Bytes, Bytes>(uint32_t)>& conv);

}  // namespace ri
