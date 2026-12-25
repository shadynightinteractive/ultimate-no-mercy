// [arcade] Match commentary: the director (see director.h).
#include <cmath>
#include "director.h"
#include <cstring>
#include <cstdlib>

namespace comm {

namespace {

struct Rule {
    const char* name;
    int prio;        // 0..9: a higher one may cut a lower one off (by 3 or more), never the reverse
    float chance;    // at talk level 2, the chance the moment gets a line when nothing is playing
    int cooldown;    // ms before the same event gets another line
    int fresh;       // ms an event may wait for the current line to finish (0: now or never)
};

const Rule rules[EV_COUNT_] = {
    { "none",          0, 0.00f,     0,    0 },
    { "match_start",   7, 1.00f, 60000,  4000 },
    { "lockup",        2, 0.35f, 20000,    0 },
    { "strike",        1, 0.18f,  6000,    0 },
    { "strike_big",    3, 0.40f,  8000,    0 },
    { "grapple",       2, 0.30f,  7000,    0 },
    { "big_move",      5, 0.70f,  5000,  700 },
    { "knockdown",     3, 0.35f,  8000,    0 },
    { "reversal",      4, 0.50f,  9000,    0 },
    { "special",       5, 0.80f, 30000, 2500 },
    { "finisher",      8, 1.00f,  4000, 1500 },
    { "pin",           4, 0.45f,  8000,    0 },
    { "count",         9, 1.00f,     0,    0 },
    { "kickout_1",     8, 0.85f,  6000,  800 },
    { "kickout_2",     9, 1.00f,  2000, 1200 },
    { "pinfall",       9, 1.00f,     0, 2000 },
    { "submission",    5, 0.75f, 10000,  800 },
    { "rope_break",    5, 0.80f,  8000,  800 },
    { "escape",        4, 0.60f,  8000,  600 },
    { "tap_out",       9, 1.00f,     0, 2000 },
    { "outside",       4, 0.60f, 12000,  800 },
    { "back_in",       2, 0.35f, 15000,    0 },
    { "outside_hit",   5, 0.65f,  9000,  700 },
    { "top_rope",      5, 0.75f, 10000,  600 },
    { "aerial",        6, 0.85f,  6000,  900 },
    { "aerial_miss",   6, 0.85f,  6000,  900 },
    { "weapon",        6, 0.85f, 12000,  900 },
    { "weapon_hit",    6, 0.80f,  5000,  700 },
    { "table",         8, 1.00f,  4000, 1200 },
    { "blood",         6, 0.90f, 45000, 3000 },
    { "tag",           5, 0.80f,  8000,  800 },
    { "save",          6, 0.90f,  8000,  900 },
    { "taunt",         3, 0.45f, 15000,    0 },
    { "run_in",        7, 1.00f, 20000, 2000 },
    { "dominate",      2, 0.50f, 25000, 4000 },
    { "comeback",      4, 0.70f, 25000, 4000 },
    { "tired",         2, 0.50f, 60000,    0 },
    { "elimination",   8, 1.00f,  2000, 1500 },
    { "rumble_entry",  6, 0.90f,  3000, 2500 },
    { "cage",          5, 0.70f, 12000,  800 },
    { "ladder",        5, 0.70f, 12000,  800 },
    { "win",           9, 1.00f,     0, 3000 },
    { "dq",            9, 1.00f,     0, 2000 },
    { "entrance",      6, 0.85f,  5000, 4000 },
    { "sign_off",      7, 1.00f, 60000, 6000 },
    { "filler",        1, 1.00f,  9000,    0 },
    { "danger",            4, 0.60f, 20000,    0 },
    { "name",              0, 0.00f,     0,    0 },
    { "hiac_wall_break",   8, 1.00f,  3000, 1500 },
    { "hiac_climb",        6, 0.85f,  9000,  800 },
    { "hiac_roof_fight",   5, 0.70f, 12000, 1000 },
    { "hiac_throw_off",    9, 1.00f,  3000, 2000 },
    { "hiac_roof_break",   9, 1.00f,  3000, 2000 },
    { "hiac_roof_dive",    8, 1.00f,  3000, 1500 },
    { "rumble_final_four", 8, 1.00f,  2000, 2500 },
    { "count_out",         9, 1.00f,     0, 2000 },
    { "double_count_out",  9, 1.00f,     0, 2000 },
    { "draw",              9, 1.00f,     0, 2000 },
    { "title_won",         8, 1.00f,     0, 6000 },
    { "title_kept",        8, 1.00f,     0, 6000 },
    { "fall_ahead",        8, 1.00f,  2000, 3000 },
    { "fall_tied",         8, 1.00f,  2000, 3000 },
    { "pinned_out",        8, 1.00f,  2000, 2500 },
    { "time_left",         6, 1.00f,  5000, 4000 },
    { "countout_near",     6, 0.80f, 15000,  800 },
    { "save_hold",         6, 0.90f,  8000,  900 },
    { "tag_needed",        5, 0.70f, 25000, 1200 },
    { "tag_call",          3, 0.45f, 20000,    0 },
    { "partner_hurt",      5, 0.70f, 30000, 2500 },
    { "run_in_attack",     7, 1.00f, 15000, 1500 },
    { "manager",           4, 0.70f, 60000, 3000 },
    { "cage_climb",        5, 0.75f, 10000,  800 },
    { "cage_top",          7, 0.95f,  8000, 1200 },
    { "cage_out",          8, 1.00f,  6000, 1500 },
    { "cage_pulled",       6, 0.90f,  6000,  900 },
    { "cage_dive",         8, 1.00f,  5000, 1200 },
    { "ladder_climb",      5, 0.70f, 12000,  800 },
    { "ladder_top",        7, 0.95f,  8000, 1200 },
    { "ladder_fall",       7, 0.95f,  5000, 1000 },
    { "ladder_dive",       8, 1.00f,  5000, 1200 },
};
const float talk_scale[4] = { 0.35f, 0.65f, 1.0f, 1.4f };
const int filler_gap[4] = { 0, 22000, 14000, 8000 };   // ms of silence in a match before a filler line

// Reads a little-endian 32-bit value.
uint32_t le32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }

} // namespace

