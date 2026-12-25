// wwe13_excite -- WWE '13's crowd motion chooser (see wwe13_excite.h). Each function is the one at the main.dol address in
// its comment, in its order of work and of random numbers; tools/wwe13/excite.py is the developer twin.
#include "wwe13_excite.h"
#include <algorithm>
#include "wwe13_arena.h"

namespace wwe13_excite {
namespace {

using Bytes = std::vector<uint8_t>;

struct Dol {                                                          // (as wwe13_crowd's: the program's sections)
    const Bytes& d;
    uint32_t off[18], addr[18], size[18];
    explicit Dol(const Bytes& b) : d(b) {
        for (int i = 0; i < 18; i++) { off[i] = be(4 * i); addr[i] = be(0x48 + 4 * i); size[i] = be(0x90 + 4 * i); }
    }
    uint32_t be(size_t p) const { return p + 4 <= d.size() ? uint32_t(d[p]) << 24 | uint32_t(d[p + 1]) << 16 | uint32_t(d[p + 2]) << 8 | d[p + 3] : 0; }
    const uint8_t* at(uint32_t a, uint32_t n) const {
        for (int i = 0; i < 18; i++)
            if (size[i] && addr[i] <= a && a + n <= addr[i] + size[i] && size_t(off[i]) + (a - addr[i]) + n <= d.size()) return d.data() + off[i] + (a - addr[i]);
        return nullptr;
    }
};

// A value's low byte read as a signed number.
int s8(int x) { x &= 0xFF; return x & 0x80 ? x - 0x100 : x; }
// Integer division rounding toward zero, as the console's divide instruction
// does.
int32_t cdiv(int32_t a, int32_t b) { return a / b; }                  // divw (C++ divides toward zero, as divw)
// The remainder of a division that rounds toward zero (the sign follows the
// dividend).
int32_t cmod(int32_t a, int32_t b) { return a - (a / b) * b; }
// Whether a motion ID is one of the long cheers.
bool busy(int id) { return id == 14006 || id == 14007; }             // 80115BB0: the long cheers

}  // namespace

// Reads the crowd excitement tables from the game's program and from the
// audience pack's control part. why says what was missing.
bool read_tables(const Bytes& dol, const Bytes& aud, Tables& t, std::string& why) {
    const Dol d(dol);
    const uint8_t* cr = d.at(0x80876B7C, 35);
    const uint8_t* sd = d.at(0x80862E30, 256);
    if (!cr || !sd) { why = "main.dol has no crowd tables (not WWE '13 USA?)"; return false; }
    std::copy(cr, cr + 35, t.crowd.begin());
    std::copy(sd, sd + 256, t.seed.begin());
    const auto es = wwe13_arena::pack_entries(aud, "AUDE", "CTRL");
    if (es.empty() || es[0].first + es[0].second > aud.size()) { why = "audience.pac has no AUDE/CTRL"; return false; }
    const Bytes ctrl(aud.begin() + std::ptrdiff_t(es[0].first), aud.begin() + std::ptrdiff_t(es[0].first + es[0].second));
    if (ctrl.size() < 4 || ctrl[0] != 'P' || ctrl[1] != 'A' || ctrl[2] != 'C' || ctrl[3] != 'H') { why = "AUDE/CTRL is not a PACH"; return false; }
    for (const auto& [id, c] : wwe13_arena::pach_parts(ctrl)) {
        if (id != 0) continue;
        if (c.size() < 0x4A) { why = "AUDE/CTRL's first part is short"; return false; }
        for (int j = 0; j < 4; j++) { t.thr_a[size_t(j)] = s8(c[size_t(j)]); t.thr_b[size_t(j)] = s8(c[size_t(4 + j)]); }
        std::copy(c.begin() + 8, c.begin() + 24, t.level.begin());
        t.cats.assign(c.begin() + 24, c.end());
        return true;
    }
    why = "AUDE/CTRL has no part 0";
    return false;
}

// ---- WWE '13's random numbers ------------------------------------------------------------------------------------------
int32_t Rng::lcg() {                                                  // 801134B4
    seed = (seed & 0xFFFFu) * 0x343FDu + 0x269EC3u;
    return int32_t(uint32_t(int32_t(seed) >> 16) * 0xFFFFu);
}
// A random value from 0 to 255 (or its negative counterpart, as the remainder
// has it) from the generator.
int32_t Rng::lcg256() { return cmod(lcg(), 256); }                    // 801134E8
// Seeds the generator and fills its four tables of 256 random values, drawn
// in the game's order.
void Rng::make(uint8_t seed_byte) {                                   // 80113518
    seed = seed_byte;
    c = {};
    for (int i = 0; i < 256; i++) t[0][size_t(i)] = uint8_t(cmod(lcg(), 7) + 3);
    for (int i = 0; i < 256; i++) t[1][size_t(i)] = cmod(lcg(), 60) == 0 ? 1 : 0;
    for (int i = 0; i < 256; i++) { t[2][size_t(i)] = uint8_t(lcg256()); t[3][size_t(i)] = uint8_t(lcg256()); }
}
// The next value from one of the four tables, each of which has its own
// cursor.
uint8_t Rng::next(int k) {
    const uint8_t v = t[size_t(k)][c[size_t(k)]];
    c[size_t(k)]++;
    return v;
}

// ---- the chooser -------------------------------------------------------------------------------------------------------
Excite::Excite(const Tables& t, std::function<const wwe13_motion::Motion*(int, int, int)> find) : t_(t), find_(std::move(find)) {
    for (int j = 0; j < 6; j++) eb(0xFE + j) = 0xFF;
}

// Gives a crowd body a new motion. A motion ID of zero is only noted, since
// the game applies only a real motion.
void Excite::set(int i, int id, int sub) {                           // 80115A50 -> 80119828 -> 80102014 + 80102AE4
    Body& b = body[size_t(i)];
    if ((id & 0xFFFF) == 0) { sets.push_back({ tick, i, 0, sub }); return; }   // 80102AE4 applies only a motion that isn't 0
    b.id = id & 0xFFFF; b.sub = sub & 0xFF; b.a = 0;
    b.count = 0; b.frame = 0;
    b.motion = find_(b.id, b.sub, b.a);
    sets.push_back({ tick, i, b.id, b.sub });
    if (on_set) on_set(i);
}

// Counts a finished play of a body's motion and says whether it has now
// played often enough to move on; the long cheers and one group of motions
// play more than once.
bool Excite::played(Body& b) {                                        // 8011363C / 80113F84
    int lim = 0;
    if (busy(b.id)) lim = 2;
    else if (b.id >= 14500 && b.id < 14506) lim = b.sub != 3 ? 2 : 0;
    if (b.count > lim) { b.count = 0; return true; }
    return false;
}

// One tick for the six crowd bodies: advances each one's motion as the game
// does.
void Excite::bodies() {                                               // 80104C60 -> 80102778: one block a body
    tick++;
    for (int i = 0; i < 6; i++) {
        Body& b = body[size_t(i)];
        if (!b.motion) continue;
        int idx = b.frame >> 1;
        if (uint32_t(idx) >= b.motion->entry.frames) { b.frame = 0; idx = 0; }
        for (int guard = 0; guard < 8; guard++) {                     // 8073C5CC: a jump plays its block at once
            b.frame = idx * 2 + 2;
            int jump = -1;
            for (const auto& c : b.motion->cmds) {
                if (c[0] != idx) continue;
                if (c[1] == 7) { b.count++; plays.push_back({ tick, i }); }
                else { jump = c[2]; break; }
            }
            if (jump < 0 || uint32_t(jump) > b.motion->entry.frames) break;
            idx = jump;
        }
    }
}

// One update of the six bodies' controllers: decides, per body, whether it is
// time for a new motion and which.
void Excite::update() {                                               // 8011429C, mode 1: 80115098
    if (heat_mode_) {
        static constexpr int kMinSignHoldTicks = 135;                 // ~4.5s minimum sign hold before lowering
        for (int i = 0; i < 6; i++) {
            Body& b = body[size_t(i)];
            Ctl& c = ctl[size_t(i)];
            if (busy(b.id)) sign_age_[size_t(i)]++;
            else sign_age_[size_t(i)] = 0;
            // Staggered sign/cheer promotion queue: triggers smoothly across groups instead of all on frame 0
            if (pend_id_[size_t(i)] > 0) {
                if (pend_delay_[size_t(i)] > 0) {
                    pend_delay_[size_t(i)]--;
                } else {
                    const int id = pend_id_[size_t(i)];
                    pend_id_[size_t(i)] = 0;
                    c.st = 0; c.n = 0; c.idle = id; c.saved = id;
                    if (b.id != id) set(i, id, i);
                }
            }
            // Deferred cool-down: once a sign group has held its sign for >= 4.5s, allow it to lower gracefully
            if (lower_id_[size_t(i)] > 0 && (!busy(b.id) || sign_age_[size_t(i)] >= kMinSignHoldTicks)) {
                const int id = lower_id_[size_t(i)];
                lower_id_[size_t(i)] = 0;
                c.st = 0; c.n = 0; c.idle = id; c.saved = id;
                if (b.id != id) set(i, id, i);
            }
        }
    }
    for (int i = 0; i < 6; i++) {
        Ctl& c = ctl[size_t(i)];
        Body& b = body[size_t(i)];
        const int cur = b.id, sub460 = b.r460;
        if (busy(cur)) {
            if (!played(b)) continue;
            if (c.st == 4) {
                c.n--;
                if (c.n > 0) set(i, cur, i);
                else { c.st = 0; set(i, c.saved, i); }
            } else {
                set(i, c.saved, i);
            }
            continue;
        }
        if (c.st == 1) {
            if (played(b)) { set(i, c.react, i); c.st = 2; }
        } else if (c.st == 2) {
            if (played(b)) { c.st = 0; set(i, c.saved, i); }
        } else if (c.st == 3) {
            if (played(b)) {
                if (c.n != 0) c.n--;
                if (c.n != 0) set(i, cur, sub460);
            }
            if (c.n == 0) { c.st = 0; set(i, c.saved, i); }
        }
    }
}

// A reaction from the crowd: some of the bodies that aren't in a long cheer
// are given a reaction motion, how many depending on the kind and the
// percentage.
void Excite::reaction(int kind, int param, int pct) {                 // 80115628
    int n = 0;
    for (const Body& b : body) n += busy(b.id) ? 0 : 1;
    if (n == 0) return;
    int k;
    if (pct != 0) {
        k = pct >= 100 ? n : cdiv(n * cdiv(pct, 10), 10);
    } else {
        k = n;
        if (kind == 1 || kind == 4) k = cdiv(n * 3, 10);
        else if (kind == 2 || kind == 5) k = cdiv(n * 7, 10);
    }
    if (k == 0) return;
    std::array<uint8_t, 7> flag{};
    for (int j = 0; j < k && j < 7; j++) flag[size_t(j)] = 1;
    for (int r = 0; r < 6; r++) {
        const int a = cmod(rng.next(3), n), c = cmod(rng.next(3), n);
        std::swap(flag[size_t(a)], flag[size_t(c)]);
    }
    size_t p = 0;
    for (int i = 0; i < 6; i++) {
        Ctl& c = ctl[size_t(i)];
        Body& b = body[size_t(i)];
        if (busy(b.id)) continue;
        if (kind != 0 && flag[p] == 0) { p++; continue; }
        int sub = i, id = 0;
        p++;
        if (kind >= 0 && kind <= 15) {
            if (kind == 0) { c.st = 3; param = 0; c.n = 0; b.count = 0; }
            else if (kind == 1 && heat_mode_ && (b.id == 14001 || b.id == 14002 || c.idle == 14001)) id = 14002; // seated clap/cheer in calm state!
            else if (kind <= 3) id = 14005;
            else if (kind <= 6) id = 14009;
            else if (kind <= 13) { id = 14030 + kind - 7; sub = cmod(rng.next(3), 3); }
            else { id = 14037 + kind - 14; sub = 0; }
        }
        if (id > 0) {
            b.count = 0;
            c.saved = c.idle; c.react = id;
            if (param != 0) { c.n = s8(param); c.st = 3; }
            else if (heat_mode_) { c.n = 1; c.st = 3; }
            else c.st = 1;
            set(i, id, sub);
        }
    }
}

// A burst of cheering for all six bodies, except in game mode 1.
void Excite::burst(int flag) {                                        // 80115480
    if (game_mode == 1) return;
    for (int i = 0; i < 6; i++) {
        Ctl& c = ctl[size_t(i)];
        Body& b = body[size_t(i)];
        if (flag != 0) {
            int id = 14003, bz = 0;
            switch (s8(eb(0xFE + i))) {
            case 0: id = 14005; break;
            case 1: id = 14004; break;
            case 2: id = 14002; break;
            case 5: id = 14009; break;
            case 6: id = 14008; break;
            case 3: id = 14007; bz = 1; break;
            case 4: id = 14006; bz = 1; break;
            default: break;
            }
            if (!bz) {
                if (heat_mode_) {
                    // Instant reaction in broadcast heat mode (never wait 2-4s for an idle loop to finish!)
                    b.count = 0; c.saved = c.idle; c.react = id; c.n = 1; c.st = 3;
                    set(i, id, i);
                } else {
                    b.count = 0; c.react = id; c.st = 1;
                }
            }
        } else if (!busy(b.id)) {
            c.n = s8(cmod(rng.next(3), 3) + 1); c.st = 3; b.count = 0;
        }
    }
}

// Synchronized peak eruption for a signature corner gesture (e.g. Stone Cold's 4-corner arm raise):
// forces ALL 6 bodies to throw hands/signs up from frame 0, bypassing the busy() skip, then returns naturally.
void Excite::salute_pop() {
    if (game_mode == 1) return;
    for (int i = 0; i < 6; i++) {
        Ctl& c = ctl[size_t(i)];
        Body& b = body[size_t(i)];
        const bool has_sign = (sign_mask & uint8_t(1u << i)) != 0u;
        const int id = has_sign ? 14007 : 14005;
        b.count = 0;
        c.saved = c.idle;
        c.react = id;
        c.n = 1;
        c.st = 3;
        set(i, id, i);
    }
}

// Sets the crowd's level (1..7): shares the six bodies out among the
// categories of behaviour that level calls for, including which of them hold
// signs.
void Excite::crowd_level(int lv) {                                    // 80115268 (lv 1..7)
    std::array<uint8_t, 6> cats{};
    int r = 0;
    for (int cat = 0; cat < 5; cat++) {
        const int cnt = s8(t_.crowd[size_t((lv - 1) * 5 + cat)]);
        for (int j = 0; j < cnt; j++) {
            const int v = lv - 1 < 4 ? cat : (cat < 2 ? cat + 5 : cat);
            if (r < 6) cats[size_t(r)] = uint8_t(v);
            r++;
        }
    }
    for (int s = 0; s < 6; s++) {
        const int a = cmod(rng.next(3), 6), c = cmod(rng.next(3), 6);
        std::swap(cats[size_t(a)], cats[size_t(c)]);
    }
    if (sign_mask != 0 && min_sign_groups > 0 && lv >= 1 && lv <= 6) {
        auto is_sign = [](uint8_t v) { return v == 3 || v == 4; };
        auto has_signs = [&](int i) { return (sign_mask & (1u << i)) != 0; };
        auto was_sign = [&](int i) { const int prev = s8(eb(0xFE + i)); return prev == 3 || prev == 4; };
        auto pick_non_sign = [&]() -> int {
            for (int pass = 0; pass < 2; pass++)
                for (int j = 0; j < 6; j++)
                    if (has_signs(j) && !is_sign(cats[size_t(j)]) && (pass == 1 || !was_sign(j)))
                        return j;
            return -1;
        };
        for (int i = 0; i < 6; i++) {
            if (!has_signs(i) && is_sign(cats[size_t(i)])) {
                const int j = pick_non_sign();
                if (j >= 0) std::swap(cats[size_t(i)], cats[size_t(j)]);
            }
        }
        int n3 = 0, n4 = 0, avail = 0;
        for (int i = 0; i < 6; i++) {
            if (!has_signs(i)) continue;
            avail++;
            if (cats[size_t(i)] == 3) n3++;
            else if (cats[size_t(i)] == 4) n4++;
        }
        const int want = std::min(min_sign_groups, avail);
        while (n3 + n4 < want) {
            const int j = pick_non_sign();
            if (j < 0) break;
            if (n3 <= n4) { cats[size_t(j)] = 3; n3++; }
            else { cats[size_t(j)] = 4; n4++; }
        }
    }
    for (int i = 0; i < 6; i++) {
        Ctl& c = ctl[size_t(i)];
        const int cat = s8(cats[size_t(i)]);
        if (cat == s8(eb(0xFE + i))) continue;
        eb(0xFE + i) = uint8_t(cat);
        int id = 14003;
        switch (cat) {
        case 0: id = 14004; break;
        case 1: id = 14003; break;
        case 2: id = 14001; break;
        case 5: id = 14008; break;
        case 6: id = 14003; break;
        case 3: id = 14007; break;
        case 4: id = 14006; break;
        default: break;
        }
        c.st = 0; c.idle = id; c.saved = id;
        if (body[size_t(i)].id != id) set(i, id, i);
    }
    x24_ = lv - 1;
}

// Sets the crowd's dynamic broadcast heat tier (0..3) with monotonic sign promotion,
// staggered per-group wave timing (zero lockstep), and a minimum sign hold duration so
// signs never blink/clip out prematurely when excitement escalates or cycles.
//   0 = calm watching (4 seated 14001, 2 standing 14003, 0 sign groups)
//   1 = engaged       (2 seated 14001, 2 standing 14003, 1 clapping 14004, 1 sign group)
//   2 = hyped         (1 seated 14001, 1 standing 14003, 2 cheering 14004, 2 sign groups)
//   3 = peak eruption (0 seated,       3 cheering 14004, 3 sign groups: 2 standing 14007 + 1 seated 14006)
void Excite::heat_level(int tier, bool immediate) {
    heat_mode_ = true;
    tier = std::max(0, std::min(3, tier));

    auto has_signs = [&](int i) { return sign_mask == 0 || ((sign_mask & (1u << i)) != 0); };
    auto is_sign_cat = [](int cat) { return cat == 3 || cat == 4; };
    auto id_for_cat = [](int cat) -> int {
        switch (cat) {
        case 0: return 14004;
        case 1: return 14003;
        case 2: return 14001;
        case 3: return 14007;
        case 4: return 14006;
        default: return 14003;
        }
    };

    // Match start / hard reset to calm tier 0: snap immediately with ALL 6 groups seated (5 watching + 1 calm seated sign).
    if (tier == 0 && immediate) {
        static constexpr int kCalm[6] = { 2, 2, 2, 2, 2, 4 };
        std::array<int, 6> cats{};
        for (int i = 0; i < 6; i++) cats[size_t(i)] = kCalm[i];
        for (int s = 0; s < 6; s++) {
            const int a = cmod(rng.next(3), 6), c = cmod(rng.next(3), 6);
            std::swap(cats[size_t(a)], cats[size_t(c)]);
        }
        // Ensure the calm seated sign group (cat 4 -> 14006) lands on a sign-bearing group if sign_mask is set.
        if (sign_mask != 0) {
            int sidx = -1, elig = -1;
            for (int i = 0; i < 6; i++) {
                if (cats[size_t(i)] == 4) sidx = i;
                if (has_signs(i) && cats[size_t(i)] != 4 && elig < 0) elig = i;
            }
            if (sidx >= 0 && !has_signs(sidx) && elig >= 0) std::swap(cats[size_t(sidx)], cats[size_t(elig)]);
        }
        pend_id_.fill(0); pend_delay_.fill(0); lower_id_.fill(0); sign_age_.fill(0);
        for (int i = 0; i < 6; i++) {
            const int cat = cats[size_t(i)];
            const int id = id_for_cat(cat);
            eb(0xFE + i) = uint8_t(cat);
            ctl[size_t(i)].st = 0; ctl[size_t(i)].n = 0;
            ctl[size_t(i)].idle = id; ctl[size_t(i)].saved = id;
            if (body[size_t(i)].id != id) set(i, id, i);
        }
        x24_ = 0;
        return;
    }

    // Target counts per tier: { sign_groups, cheer(0), stand(1), sit(2) }
    // Calm keeps ALL 6 groups seated (5 watching 14001 + 1 seated sign 14006); Engaged keeps 4/6 seated (3 watching + 1 seated sign)
    // so during normal neutral gameplay the vast majority of the audience sits naturally while still showing occasional signs.
    static constexpr int kWant[4][4] = {
        { 1, 0, 0, 5 },  // tier 0: calm neutral (5 seated 14001 + 1 seated sign 14006 -> 100% seated!)
        { 2, 1, 0, 3 },  // tier 1: lightly engaged (3 seated 14001, 1 seated sign 14006, 1 standing sign 14007, 1 cheering 14004 -> 67% seated)
        { 3, 2, 0, 1 },  // tier 2: hyped (1 seated 14001, 2 cheering 14004, 3 sign groups)
        { 4, 2, 0, 0 },  // tier 3: peak eruption (0 seated, 2 cheering 14004, 4 sign groups)
    };
    int avail_signs = 0;
    for (int i = 0; i < 6; i++) if (has_signs(i)) avail_signs++;
    const int want_signs = std::min(kWant[tier][0], avail_signs);

    // 1. Collect currently active (or already-pending) sign groups and non-sign groups.
    std::vector<int> cur_signs, non_signs;
    for (int i = 0; i < 6; i++) {
        const int c = s8(eb(0xFE + i));
        const bool active_sign = is_sign_cat(c) || (pend_id_[size_t(i)] == 14006 || pend_id_[size_t(i)] == 14007);
        if (active_sign && has_signs(i)) cur_signs.push_back(i);
        else non_signs.push_back(i);
    }

    // Shuffle candidate order slightly so variety rotates across matches, while keeping monotonic sign ownership.
    auto shuffle_vec = [&](std::vector<int>& v) {
        if (v.size() <= 1) return;
        for (size_t s = 0; s < v.size(); s++) {
            const size_t a = size_t(cmod(rng.next(3), int(v.size())));
            const size_t b = size_t(cmod(rng.next(3), int(v.size())));
            std::swap(v[a], v[b]);
        }
    };

    std::array<int, 6> next_cat{};
    for (int i = 0; i < 6; i++) next_cat[size_t(i)] = s8(eb(0xFE + i));

    std::vector<int> newly_promoted_signs;
    std::vector<int> newly_demoted_signs;

    if (int(cur_signs.size()) < want_signs) {
        // Escalating: NEVER strip any already-holding sign group! Cancel any pending lower on active sign groups.
        for (int i : cur_signs) lower_id_[size_t(i)] = 0;
        std::vector<int> elig;
        for (int i : non_signs) if (has_signs(i)) elig.push_back(i);
        shuffle_vec(elig);
        int need = want_signs - int(cur_signs.size());
        int n3 = 0, n4 = 0;
        for (int i : cur_signs) { if (next_cat[size_t(i)] == 4) n4++; else n3++; }
        for (int i : elig) {
            if (need <= 0) break;
            // In calm Tier 0, sign holders stay seated (14006, cat 4); in higher tiers prefer standing signs (14007, cat 3) with 1 seated sign group.
            const int sc = (tier == 0) ? 4 : ((n4 == 0 && n3 >= 1) ? 4 : 3);
            if (sc == 4) n4++; else n3++;
            next_cat[size_t(i)] = sc;
            cur_signs.push_back(i);
            newly_promoted_signs.push_back(i);
            lower_id_[size_t(i)] = 0;
            need--;
        }
    } else if (int(cur_signs.size()) > want_signs) {
        // Cooling down: demote the OLDEST sign groups first so freshly raised signs never snap down early!
        std::sort(cur_signs.begin(), cur_signs.end(), [&](int a, int b) {
            return sign_age_[size_t(a)] > sign_age_[size_t(b)];
        });
        const int drop = int(cur_signs.size()) - want_signs;
        for (int k = 0; k < drop; k++) {
            const int i = cur_signs[size_t(k)];
            newly_demoted_signs.push_back(i);
            // Cancel any pending raise that hasn't even started yet
            if (pend_id_[size_t(i)] == 14006 || pend_id_[size_t(i)] == 14007) {
                pend_id_[size_t(i)] = 0;
                pend_delay_[size_t(i)] = 0;
            }
        }
        cur_signs.erase(cur_signs.begin(), cur_signs.begin() + drop);
        for (int i : cur_signs) lower_id_[size_t(i)] = 0;
        // When cooling all the way to Calm Tier 0, settle any surviving standing sign group (14007) into seated sign (14006).
        if (tier == 0) {
            for (int i : cur_signs) {
                if (next_cat[size_t(i)] == 3) {
                    next_cat[size_t(i)] = 4;
                    eb(0xFE + i) = 4;
                    lower_id_[size_t(i)] = 14006;
                }
            }
        }
    } else {
        for (int i : cur_signs) lower_id_[size_t(i)] = 0;
    }

    // 2. Assign non-sign categories (cheer 0, stand 1, sit 2) to all remaining groups.
    std::vector<int> rest;
    for (int i = 0; i < 6; i++) {
        if (std::find(cur_signs.begin(), cur_signs.end(), i) == cur_signs.end()) rest.push_back(i);
    }
    shuffle_vec(rest);
    std::vector<int> pool;
    for (int k = 0; k < kWant[tier][1]; k++) pool.push_back(0);
    for (int k = 0; k < kWant[tier][2]; k++) pool.push_back(1);
    for (int k = 0; k < kWant[tier][3]; k++) pool.push_back(2);
    while (pool.size() < rest.size()) pool.push_back(tier >= 2 ? 0 : 1);
    for (size_t idx = 0; idx < rest.size(); idx++) {
        next_cat[size_t(rest[idx])] = pool[idx];
    }

    // 3. Apply transitions with staggered wave delays (first promoted sign starts at delay 0 -> immediate reaction,
    //    subsequent sign groups ripple in at +9, +20 ticks -> zero lockstep!).
    static constexpr int kSignWaveDelay[4] = { 0, 9, 20, 30 };
    for (size_t idx = 0; idx < newly_promoted_signs.size(); idx++) {
        const int i = newly_promoted_signs[idx];
        const int cat = next_cat[size_t(i)];
        const int id = id_for_cat(cat);
        eb(0xFE + i) = uint8_t(cat);
        const int dly = kSignWaveDelay[std::min<size_t>(idx, 3u)];
        if (dly == 0) {
            pend_id_[size_t(i)] = 0; pend_delay_[size_t(i)] = 0;
            ctl[size_t(i)].st = 0; ctl[size_t(i)].n = 0;
            ctl[size_t(i)].idle = id; ctl[size_t(i)].saved = id;
            if (body[size_t(i)].id != id) set(i, id, i);
        } else {
            pend_id_[size_t(i)] = id;
            pend_delay_[size_t(i)] = dly;
        }
    }

    // Demoted sign groups defer lowering until their minimum hold time (~4.5s) elapses.
    for (size_t idx = 0; idx < newly_demoted_signs.size(); idx++) {
        const int i = newly_demoted_signs[idx];
        const int cat = next_cat[size_t(i)];
        const int id = id_for_cat(cat);
        eb(0xFE + i) = uint8_t(cat);
        if (busy(body[size_t(i)].id)) {
            lower_id_[size_t(i)] = id;
        } else {
            lower_id_[size_t(i)] = 0;
            ctl[size_t(i)].idle = id; ctl[size_t(i)].saved = id;
            if (ctl[size_t(i)].st == 0 && body[size_t(i)].id != id) set(i, id, i);
        }
    }

    // Non-sign groups (never touching already-holding sign groups!).
    int cheer_stagger = 0;
    for (int i : rest) {
        if (std::find(newly_demoted_signs.begin(), newly_demoted_signs.end(), i) != newly_demoted_signs.end()) continue;
        const int cat = next_cat[size_t(i)];
        const int id = id_for_cat(cat);
        eb(0xFE + i) = uint8_t(cat);
        ctl[size_t(i)].idle = id;
        ctl[size_t(i)].saved = id;
        if (immediate) {
            // Escalating: trigger non-sign groups quickly with slight organic stagger (0, 4, 8 ticks)
            const int dly = cheer_stagger;
            cheer_stagger = std::min(12, cheer_stagger + 4);
            if (dly == 0) {
                pend_id_[size_t(i)] = 0;
                ctl[size_t(i)].st = 0; ctl[size_t(i)].n = 0;
                if (body[size_t(i)].id != id) set(i, id, i);
            } else {
                pend_id_[size_t(i)] = id;
                pend_delay_[size_t(i)] = dly;
            }
        } else if (ctl[size_t(i)].st == 0 || (tier == 0 && (ctl[size_t(i)].st == 1 || ctl[size_t(i)].st == 2))) {
            ctl[size_t(i)].st = 0;
            if (body[size_t(i)].id != id) set(i, id, i);
        }
    }

    x24_ = tier;
}

// Looks up the crowd level for two measures of the match in the game's
// threshold tables; the result is kept within 0..9.
int Excite::level(int a, int b) {                                     // 801145A0
    if (a < 0 || b < 0) return 0;
    int ia = 0, ib = 0;
    for (int j = 0; j < 4; j++) if (!(a > t_.thr_a[size_t(j)])) { ia = j; break; }
    for (int j = 0; j < 4; j++) if (!(b > t_.thr_b[size_t(j)])) { ib = j; break; }
    const int v = s8(t_.level[size_t(std::min(ia * 4 + ib, 15))]) - 1;
    return std::max(0, std::min(9, v));
}

// Fills the bodies' category bytes for a level, as crowd_level does.
void Excite::fill_cats(int k) {
    for (int j = 0; j < 6; j++) eb(0xF8 + j) = 0;
    int r = 0;
    for (int cat = 0; cat < 5; cat++) {
        const size_t at = size_t(k * 5 + cat);
        const int cnt = at < t_.cats.size() ? s8(t_.cats[at]) : 0;
        for (int j = 0; j < cnt; j++)
            if (r < 6) eb(0xF8 + r++) = uint8_t(cat);
    }
}

// Starts a body in a category with that category's first motion.
void Excite::start_body(int i, int cat, bool x28) {
    Ctl& c = ctl[size_t(i)];
    int r8 = 0, id = 14001;
    switch (cat) {
    case 1: r8 = 1; break;
    case 2: r8 = 2; id = 14003; break;
    case 3: r8 = 3; id = 14003; break;
    case 4: r8 = 4; id = 14003; break;
    default: break;
    }
    c.idle = c.react = c.saved = r8; c.n = 0;
    c.x28 = x28 ? cmod(rng.lcg256(), 60) : 0;
    set(i, id, i);
}

// Starts the crowd for a match: clears the controllers, seeds the generator
// and gives each body its first motion. Returns the seed counter.
int Excite::start(int seed_counter, int side_a, int side_b) {          // 80113DA8
    x24_ = -1;
    heat_mode_ = false;
    sign_age_.fill(0); pend_id_.fill(0); pend_delay_.fill(0); lower_id_.fill(0);
    for (int j = 0; j < 6; j++) eb(0xFE + j) = 0xFF;
    for (Ctl& c : ctl) c = Ctl{};
    for (Body& b : body) { b.count = 0; b.frame = 0; }
    rng.make(t_.seed[size_t(seed_counter & 0xFF)]);                    // 80113518(1)
    seed_counter++;
    rng.next(2);                                                       // 801136E0 (its flag table: not the crowd's)
    int k = level(side_a, side_b);                                     // 80114394
    x24_ = k;
    fill_cats(k);
    for (int s = 0; s < 6; s++) {
        const int x = cmod(rng.next(3), 6), y = cmod(rng.next(3), 6);
        std::swap(eb(0xF8 + x), eb(0xF8 + y));
    }
    for (int i = 0; i < 6; i++) start_body(i, s8(eb(0xF8 + i)), false);
    k = level(side_a, side_b);                                         // 80114008
    x24_ = k;
    fill_cats(k);
    for (int s = 0; s < 6; s++) {                                      // (signed remainders: WWE '13 reaches +0xF3..)
        const int x = cmod(rng.lcg256(), 6), y = cmod(rng.lcg256(), 6);
        std::swap(eb(0xF8 + x), eb(0xF8 + y));
    }
    for (int i = 0; i < 6; i++) start_body(i, s8(eb(0xF8 + i)), true);
    return seed_counter;
}

}  // namespace wwe13_excite