// The name of an event number, or "none".
const char* event_name(int ev) { return ev > 0 && ev < EV_COUNT_ ? rules[ev].name : "none"; }
// The event number for a name, or 0 if there is no such event.
int event_from_name(const std::string& s) {
    for (int i = 1; i < EV_COUNT_; i++) if (s == rules[i].name) return i;
    return 0;
}

// The names used in @held: qualifiers, by Held number.
const char* held_name(int held) {
    static const char* names[HELD_COUNT_] = {
        "", "bat", "sledgehammer", "nightstick", "barbed", "2x4", "kendo", "poolcue", "microphone", "head", "bottle", "roses",
        "chair", "table", "cheese", "belt", "foam", "stopsign", "trashcan", "steps", "can", "book", "briefcase", "bell",
        "extinguisher", "ladder", "guitar", "broom", "cane", "hockey", "shovel", "goblet", "boombox",
    };
    return held > 0 && held < HELD_COUNT_ ? names[held] : "";
}

// Splits a line's conditions ("suplex,!@tag") into terms, and notes whether it asks for anything in particular.
static void parse_terms(Clip& c) {
    size_t p = 0;
    while (p < c.move.size()) {
        size_t e = c.move.find(',', p);
        if (e == std::string::npos) e = c.move.size();
        std::string s = c.move.substr(p, e - p);
        p = e + 1;
        Term t;
        if (!s.empty() && s[0] == '!') { t.negated = true; s.erase(0, 1); }
        if (s.empty()) continue;
        // (disqualifications or count-outs off is how a plain match is set up as well: true of it, but not what the match is)
        if (!t.negated && s != "@nodq" && s != "@nocount") c.tagged = true;
        if (s[0] == '+') {                       // "+": again; "+suplex": again, and that move
            Term again;
            again.kind = Term::REPEAT;
            again.negated = t.negated;
            c.terms.push_back(again);
            s.erase(0, 1);
            if (s.empty()) continue;
        }
        t.kind = s[0] == '@' ? Term::AT : s[0] == '#' ? Term::NUMBER : Term::MOVE;
        if (t.kind == Term::NUMBER) t.number = atoi(s.c_str() + 1);
        t.text = s;
        c.terms.push_back(t);
    }
}

// Splits a line into n tab-separated fields; the last field takes whatever
// remains.
static std::vector<std::string> split_tabs(const std::string& line, int n) {
    std::vector<std::string> f;
    size_t q = 0;
    for (int k = 0; k < n - 1; k++) {
        size_t t = line.find('\t', q);
        if (t == std::string::npos) break;
        f.push_back(line.substr(q, t - q));
        q = t + 1;
    }
    f.push_back(line.substr(q));
    return f;
}

// Loads a commentary pack: checks its signature and version (which decides
// how many columns its index has), reads the index of lines and the table of
// sound data. Returns false for a pack that is malformed or has no lines.
bool Director::load(const uint8_t* pak, size_t size) {
    clip.clear(); data_.clear(); move_name_.clear();
    if (size < 28 || memcmp(pak, "NMCP", 4) != 0 || (le32(pak + 4) < 2 || le32(pak + 4) > 4)) return false;
    const int ver = (int)le32(pak + 4), cols = ver >= 4 ? 11 : ver >= 3 ? 10 : 8;
    uint32_t nd = le32(pak + 8), nl = le32(pak + 12), io = le32(pak + 16), il = le32(pak + 20), to = le32(pak + 24);
    if ((uint64_t)io + il > size || (uint64_t)to + 8ull * nd > size) return false;
    for (uint32_t i = 0; i < nd; i++) {
        uint32_t off = le32(pak + to + 8 * i), len = le32(pak + to + 8 * i + 4);
        if ((uint64_t)off + len > size) { off = 0; len = 0; }
        data_.push_back({ off, len });
    }
    std::string idx((const char*)pak + io, il);
    size_t p = 0;
    bool moves = false;
    while (p < idx.size()) {
        size_t e = idx.find('\n', p);
        if (e == std::string::npos) e = idx.size();
        std::string line = idx.substr(p, e - p);
        p = e + 1;
        if (line == "#moves") { moves = true; continue; }
        if (moves) {
            std::vector<std::string> f = split_tabs(line, 2);
            if (f.size() < 2) continue;
            int m = atoi(f[0].c_str());
            if (m < 0 || m > 0xFFFF) continue;
            if ((int)move_name_.size() <= m) move_name_.resize(m + 1);
            move_name_[m] = f[1];
            continue;
        }
        std::vector<std::string> f = split_tabs(line, cols);
        if ((int)f.size() < cols) continue;
        Clip c;
        c.data = atoi(f[0].c_str());
        if (c.data < 0 || c.data >= (int)nd || !data_[c.data].second) continue;
        c.ev = event_from_name(f[1]);
        c.victim = !f[2].empty() && f[2][0] == 'v';
        const std::string wcol = c.victim ? f[2].substr(1) : f[2];
        if (wcol == "-") {
            c.wrestler = -1;
        } else if (wcol == "*" || wcol == "*s") {
            c.wrestler = -2;
            c.splice_prefix = false;
            c.name_case = NAME_CASE_BARE;
        } else if (wcol == "*b") {
            c.wrestler = -2;
            c.splice_prefix = false;
            c.name_case = NAME_CASE_BY;
        } else if (wcol == "*p" || wcol == "p*") {
            c.wrestler = -2;
            c.splice_prefix = true;
            c.name_case = NAME_CASE_BARE;
        } else {
            c.wrestler = (int)strtol(wcol.c_str(), nullptr, 16);
        }
        c.sex = f[3].empty() ? '-' : f[3][0];
        c.ms = (uint32_t)strtoul(f[4].c_str(), nullptr, 10);
        c.weight = (float)atof(f[5].c_str());
        c.move = f[6] == "-" ? "" : f[6];
        parse_terms(c);
        if (cols >= 10) {
            c.src = atoi(f[7].c_str()) & 7;
            if (!f[8].empty() && f[8] != "-") {
                const char raw0 = f[8][0];
                c.speaker = (char)toupper((unsigned char)raw0);
                c.directed = islower((unsigned char)raw0) != 0;
                if (f[8].size() == 1) {
                    // Legacy 1-char lowercase booth banter ('j' = JR to King, 'k' = King to JR)
                    if (raw0 == 'j') { c.partner = 'K'; c.req_partners = BOOTH_KING; }
                    else if (raw0 == 'k') { c.partner = 'J'; c.req_partners = BOOTH_JR; }
                } else {
                    // Explicit multi-commentator partner tag(s):
                    //   lowercase lead ("jK", "kJ", "cK", "kC", "tB", "bT") = solo speaker addressing partner
                    //   uppercase lead ("JK", "KJ", "CK", "KC", "TB", "BT") = combined 2-voice dialogue clip
                    for (size_t pi = 1; pi < f[8].size(); ++pi) {
                        const uint32_t pb = booth_bit_for(f[8][pi]);
                        if (pb != 0u) {
                            c.req_partners |= pb;
                            if (c.partner == '-') c.partner = (char)toupper((unsigned char)f[8][pi]);
                        }
                    }
                    c.combined = !c.directed && c.req_partners != 0u;
                }
            } else {
                c.speaker = '-';
            }
        }
        if (cols >= 11 && f[9] != "-") {
            size_t q = f[9].find(':');
            c.splice = true; c.heat = (float)atof(f[9].c_str()); c.db = q == std::string::npos ? 0.0f : (float)atof(f[9].c_str() + q + 1);
        }
        c.text = f[cols - 1];
        if (c.ev == EV_NAME) {
            if (c.text.find("case:by") != std::string::npos) {
                c.name_case = NAME_CASE_BY;
            } else if (c.text.find("case:and") != std::string::npos ||
                       c.text.find("case:other") != std::string::npos ||
                       c.text.find("case:excl") != std::string::npos) {
                c.name_case = NAME_CASE_EXCLUDED;
            } else {
                c.name_case = NAME_CASE_BARE;
            }
        }
        if (c.ev > 0) clip.push_back(c);
    }
    (void)nl;
    by_ev.assign(EV_COUNT_, {});
    names_.assign(0x1000, {});
    available_speakers_ = 0u;
    for (int i = 0; i < (int)clip.size(); i++) {
        const uint32_t sb = booth_bit_for(clip[i].speaker);
        if (sb != 0u) available_speakers_ |= sb;
        else available_speakers_ |= BOOTH_ATTITUDE_DEFAULT;
        if (clip[i].ev == EV_NAME) { if (clip[i].wrestler >= 0) names_[clip[i].wrestler & 0xFFF].push_back(i); continue; }
        by_ev[clip[i].ev].push_back(i);
    }
    set_booth(requested_booth_mask_);
    last_said.assign(160, -1);
    reset();
    return !clip.empty();
}

// does a line naming `key` fit move m? (the line's word in the move's name; a few the game words otherwise)
bool Director::move_fits(const std::string& key, int move) const {
    const std::string& n = move_name(move);
    if (n.empty()) return false;
    if (n.find(key) != std::string::npos) return true;
    // a kind and a move ("german suplex"): both words in the move's name
    size_t sp = key.find(' ');
    if (sp != std::string::npos && key.find(' ', sp + 1) == std::string::npos) {
        std::string a = key.substr(0, sp), b = key.substr(sp + 1);
        if (n.find(a) != std::string::npos && (n.find(b) != std::string::npos || move_fits(b, move))) return true;
    }
    static const char* syn[][4] = {
        { "punch", "jab", "haymaker", "hook" }, { "kick", "boot", "heel", nullptr },
        { "neck breaker", "neckbreaker", nullptr, nullptr }, { "back breaker", "backbreaker", nullptr, nullptr },
        { "figure four", "figure 4", nullptr, nullptr }, { "arm bar", "armbar", nullptr, nullptr },
        { "rock bottom", "rockbottom", nullptr, nullptr }, { "splash", "senton", nullptr, nullptr },
        { "head butt", "headbutt", nullptr, nullptr }, { "clothesline", "lariat", nullptr, nullptr },
        { "body slam", "scoop slam", nullptr, nullptr }, { "superkick", "sweet chin music", nullptr, nullptr },
    };
    for (auto& s : syn) {
        if (key != s[0]) continue;
        for (int k = 1; k < 4 && s[k]; k++) if (n.find(s[k]) != std::string::npos) return true;
    }
    return false;
}

// Whether one @qualifier holds now: the match's type, the arena, the belt, who is in the match, what is held
// (for a weapon event: move = -(Held + 2)), or something true of this event only.
bool Director::place_fits(const std::string& key, int ev, int move) const {
    if (key.rfind("@held:", 0) == 0)
        return (ev == EV_WEAPON || ev == EV_WEAPON_HIT) && move <= -2 && key.compare(6, std::string::npos, held_name(-move - 2)) == 0;
    if (key.rfind("@belt:", 0) == 0) return !belt_.empty() && key.compare(6, std::string::npos, belt_) == 0;
    if (key.rfind("@with:", 0) == 0) {            // one of these ids ("@with:302/a1f") is wrestling in this match
        const char* p = key.c_str() + 6;
        while (*p) {
            char* end = nullptr;
            const int id = (int)strtol(p, &end, 16);
            if (end == p) break;
            for (const Man& m : field_) if (m.id == id) return true;
            p = *end ? end + 1 : end;
        }
        return false;
    }
    if (key == "@floor")  return (cue_ & CUE_FLOOR) != 0u;
    if (key == "@corner") return (cue_ & CUE_CORNER) != 0u;
    if (key == "@wall")   return (cue_ & CUE_WALL) != 0u;
    if (key == "@slam")   return (cue_ & CUE_SLAM) != 0u;
    if (key == "@slowcount") return (cue_ & CUE_SLOW) != 0u;
    if (key == "@fastcount") return (cue_ & CUE_FAST) != 0u;
    if (key == "@onesided") return (cue_ & CUE_ONE_SIDED) != 0u;
    if (key == "@champ")  return about_ >= 0 && (about_ == champ_[0] || about_ == champ_[1]);

    const int venue = place_ & 0x7F;
    const bool rumble = ((mode_mask_ & MODE_RUMBLE) != 0u) || ((place_ & 0x80) != 0);

    // Match-mode qualifiers (composable with any action, arena, and wrestler via ',')
    if (key == "@hiac")          return (mode_mask_ & MODE_HIAC) != 0u;
    if (key == "@rrmatch")       return rumble;
    if (key == "@cage")          return (mode_mask_ & MODE_CAGE) != 0u;
    if (key == "@ladder")        return (mode_mask_ & MODE_LADDER) != 0u;
    if (key == "@survivor_mode") return (mode_mask_ & MODE_SURVIVOR) != 0u;
    if (key == "@lumberjack")    return (mode_mask_ & MODE_LUMBERJACK) != 0u;
    if (key == "@tag")           return (mode_mask_ & MODE_TAG) != 0u;
    if (key == "@firstblood")    return (mode_mask_ & MODE_FIRSTBLOOD) != 0u;
    if (key == "@ironman")       return (mode_mask_ & MODE_IRONMAN) != 0u;
    if (key == "@guestref")      return (mode_mask_ & MODE_GUESTREF) != 0u;
    if (key == "@hardcore")      return (mode_mask_ & MODE_HARDCORE) != 0u;
    if (key == "@title")         return (mode_mask_ & MODE_TITLE) != 0u;
    if (key == "@triple")        return (mode_mask_ & MODE_TRIPLE) != 0u;
    if (key == "@fatal4")        return (mode_mask_ & MODE_FATAL4) != 0u;
    if (key == "@submission")    return (mode_mask_ & MODE_SUBMISSION) != 0u;
    if (key == "@backstage")     return (mode_mask_ & MODE_BACKSTAGE) != 0u;
    if (key == "@singles")       return (mode_mask_ & MODE_SINGLES) != 0u;
    if (key == "@nodq")          return (mode_mask_ & MODE_NODQ) != 0u;
    if (key == "@nocount")       return (mode_mask_ & MODE_NOCOUNT) != 0u;
    if (key == "@handicap")      return (mode_mask_ & MODE_HANDICAP) != 0u;
    if (key == "@tornado")       return (mode_mask_ & MODE_TORNADO) != 0u;
    if (key == "@elim")          return (mode_mask_ & MODE_ELIM) != 0u;
    if (key == "@vacant")        return (mode_mask_ & MODE_VACANT) != 0u;

    // Arena / PPV qualifiers: prefer explicit arena_tag_ (works for stock + WWE '12/'13/Revenge/WM2000/custom arenas)
    if (!arena_tag_.empty()) {
        if (key == "@rumble" || key == "@royalrumble") {
            return arena_tag_ == "@rumble" || arena_tag_ == "@royalrumble";
        }
        return key == arena_tag_;
    }

    // Legacy fallback when only place_ (stock venue 1..8 + rumble bit) was provided (e.g. sim.cpp)
    if (key == "@rumble") return rumble && venue == 7;
    static const char* venues[] = { "@raw", "@nomercy", "@smackdown", "@kotr", "@summerslam", "@survivor", "@royalrumble", "@wrestlemania" };
    for (int i = 0; i < 8; i++) if (key == venues[i]) return venue == i + 1;
    return false;
}

// Whether a line fits the moment: every one of its conditions holds (a "!" one: does not hold). No condition always fits.
bool Director::line_fits(const Clip& k, int ev, int move) const {
    for (const Term& t : k.terms) {
        bool ok = false;
        switch (t.kind) {
        case Term::AT:     ok = place_fits(t.text, ev, move); break;
        case Term::REPEAT: ok = repeat_; break;
        case Term::NUMBER: ok = move <= -2 && t.number == -move - 2; break;   // an entrant's number, minutes left...
        case Term::MOVE:   ok = move_fits(t.text, move); break;
        }
        if (ok == t.negated) return false;
    }
    return true;
}

// Whether a name clip can be spliced with a phrase: it must be usable, from
// the same source & speaker, strictly match grammatical case (bare vs "by [Name]"),
// and (when strict_heat is true) close in intensity.
bool Director::name_fits(int n, int lead, bool strict_heat) const {
    const Clip& L = clip[lead];
    const Clip& k = clip[n];
    if (!usable(n) || k.src != L.src) return false;
    if (k.name_case >= NAME_CASE_EXCLUDED) return false;
    const uint8_t want_case = L.splice_prefix ? NAME_CASE_BARE : L.name_case;
    if (k.name_case != want_case) return false;
    if (k.speaker != '-' && L.speaker != '-' && k.speaker != L.speaker) return false;
    if (!strict_heat || !k.splice || !L.splice) return true;
    return std::fabs(k.heat - L.heat) <= SPLICE_HEAT;
}
// Whether any clip of a wrestler's name can join a given lead-in (prefers close heat, falls back to closest take).
bool Director::has_name(int w, int lead) const {
    if (w < 0 || names_.empty()) return false;
    for (int n : names_[w & 0xFFF]) if (name_fits(n, lead, false)) return true;
    return false;
}
// Picks a clip of a wrestler's name to splice with a lead-in: prefers takes within SPLICE_HEAT,
// and cleanly falls back to the closest-heat take from the same speaker so splices are never starved.
int Director::name_for(int w, int lead) {
    chain_gain_ = 1.0f;
    if (w < 0 || names_.empty()) return -1;
    std::vector<const std::string*> ways;
    bool strict = true;
    for (int pass = 0; pass < 2 && ways.empty(); ++pass) {
        strict = (pass == 0);
        for (int n : names_[w & 0xFFF]) {
            if (!name_fits(n, lead, strict)) continue;
            bool have = false;
            for (auto* s : ways) if (*s == clip[n].text) { have = true; break; }
            if (!have) ways.push_back(&clip[n].text);
        }
    }
    if (ways.empty()) return -1;
    const std::string& way = *ways[rnd() % ways.size()];
    int best = -1;
    float bd = 1e9f;
    for (int n : names_[w & 0xFFF]) {
        if (!name_fits(n, lead, strict) || clip[n].text != way) continue;
        float d = std::fabs(clip[n].heat - clip[lead].heat) + (recent(clip[n].data) ? 1.0f : 0.0f);
        if (d < bd) { bd = d; best = n; }
    }
    if (best >= 0) {
        float g = clip[lead].db - clip[best].db;
        g = g < -6.0f ? -6.0f : g > 6.0f ? 6.0f : g;
        chain_gain_ = std::pow(10.0f, g / 20.0f);
    }
    return best;
}

// The events a wrestler can do again ("he's going up top again", "he kicked out again"): the place of their counts in
// done_before_, or -1 for an event that is not counted.
constexpr int COUNTED_ = 8;
static int counted_slot(int ev, uint32_t cue) {
    switch (ev) {
    case EV_TOP_ROPE:   return 0;
    case EV_KICKOUT_1:
    case EV_KICKOUT_2:  return 1;       // (a kick-out is a kick-out)
    case EV_OUTSIDE:    return 2;
    case EV_CAGE:       return 3;
    case EV_CAGE_CLIMB: return 4;
    case EV_CAGE_TOP:   return 5;
    case EV_HIAC_CLIMB: return 6;
    case EV_OUTSIDE_HIT: return (cue & CUE_WALL) != 0u ? 7 : -1;    // (into the barricade)
    default:            return -1;
    }
}

// Resets everything the director remembers about a match.
void Director::reset() {
    last_move_by.assign(0x1000, { -1, 0 });
    last_shot_by_.assign(0x1000, { -1, 0 });
    picked_up_.assign(HELD_COUNT_, 0);
    done_before_.assign((size_t)COUNTED_ * 0x1000, 0);
    repeat_ = false;
    ev_last.assign(EV_COUNT_, 0);
    named_at.assign(0x1000, 0);
    last_any = 0;
    match_start = 0;
    playing_ = -1;
    until_ = 0;
    splice_lock_until_ = 0;
    chain_ = -1;
    chain_before_ = false;
    leave_match();
}

// Forgets the match itself -- its type, its arena, its belt, who was in it -- and leaves the line being said alone.
void Director::leave_match() {
    place_ = 0;
    mode_mask_ = 0;
    arena_tag_.clear();
    belt_.clear();
    champ_[0] = champ_[1] = -1;
    field_.clear();
    cue_ = 0;
    pend.ev = 0;
    follow_.ev = 0;
}

// Notes who is wrestling.
void Director::set_field(const int* ids, const bool* female, int n) {
    field_.clear();
    for (int i = 0; i < n; i++) if (ids[i] >= 0) field_.push_back({ ids[i], female[i] });
}

// Whether a clip was said recently.
bool Director::recent(int c) const { return said_ago(c) < (int)last_said.size(); }

// How many clips ago a clip was said: 0 the last one; the size of the ring if it is not in it.
int Director::said_ago(int c) const {
    const int n = (int)last_said.size();
    for (int back = 0; back < n; back++) {
        const int at = (int)((last_pos + (size_t)n - 1 - (size_t)back) % (size_t)n);
        if (last_said[(size_t)at] == c) return back;
    }
    return n;
}

// A line for the event: the wrestler's own (by name) first when asked and he has some he wasn't just
// named in, else the general ones; never one of the last 160 said; his/her lines by sex.
int Director::pick(int ev, int a, int b, bool female, uint64_t now_ms, bool named_first, int move) {
    chain_ = -1;
    chain_before_ = false;
    const std::vector<int>& L = by_ev[ev];
    if (L.empty()) return -1;
    char sex = female ? 'F' : 'M';
    // The lines that ask for something in particular -- this move, this kind of match, this arena -- if any fit, most of the
    // time: a strong preference at the open and close, a natural mix in the quiet moments and the action.
    const bool has_ctx = (place_ != 0) || (mode_mask_ != 0u) || !arena_tag_.empty();
    const bool numbered = ev == EV_RUMBLE_ENTRY || ev == EV_RUMBLE_FINAL_FOUR || ev == EV_TIME_LEFT;
    const bool by_place = has_ctx && ((ev == EV_MATCH_START || ev == EV_SIGN_OFF) ? frand() < 0.85f :
                                      ev == EV_FILLER ? frand() < 0.30f :
                                      frand() < 0.65f);
    const bool by_event = numbered || (move != -1 && frand() < 0.75f) || (repeat_ && frand() < 0.7f);
    // One or two lines that would come first are not asked every time, or the same one is said match after match: half the
    // time with one of them, three times in four with two, always from three on.
    auto enough = [&](int n) { return n >= 3 || frand() * 4.0f < (float)(n + 1); };
    auto fresh_name = [&](int w) { return w >= 0 && !(named_at[w & 0xFFF] && now_ms - named_at[w & 0xFFF] < 15000); };
    auto try_pick_splice = [&]() -> int {
        int pickc = -1, n = 0;
        for (int c : L) {
            const Clip& k = clip[c];
            if (k.wrestler != -2 || !usable(c) || recent(k.data)) continue;
            if (want_spk_ && (k.combined || toupper((unsigned char)k.speaker) != want_spk_)) continue;
            if (!k.victim && k.sex != '-' && k.sex != sex) continue;
            const int who = k.victim ? b : a;
            about_ = who;
            if (!line_fits(k, ev, move) || !fresh_name(who) || !has_name(who, c)) continue;
            if (frand() * ++n < 1.0f) pickc = c;
        }
        if (pickc >= 0) {
            const int who = clip[pickc].victim ? b : a;
            chain_ = name_for(who, pickc);
            if (chain_ >= 0) {
                chain_before_ = clip[pickc].splice_prefix;
                ctx_ = { ev, a, b, move, female, repeat_, cue_ };
                return pickc;
            }
        }
        return -1;
    };
    // Dynamic runtime name-spliced calls: both suffix ("What a kick by [Kurt Angle!]") and prefix ("[Sting] makes the tag!").
    // Higher frequency when WCW's Tony Schiavone is in the booth since Mayhem relies heavily on runtime name splicing.
    const float eff_splice_chance = ((booth_mask_ & BOOTH_TONY) != 0u) ? 0.42f : SPLICE_CHANCE;
    if (splice_on_ && frand() < eff_splice_chance) {
        const int sp = try_pick_splice();
        if (sp >= 0) return sp;
    }
    // Whether line c can be said now, as one of a wrestler's own (named) or as a general one. (Lead-ins: only as a
    // spliced call, above.)
    auto can_say = [&](int c, bool named, bool even_recent) {
        const Clip& k = clip[c];
        if (k.wrestler == -2) return false;
        const int who = k.victim ? b : a;
        if (named ? (k.wrestler < 0 || k.wrestler != who || !fresh_name(k.wrestler)) : k.wrestler != -1) return false;
        if (k.sex != '-' && k.sex != sex) return false;
        if (!usable(c)) return false;
        if (want_spk_ && (k.combined || toupper((unsigned char)k.speaker) != want_spk_)) return false;
        if (!even_recent && recent(k.data)) return false;
        about_ = who;
        return line_fits(k, ev, move);
    };
    std::vector<int> cand;
    int spare = -1;   // his own line, kept for when no general one fits
    for (int pass = 0; pass < 2; pass++) {
        const bool named = (pass == 0) == named_first;
        if (named && !fresh_name(a) && !fresh_name(b)) continue;
        cand.clear();
        int n_tagged = 0;
        for (int c : L) if (can_say(c, named, false)) { cand.push_back(c); if (clip[c].tagged) n_tagged++; }
        const bool only_tagged = n_tagged > 0 && (by_event || (by_place && enough(n_tagged)));
        float total = 0;
        for (int c : cand) if (!only_tagged || clip[c].tagged) total += clip[c].weight;
        if (total <= 0) continue;
        float r = frand() * total;
        int last = -1;
        for (int c : cand) {
            if (only_tagged && !clip[c].tagged) continue;
            last = c;
            r -= clip[c].weight;
            if (r <= 0) break;
        }
        if (named && pass == 0 && !enough((int)cand.size())) { spare = last; continue; }
        ctx_ = { ev, a, b, move, female, repeat_, cue_ };
        return last;
    }
    if (spare >= 0) {
        ctx_ = { ev, a, b, move, female, repeat_, cue_ };
        return spare;
    }
    // all said lately: the general one said longest ago rather than nothing, for the must-say moments
    if (rules[ev].prio >= 8 && !want_spk_) {
        int best = -1, best_ago = -1;
        for (int c : L) {
            if (!can_say(c, false, true)) continue;
            const int ago = said_ago(clip[c].data);
            if (ago > best_ago) { best_ago = ago; best = c; }
        }
        if (best >= 0) ctx_ = { ev, a, b, move, female, repeat_, cue_ };
        return best;
    }
    return -1;
}

// A line for a quiet moment: about one of the men in the match (his own lines, or a general one), the others in it as
// the ones he faces.
int Director::pick_filler(uint64_t now_ms) {
    int a = -1, b = -1;
    bool female = false;
    if (!field_.empty()) {
        const size_t i = rnd() % field_.size();
        a = field_[i].id;
        female = field_[i].female;
        if (field_.size() > 1) b = field_[(i + 1 + rnd() % (field_.size() - 1)) % field_.size()].id;
    }
    cue_ = 0;
    repeat_ = false;
    return pick(EV_FILLER, a, b, female, now_ms, a >= 0 && frand() < 0.5f, -1);
}

// Handles a match event and returns the clip to say, or -1 for nothing. It
// takes account of whether commentary is on, the event's cooldown and chance,
// repeats of the same move by the same wrestler, and priority: a bigger
// moment cuts in on the line being said, and a line that can't cut in may be
// kept to be said a moment later.
int Director::event(int ev, int a, int b, int arg, bool female, uint64_t now_ms, int move, uint32_t cue) {
    if (!on_ || ev <= 0 || ev >= EV_COUNT_ || clip.empty()) return -1;
    const Rule& r = rules[ev];
    cue_ = cue;
    if (ev == EV_MATCH_START) match_start = now_ms;
    if ((ev == EV_MATCH_START || ev == EV_SIGN_OFF) && (arg & 0xFF)) place_ = arg & 0xFF;
    // the same move again by the same man (within half a minute): the "another one" lines
    if (replaying_) repeat_ = pend.repeat;
    else repeat_ = false;
    if (!replaying_ && a >= 0 && move >= 0 && (ev == EV_STRIKE || ev == EV_STRIKE_BIG || ev == EV_GRAPPLE || ev == EV_BIG_MOVE ||
                                ev == EV_SUBMISSION || ev == EV_AERIAL || ev == EV_FINISHER)) {
        auto& lm = last_move_by[a & 0xFFF];
        repeat_ = lm.first == move && now_ms - lm.second < 30000;
        lm = { move, now_ms };
    }
    // the same with an object: another shot with the one he just used; the same kind picked up again in this match
    if (!replaying_ && ev == EV_WEAPON_HIT && a >= 0 && arg != HELD_OTHER) {
        auto& ls = last_shot_by_[a & 0xFFF];
        repeat_ = ls.first == arg && now_ms - ls.second < 30000;
        ls = { arg, now_ms };
    }
    if (!replaying_ && ev == EV_WEAPON && arg > HELD_OTHER && arg < HELD_COUNT_) repeat_ = picked_up_[(size_t)arg]++ > 0;
    // ... and what he (thrown into the cage or the barricade: the other man) has already done in this match
    if (const int slot = counted_slot(ev, cue); !replaying_ && slot >= 0) {
        const int who = (ev == EV_CAGE || ev == EV_OUTSIDE_HIT) ? b : a;
        if (who >= 0) repeat_ = done_before_[(size_t)slot * 0x1000 + (size_t)(who & 0xFFF)]++ > 0;
    }
    bool busy = playing_ >= 0 && now_ms < until_;
    // Protect active spliced sentences (especially prefix "[Name] + phrase") from mid-name cut-ins:
    // competing events queue cleanly into pend and play right after the sentence completes!
    const bool splice_locked = busy && (now_ms < splice_lock_until_);
    // a bigger moment cuts in (3 above what's on); the live calls (the count, kick-outs, the finish) cut
    // in on anything not above them (unless a spliced sentence is mid-delivery).
    bool cuts = !splice_locked && (r.prio >= playing_prio_ + 3 || (r.prio >= 8 && r.prio >= playing_prio_));
    if (busy && !cuts) {
        // it may wait a moment for the line on now (fresh): kept, the highest such, for tick()
        const int eff_fresh = (splice_locked && r.prio >= 8) ? std::max(r.fresh, 2600) : r.fresh;
        if (eff_fresh && (!pend.ev || now_ms > pend.until || rules[pend.ev].prio <= r.prio)) {
            pend.ev = ev; pend.a = a; pend.b = b; pend.arg = arg; pend.female = female; pend.move = move; pend.repeat = repeat_; pend.cue = cue;
            pend.until = until_ + (uint64_t)eff_fresh;
            if (now_ms + (uint64_t)eff_fresh > pend.until) pend.until = now_ms + (uint64_t)eff_fresh;
        }
        return -1;
    }
    if (r.cooldown && ev_last[ev] && now_ms - ev_last[ev] < (uint64_t)r.cooldown) return -1;
    float ch = r.chance >= 1.0f ? 1.0f : r.chance * talk_scale[talk_ & 3];
    if (frand() >= ch) return -1;
    // the referee's count: JR's "One!" "Two!" lines are the count event's, by its number
    int c;
    if (ev == EV_COUNT) {
        chain_ = -1;
        chain_before_ = false;
        c = -1;
        const std::vector<int>& L = by_ev[ev];
        int k = 0;
        for (int x : L) {
            // [commentary2 2026-11-18] the number said: the index's tag "count:N" (the shipped recipe: tags, not the text --
            // tools/commentary/make_tags.py), or, in a pack with the text ("One", "Two", "Three"/"That's three"), from it
            const std::string& t = clip[x].text;
            int n;
            if (t.rfind("count:", 0) == 0) n = atoi(t.c_str() + 6);
            else {
                std::string l = t;
                for (char& ch : l) ch = (char)tolower((unsigned char)ch);
                n = (l.find("three") != std::string::npos || l.find('3') != std::string::npos) ? 3 :
                    (l.find("two") != std::string::npos || l.find('2') != std::string::npos) ? 2 : 1;
            }
            if (n == arg && usable(x) && !recent(clip[x].data) && (frand() * ++k) < 1.0f) c = x;
        }
        ctx_ = { ev, a, b, -1, female, false, 0u };
    } else {
        // (the events whose arg the lines ask about: an entrant's number, how many are left, minutes left, the object held)
        const bool by_arg = ev == EV_RUMBLE_ENTRY || ev == EV_RUMBLE_FINAL_FOUR || ev == EV_TIME_LEFT ||
                            ((ev == EV_WEAPON || ev == EV_WEAPON_HIT) && arg != HELD_OTHER);
        const int eff_move = by_arg ? -(arg + 2) : move;
        c = pick(ev, a, b, female, now_ms, frand() < 0.6f, eff_move);
    }
    if (c < 0) return -1;
    ev_last[ev] = now_ms;
    return c;
}

// Called regularly: returns a clip to start now, or -1. In order of
// preference: a line kept waiting by event(), the other commentator's reply
// to the line just said, and, in a quiet stretch of a match, a filler line.
int Director::tick(uint64_t now_ms, bool in_match) {
    if (!on_ || clip.empty()) return -1;
    if (!in_match && !pend.ev && !follow_.ev) return -1;
    if (playing_ >= 0 && now_ms < until_) return -1;
    if (pend.ev) {
        int ev = pend.ev; pend.ev = 0;
        follow_.ev = 0;                     // (the moment has moved on)
        if (now_ms <= pend.until) {
            replaying_ = true;
            int c = event(ev, pend.a, pend.b, pend.arg, pend.female, now_ms, pend.move, pend.cue);
            replaying_ = false;
            if (c >= 0) return c;
        }
    }
    // another active commentator in the booth replying to the line just said (supports 2-man and 3+ man booths)
    if (follow_.ev) {
        auto f = follow_;
        follow_.ev = 0;
        if (now_ms >= f.at && now_ms - f.at < 1500 && f.target != 0 && (booth_mask_ & booth_bit_for(f.target)) != 0u) {
            // directly addressed partner answers most of the time; otherwise color/partner chimes in naturally
            const bool from_pxp = (f.from == 'J' || f.from == 'C' || f.from == 'T');
            float ch = f.to ? 0.75f : (from_pxp ? 0.35f * talk_scale[talk_ & 3] : 0.15f * talk_scale[talk_ & 3]);
            if (frand() < ch) {
                want_spk_ = f.target;
                bool rep = repeat_;
                repeat_ = f.repeat;
                cue_ = f.cue;
                int c = pick(f.ev, f.a, f.b, f.female, now_ms, frand() < 0.5f, f.ev == EV_RUMBLE_ENTRY ? -1 : f.move);
                // directly addressed and nothing of his for that moment: a quiet-moment reply from him
                if (c < 0 && f.to && in_match) c = pick_filler(now_ms);
                repeat_ = rep;
                want_spk_ = 0;
                if (c >= 0) { following_ = true; follow_.depth = f.depth + 1; return c; }
            }
        }
    }
    uint64_t quiet = last_any ? now_ms - last_any : (match_start ? now_ms - match_start : 0);
    if (!in_match || talk_ == 0 || quiet < (uint64_t)filler_gap[talk_ & 3]) return -1;
    int c = pick_filler(now_ms);
    if (c >= 0) ev_last[EV_FILLER] = now_ms;
    return c;
}

// the moments a line from the other man can follow (not the count, a cover, a quick kick-out)
static bool answerable(int ev) {
    switch (ev) {
    case EV_COUNT: case EV_PIN: case EV_KICKOUT_1: case EV_ROPE_BREAK: case EV_NONE: return false;
    default: return true;
    }
}

// Told that a clip has started playing: records who is speaking, what it was
// about, how long it lasts, and when the other commentator could come in.
void Director::started(int c, uint64_t now_ms) {
    if (c < 0 || c >= (int)clip.size()) return;
    // the booth: who said it, what about, and which active partner could reply next
    const Clip& k = clip[c];
    int depth = following_ ? follow_.depth : 0;
    following_ = false;
    follow_.ev = 0;
    const char who = (char)toupper((unsigned char)k.speaker);
    const uint32_t who_bit = booth_bit_for(who);
    const uint32_t other_mask = booth_mask_ & ~who_bit;
    const bool to = k.directed && k.partner != '-' && (other_mask & booth_bit_for(k.partner)) != 0u;
    if (!k.combined && who_bit != 0u && other_mask != 0u && answerable(ctx_.ev) && ctx_.ev == k.ev && (depth == 0 || (to && depth < 2))) {
        char target = 0;
        if (to) {
            target = k.partner;
        } else {
            // Pick among active booth partners (prefer color analysts K/B when play-by-play spoke, else any active partner)
            static constexpr char kOrder[5] = { 'K', 'B', 'C', 'J', 'T' };
            char cands[5];
            int nc = 0;
            const bool from_pxp = (who == 'J' || who == 'C' || who == 'T');
            if (from_pxp) {
                if ((other_mask & BOOTH_KING) && (who == 'J' || who == 'C')) cands[nc++] = 'K';
                if ((other_mask & BOOTH_BOBBY) && (who == 'T')) cands[nc++] = 'B';
            }
            if (nc == 0) {
                for (char ch : kOrder) {
                    if (ch != who && (other_mask & booth_bit_for(ch)) != 0u) cands[nc++] = ch;
                }
            }
            if (nc > 0) target = cands[rnd() % nc];
        }
        if (target != 0) {
            follow_.ev = ctx_.ev; follow_.a = ctx_.a; follow_.b = ctx_.b; follow_.move = ctx_.move;
            follow_.female = ctx_.female; follow_.repeat = ctx_.repeat; follow_.cue = ctx_.cue; follow_.from = who; follow_.target = target;
            follow_.to = to; follow_.depth = depth; follow_.at = now_ms + k.ms + 250;
        }
    }
    playing_ = c;
    playing_prio_ = rules[clip[c].ev].prio;
    until_ = now_ms + clip[c].ms + 250;      // (a breath after it)
    splice_lock_until_ = 0;
    if (k.wrestler == -2 && chain_ >= 0) {     // (the spliced name before or after the phrase)
        until_ += clip[chain_].ms + (chain_before_ ? CHAIN_PREFIX_GAP_MS : CHAIN_GAP_MS);
        splice_lock_until_ = until_;
        if (playing_prio_ < 9) playing_prio_ = 9;   // atomic spliced sentence: never cut off mid-name!
        last_said[last_pos++ % last_said.size()] = clip[chain_].data;
        if (clip[chain_].wrestler >= 0) named_at[clip[chain_].wrestler & 0xFFF] = now_ms;
        follow_.at = until_;
    }
    chain_ = -1;
    chain_before_ = false;
    last_any = until_;
    last_said[last_pos++ % last_said.size()] = clip[c].data;
    if (clip[c].wrestler >= 0) named_at[clip[c].wrestler & 0xFFF] = now_ms;
}

} // namespace comm
