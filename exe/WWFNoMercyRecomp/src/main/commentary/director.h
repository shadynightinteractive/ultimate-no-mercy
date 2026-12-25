// [arcade] Match commentary (Jim Ross & Jerry Lawler, from WWE '13's Attitude Era lines): the director.
// Platform-free: the exe (arcade_commentary.cpp) feeds it the mod's match events and plays what it
// picks; the test harness (commentary/sim.cpp) does the same from an event log.
//
// The pack (commentary.pak, made by gen/mkcommentary.py):
//   "NMCP" u32 version (2, 3 or 4), u32 clips, u32 lines, u32 index offset, u32 index length, u32 table offset
//   table: per clip u32 offset, u32 length (an Ogg Vorbis file, mono)
//   index: text, one line per line said (a clip can be several: one per event / wrestler), tab-separated:
//          clip, event, wrestler (No Mercy id, hex; - none; * a lead-in, his name follows -- v* the victim's), sex (M/F/-), milliseconds, weight,
//          move (the move it names, - none; "+move" / "+": a line for doing it again: "Another suplex!";
//          "@place": a line for where the match is -- @rumble (a Royal Rumble in its arena), @rrmatch (a Royal
//          Rumble anywhere), @raw, @smackdown, @kotr, @summerslam, @survivor, @wrestlemania: the arena; several conditions
//          can be joined with "," -- all must hold: "suplex,@floor", "@title,@belt:wcw_us" -- and "!" in front of one
//          means it must NOT hold: "!@tag"; "@champ": the wrestler it is about holds the title on the line), [version 3: source game (0 WWE '13, 1 Legends), speaker
//          (J / K / -),] [version 4: splice -- a lead-in's / name's "heat:dB" (how worked up he is at the join, its
//          level), - for the rest,] text -- [commentary2 2026-11-18] or, in packs made from the shipped recipe, a TAG instead
//          of the text: "way:N" (a name said the same way), "count:N" (the number a count line says), - (the rest)
// all little-endian. The pack may be in parts (commentary.pak, .pak.1, ...): read as one.
#pragma once
#include <cctype>
#include <cstdint>
#include <string>
#include <vector>

namespace comm {

constexpr int CHAIN_GAP_MS = 40;         // between a lead-in and the name after it
constexpr int CHAIN_PREFIX_GAP_MS = 20;  // between a spliced name prefix and the follow-up phrase ("Sting" + "makes the tag!")
constexpr int CHAIN_FADE_MS = 20;        // the first clip's last moment eased out at the splice join
constexpr float SPLICE_CHANCE = 0.25f;   // how often a moment that could get a spliced call gets one (else the usual lines)
constexpr float SPLICE_HEAT = 0.5f;      // a name joins a lead-in only if he's about as worked up in both

// What the mod reports (recomp_arcade_comm_event's first argument). Keep in step with the mod's
// src/commentary.c and gen/mkcommentary.py's CATEGORIES.
enum Event : int {
    EV_NONE = 0,
    EV_MATCH_START,     // the bell
    EV_LOCKUP,          // a collar-and-elbow tie-up
    EV_STRIKE,          // a punch / kick that lands
    EV_STRIKE_BIG,      // a running or strong strike that lands
    EV_GRAPPLE,         // a weak grapple move
    EV_BIG_MOVE,        // a strong grapple move (slam, suplex, driver)
    EV_KNOCKDOWN,       // put down on the mat
    EV_REVERSAL,        // a counter
    EV_SPECIAL,         // SPECIAL! lit up
    EV_FINISHER,        // a special move hits
    EV_PIN,             // a cover
    EV_COUNT,           // the referee's count: arg 1, 2, 3
    EV_KICKOUT_1,       // kicked out at one
    EV_KICKOUT_2,       // kicked out at two (a near fall)
    EV_PINFALL,         // the three count
    EV_SUBMISSION,      // a submission hold applied
    EV_ROPE_BREAK,      // out of a hold by the ropes
    EV_ESCAPE,          // out of a hold / pin some other way
    EV_TAP_OUT,         // submits
    EV_OUTSIDE,         // goes out to the floor
    EV_BACK_IN,         // back in the ring
    EV_OUTSIDE_HIT,     // a move on the floor / into the steps / barricade
    EV_TOP_ROPE,        // climbing the turnbuckle
    EV_AERIAL,          // a move off the top that hits
    EV_AERIAL_MISS,     // ... that misses
    EV_WEAPON,          // a weapon picked up
    EV_WEAPON_HIT,      // a weapon shot
    EV_TABLE,           // through a table
    EV_BLOOD,           // busted open
    EV_TAG,             // a tag
    EV_SAVE,            // a partner breaks up a pin / hold
    EV_TAUNT,           // showboating
    EV_RUN_IN,          // someone comes down to interfere
    EV_DOMINATE,        // one man well on top (the director's filler, from the mod's damage numbers)
    EV_COMEBACK,        // the one who was down fights back
    EV_TIRED,           // both slow, a long match
    EV_ELIMINATION,     // out of a Rumble / over the top
    EV_RUMBLE_ENTRY,    // a Rumble entrant: arg = number
    EV_CAGE,            // a cage / cell spot
    EV_LADDER,          // a ladder spot
    EV_WIN,             // the match is over: a = the winner
    EV_DQ,              // disqualification / count out
    EV_ENTRANCE,        // walking out: a = the wrestler
    EV_SIGN_OFF,        // after the match, leaving
    EV_FILLER,          // nothing happening: the director's own
    EV_DANGER,          // a is in trouble (his spirit in the blue / taking a beating)
    EV_NAME,            // (not an event: a Superstar's name, said on its own -- the end of a spliced line)
    EV_HIAC_WALL_BREAK, // Hell in a Cell: door or wall panel broken open
    EV_HIAC_CLIMB,      // Hell in a Cell: climbing the outside of the Cell wall
    EV_HIAC_ROOF_FIGHT, // Hell in a Cell: brawling on top of the Cell roof
    EV_HIAC_THROW_OFF,  // Hell in a Cell: thrown off the top of the Cell
    EV_HIAC_ROOF_BREAK, // Hell in a Cell: crashing through the Cell roof into the ring
    EV_HIAC_ROOF_DIVE,  // Hell in a Cell: diving off the Cell roof to floor / table
    EV_RUMBLE_FINAL_FOUR, // Royal Rumble: Final Four / Final Three / Final Two countdown
    // How a match ended, when it was not a fall (EV_PINFALL / EV_TAP_OUT) or a win of another kind (EV_WIN).
    EV_COUNT_OUT,       // one side counted out: a = the winner, b = the one counted out
    EV_DOUBLE_COUNT_OUT, // both sides counted out
    EV_DRAW,            // no winner (the time ran out)
    EV_TITLE_WON,       // a new champion: a = him (said after the result)
    EV_TITLE_KEPT,      // the champion keeps his title: a = him (said after the result)
    // Falls and eliminations that do not end the match.
    EV_FALL_AHEAD,      // Iron Man: a scores a fall and leads
    EV_FALL_TIED,       // Iron Man: a scores a fall and draws level
    EV_PINNED_OUT,      // eliminated by a fall (not over the top rope): a = the one eliminated
    EV_TIME_LEFT,       // whole minutes left before the time limit: arg = minutes
    EV_COUNTOUT_NEAR,   // the referee's count on the men outside is getting high: a = one of them
    // Tag matches.
    EV_SAVE_HOLD,       // a partner breaks up a hold (EV_SAVE: a pin)
    EV_TAG_NEEDED,      // the legal man is in trouble and has a partner to tag: a = him
    EV_TAG_CALL,        // the man on the apron reaches for a tag: a = him
    EV_PARTNER_HURT,    // tagged in for a badly hurt partner: a = the fresh man, b = the hurt one
    // People who are not in the match.
    EV_RUN_IN_ATTACK,   // the one who ran in lands his first attack: a = him, b = the one hit
    EV_MANAGER,         // someone is at ringside with one of them: a = him
    // Steel cage and ladder spots (EV_CAGE: thrown into the cage or cell wall; EV_LADDER: fighting on the ladder).
    EV_CAGE_CLIMB,      // starts up the cage
    EV_CAGE_TOP,        // reaches the top of the cage
    EV_CAGE_OUT,        // over the top and on the way down
    EV_CAGE_PULLED,     // pulled or knocked off the cage: a = the one who falls
    EV_CAGE_DIVE,       // dives off the cage
    EV_LADDER_CLIMB,    // starts up a ladder
    EV_LADDER_TOP,      // reaches the top of a ladder
    EV_LADDER_FALL,     // falls or is knocked off a ladder: a = the one who falls
    EV_LADDER_DIVE,     // dives off a ladder
    EV_COUNT_
};

// Active match-mode bitmask for @mode commentary qualifiers (composable with @arena qualifiers).
enum ModeBit : uint32_t {
    MODE_NONE       = 0u,
    MODE_HIAC       = 1u << 0,   // @hiac
    MODE_RUMBLE     = 1u << 1,   // @rrmatch
    MODE_CAGE       = 1u << 2,   // @cage
    MODE_LADDER     = 1u << 3,   // @ladder
    MODE_SURVIVOR   = 1u << 4,   // @survivor_mode
    MODE_LUMBERJACK = 1u << 5,   // @lumberjack
    MODE_TAG        = 1u << 6,   // @tag
    MODE_FIRSTBLOOD = 1u << 7,   // @firstblood
    MODE_IRONMAN    = 1u << 8,   // @ironman
    MODE_GUESTREF   = 1u << 9,   // @guestref
    MODE_HARDCORE   = 1u << 10,  // @hardcore
    MODE_TITLE      = 1u << 11,  // @title
    MODE_TRIPLE     = 1u << 12,  // @triple (3-way free-for-all)
    MODE_FATAL4     = 1u << 13,  // @fatal4 (4-way free-for-all)
    MODE_SUBMISSION = 1u << 14,  // @submission (submission-only rules)
    MODE_BACKSTAGE  = 1u << 15,  // @backstage (fighting in a backstage area)
    MODE_SINGLES    = 1u << 16,  // @singles (1-on-1 match)
    MODE_NODQ       = 1u << 17,  // @nodq (disqualifications are off)
    MODE_NOCOUNT    = 1u << 18,  // @nocount (count-outs are off)
    MODE_HANDICAP   = 1u << 19,  // @handicap (one man against two)
    MODE_TORNADO    = 1u << 20,  // @tornado (a team match with everybody legal at once)
    MODE_ELIM       = 1u << 21,  // @elim (men are eliminated until one side is left)
    MODE_VACANT     = 1u << 22,  // @vacant (the title on the line has no holder)
};

// What is true of one event only (Director::event's cue), for the @floor / @corner / @wall / @slam /
// @slowcount / @fastcount / @onesided qualifiers.
enum CueBit : uint32_t {
    CUE_NONE   = 0u,
    CUE_FLOOR  = 1u << 0,   // @floor (it happens on the arena floor, outside the ring)
    CUE_CORNER = 1u << 1,   // @corner (it happens to a man in the corner)
    CUE_WALL   = 1u << 2,   // @wall (he was thrown into the barricade)
    CUE_SLAM   = 1u << 3,   // @slam (the move puts him down hard: a slam, a suplex, a dive... not a punch)
    CUE_SLOW   = 1u << 4,   // @slowcount (the guest referee took his time over the count)
    CUE_FAST   = 1u << 5,   // @fastcount (... or hurried it)
    CUE_ONE_SIDED = 1u << 6, // @onesided (the winner did nearly all of the damage)
};

// The object in a man's hands for EV_WEAPON / EV_WEAPON_HIT (the event's arg), for the @held:name qualifiers.
enum Held : int {
    HELD_OTHER = 0, HELD_BAT, HELD_SLEDGEHAMMER, HELD_NIGHTSTICK, HELD_BARBED, HELD_2X4, HELD_KENDO, HELD_POOLCUE,
    HELD_MICROPHONE, HELD_HEAD, HELD_BOTTLE, HELD_ROSES, HELD_CHAIR, HELD_TABLE, HELD_CHEESE, HELD_BELT, HELD_FOAM,
    HELD_STOPSIGN, HELD_TRASHCAN, HELD_STEPS, HELD_CAN, HELD_BOOK, HELD_BRIEFCASE, HELD_BELL, HELD_EXTINGUISHER,
    HELD_LADDER, HELD_GUITAR, HELD_BROOM, HELD_CANE, HELD_HOCKEY, HELD_SHOVEL, HELD_GOBLET, HELD_BOOMBOX, HELD_COUNT_
};
// The object's name in a @held: qualifier ("chair").
const char* held_name(int held);

// Active commentator booth bitmask (supports any combination: solo, duo, 3-man, all 5, or none).
enum BoothBit : uint32_t {
    BOOTH_NONE             = 0u,
    BOOTH_JR               = 1u << 0,  // 'J' Jim Ross
    BOOTH_KING             = 1u << 1,  // 'K' Jerry "The King" Lawler
    BOOTH_COLE             = 1u << 2,  // 'C' Michael Cole
    BOOTH_TONY             = 1u << 3,  // 'T' Tony Schiavone
    BOOTH_BOBBY            = 1u << 4,  // 'B' Bobby "The Brain" Heenan
    BOOTH_ATTITUDE_DEFAULT = BOOTH_JR | BOOTH_KING,
    BOOTH_WCW_DEFAULT      = BOOTH_TONY | BOOTH_BOBBY,
    BOOTH_ALL              = BOOTH_JR | BOOTH_KING | BOOTH_COLE | BOOTH_TONY | BOOTH_BOBBY,
};

inline uint32_t booth_bit_for(char ch) {
    switch (std::toupper(static_cast<unsigned char>(ch))) {
    case 'J': return BOOTH_JR;
    case 'K': return BOOTH_KING;
    case 'C': return BOOTH_COLE;
    case 'T': return BOOTH_TONY;
    case 'B': return BOOTH_BOBBY;
    default:  return 0u;
    }
}
// An event's name, and the event a name stands for.
const char* event_name(int ev);
int event_from_name(const std::string& s);

// Grammatical case for EV_NAME clips and runtime splice templates.
enum NameCase : uint8_t {
    NAME_CASE_BARE     = 0,  // Bare wrestler name ("Goldberg"): valid for prefix (*p/v*p) and bare-suffix (*/v*)
    NAME_CASE_BY       = 1,  // Prepositional "by [Name]" ("by Goldberg"): ONLY valid for *b/v*b suffix phrases, NEVER prefix
    NAME_CASE_EXCLUDED = 2,  // Other non-bare fragment ("and [Name]", etc.): never selected for splicing
};

// One condition of a line (Clip::move split at ","): a place / match qualifier, a move's name, a number, or "again".
struct Term {
    enum Kind : uint8_t { AT, MOVE, NUMBER, REPEAT } kind = MOVE;
    bool negated = false;     // "!...": must not hold
    int number = 0;           // NUMBER: the number after "#"
    std::string text;         // AT: with its "@"; MOVE: the move's words
};

// One line of the pack's index: which clip it is and when it may be said.
struct Clip {
    int data = -1;            // which clip of the pack (its sound)
    int ev = 0;
    int wrestler = -1;        // a line about this wrestler (by name); -1 none; -2 a lead-in ("What a kick by...")
                              // the name of the one it's about follows (his EV_NAME clip)
    bool victim = false;      // ... as the one a move was done to (the event's b)
    bool splice_prefix = false; // when wrestler == -2: false = phrase + NAME ("What a blow from [Sting]"), true = NAME + phrase ("[Sting] makes the tag!")
    uint8_t name_case = NAME_CASE_BARE; // NameCase: EV_NAME's spoken case OR suffix splice phrase's required name case
    char sex = '-';           // 'M' / 'F': says he / she
    uint32_t ms = 0;
    float weight = 1.0f;
    std::string move;         // its conditions as the pack has them ("" none)
    std::vector<Term> terms;  // ... split up: all must hold
    bool tagged = false;      // it asks for something in particular (a move, a place, a match type...). A line with only
                              // "!..." conditions is an ordinary line that is kept out where it would be wrong
    int src = 0;              // where it's from: 0 WWE '13 / WCW Mayhem, 1 Legends of WrestleMania
    char speaker = '-';       // 'J' Jim Ross, 'K' Jerry Lawler, 'C' Michael Cole, 'T' Tony Schiavone, 'B' Bobby Heenan, '-' unknown
    bool directed = false;    // true when speaking directly to a partner (encourages immediate partner reply)
    bool combined = false;    // true when two voices converse inside the same clip (uppercase multi-char e.g. CK/JK/TB)
    char partner = '-';       // primary partner referenced/addressed ('J','K','C','T','B', or '-' if none)
    uint32_t req_partners = 0u; // BoothBit mask of partner(s) that MUST be active in the booth for this line to play
    bool splice = false;      // a lead-in or a name made to be joined (pack v4): heat and db at the join
    float heat = 0.0f, db = 0.0f;
    std::string text;         // what is said, or the recipe's tag (way:N / count:N / -): only these two uses read it
};

// A clip that was said, and when.
struct Said { int clip; uint64_t at; };

// Picks what the commentators say: it is fed the match's events and answers with the clip to play.
class Director {
public:
    // Reads a pack held in memory (its table, its index). False if it isn't one.
    bool load(const uint8_t* pak, size_t size);
    // How many lines the index has; line i; where line i's sound is in the pack; move m's name ("" if not known).
    size_t clips() const { return clip.size(); }
    const Clip& at(int i) const { return clip[i]; }
    std::pair<uint32_t, uint32_t> sound(int i) const { return data_[clip[i].data]; }   // (offset, length)
    const std::string& move_name(int m) const { static std::string none; return m >= 0 && m < (int)move_name_.size() ? move_name_[m] : none; }

    // on: commentary at all; talk: 0 little .. 3 a lot (how often an ordinary moment gets a line);
    // sources: whose lines (bit 0 WWE '13, bit 1 Legends of WrestleMania; bit 2 the AI voice -- dropped 2026-11-19, never asked for)
    // splice: the spliced calls ("What a move by" + "Kurt Angle"), now and then
    void config(bool on, int talk, unsigned sources = 1, bool splice = true) { on_ = on; talk_ = talk; src_mask_ = (sources & 3) ? sources : (sources | 1); splice_on_ = splice; }

    // A match event at game time now_ms (milliseconds, steady). a / b: No Mercy wrestler ids (-1 none),
    // female: a is a woman (her lines say she). Returns the clip to start now, or -1.
    // playing_until: when the current clip ends (0: nothing playing).
    // move: the game's move number / 10; cue: CueBit, what is true of this event only
    int event(int ev, int a, int b, int arg, bool female, uint64_t now_ms, int move = -1, uint32_t cue = 0u);
    // Called every frame or so: silence long enough in a match -> a filler line (or -1)
    int tick(uint64_t now_ms, bool in_match);
    // the clip that started (the player calls it when it starts one the director picked)
    void started(int c, uint64_t now_ms);
    // Sets active match-mode bitmask (ModeBit) and arena/PPV tag (e.g. "@raw", "@wrestlemania", "@wcw").
    // belt: the title on the line ("ic", "wcw_us", ...; "" none), for @belt: qualifiers.
    // champ1 / champ2: who holds it going in (No Mercy ids; -1 nobody), for the @champ qualifier.
    void set_context(uint32_t mode_mask, const std::string& arena_tag, const std::string& belt = std::string(),
                     int champ1 = -1, int champ2 = -1) {
        mode_mask_ = mode_mask; arena_tag_ = arena_tag; belt_ = belt; champ_[0] = champ1; champ_[1] = champ2;
    }
    // Who is wrestling now (No Mercy ids, and whether each is a woman): the ones the quiet-moment lines may be about,
    // and the ones a @with: qualifier may ask for.
    void set_field(const int* ids, const bool* female, int n);
    // The match is over and left behind: what was known about it no longer holds (a line being said is finished).
    void leave_match();
    // Resolves a requested commentator booth bitmask against the speakers actually present in the loaded
    // commentary pack(s):
    //   - Requested speakers that are loaded stay active (booth_mask & available_speakers_).
    //   - If a WCW booth (Tony/Bobby) is requested without wcwmayhem.pak installed, falls back to JR & King
    //     when wwe13.pak is loaded.
    //   - If WWE '13 commentary (JR/King/Cole) is unavailable while only WCW Mayhem is loaded, non-WCW arenas
    //     stay silent (0) instead of leaking Tony & Bobby onto WWF/WWE arenas.
    uint32_t resolve_booth(uint32_t booth_mask) const {
        if (booth_mask == 0u) return 0u;
        if (available_speakers_ == 0u) return 0u;
        const uint32_t matched = booth_mask & available_speakers_;
        if (matched != 0u) return matched;
        constexpr uint32_t kWcw = BOOTH_TONY | BOOTH_BOBBY;
        if ((booth_mask & kWcw) != 0u && (BOOTH_ATTITUDE_DEFAULT & available_speakers_) != 0u) {
            return BOOTH_ATTITUDE_DEFAULT & available_speakers_;
        }
        return 0u;
    }
    void set_booth(uint32_t booth_mask) {
        requested_booth_mask_ = booth_mask;
        booth_mask_ = resolve_booth(booth_mask);
    }
    uint32_t booth() const { return booth_mask_; }
    uint32_t requested_booth() const { return requested_booth_mask_; }
    uint32_t available_speakers() const { return available_speakers_; }
    bool enabled() const { return on_; }
    // Nothing is playing any more.
    void stopped() { playing_ = -1; until_ = 0; splice_lock_until_ = 0; chain_ = -1; chain_before_ = false; }
    void reset();                       // a new match: forget who was named, timers
    // The clip playing now (-1: none).
    int playing() const { return playing_; }
    // who says the line on now: 'J' Jim Ross, 'K' Jerry Lawler, '-' not known (or none)
    char speaker() const { return playing_ >= 0 && playing_ < (int)clip.size() ? (char)toupper((unsigned char)clip[playing_].speaker) : '-'; }
    // the name to splice with the clip just picked, or -1 (chain_before(): true = NAME + clip, false = clip + NAME)
    int chain() const { return chain_; }
    bool chain_before() const { return chain_before_; }
    float chain_gain() const { return chain_gain_; }     // the name's level, to sit with the main clip's
    // When the clip playing ends (0: nothing playing); and the picks' random seed set (0 becomes 1).
    uint64_t until() const { return until_; }
    void seed(uint32_t s) { rng_ = s ? s : 1; }

private:
    // The director's own random numbers (xorshift): 32 bits, and a float in [0, 1).
    uint32_t rnd() { rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5; return rng_; }
    float frand() { return (rnd() & 0xFFFFFF) / float(0x1000000); }
    int pick(int ev, int a, int b, bool female, uint64_t now_ms, bool named_first, int move);
    int pick_filler(uint64_t now_ms);                  // a quiet-moment line, about one of the men in the match
    bool move_fits(const std::string& key, int move) const;
    bool line_fits(const Clip& k, int ev, int move) const;   // every condition of the line holds
    bool recent(int c) const;
    int said_ago(int c) const;                         // how many clips ago it was said (more than the ring holds: not lately)
    bool usable(int c) const {
        const Clip& k = clip[c];
        if (!((src_mask_ >> k.src) & 1u)) return false;
        if (booth_mask_ == 0u) return false;
        const uint32_t sb = booth_bit_for(k.speaker);
        if (sb != 0u) {
            if ((booth_mask_ & sb) == 0u) return false;
        } else {
            // Unlabeled ('-') legacy clips only play if JR or King is active
            if ((booth_mask_ & (BOOTH_JR | BOOTH_KING)) == 0u) return false;
        }
        // Strict partner-banter rule: if a line addresses or references partner(s), every referenced partner must be active!
        if (k.req_partners != 0u && (booth_mask_ & k.req_partners) != k.req_partners) return false;
        return true;
    }

    std::vector<Clip> clip;
    std::vector<std::pair<uint32_t, uint32_t>> data_;   // each clip's sound in the pack
    std::vector<std::string> move_name_;               // the game's move names (lower case), by number / 10
    std::vector<std::vector<int>> by_ev;
    std::vector<int> last_said;         // ring of recent clips (no repeats)
    size_t last_pos = 0;
    std::vector<uint64_t> ev_last;      // when each event last got a line
    uint64_t last_any = 0, match_start = 0;
    int playing_ = -1, playing_prio_ = 0;
    uint64_t until_ = 0;
    uint64_t splice_lock_until_ = 0; // protects active spliced sentences from mid-name cut-in interruptions
    bool on_ = true;
    int talk_ = 2;
    unsigned src_mask_ = 1;
    uint32_t rng_ = 0x1234567;
    std::vector<uint64_t> named_at;     // when a wrestler was last named (by id & 0xFFF)
    std::vector<std::pair<int, uint64_t>> last_move_by;   // each wrestler's last move (by id & 0xFFF) and when
    bool repeat_ = false;               // the move now is the same one he did just before
    int place_ = 0;                     // where the match is (the bell's arg): the venue + 1 (1 Raw is War .. 8
                                        // WrestleMania), | 0x80 a Royal Rumble
    uint32_t mode_mask_ = 0;            // active ModeBit bitmask (@hiac, @cage, @lumberjack, @survivor_mode, etc.)
    uint32_t booth_mask_ = BOOTH_ATTITUDE_DEFAULT; // effective active commentator BoothBit mask
    uint32_t requested_booth_mask_ = BOOTH_ATTITUDE_DEFAULT; // requested BoothBit mask before pack availability filtering
    uint32_t available_speakers_ = 0u;             // BoothBit mask of speakers present in loaded commentary pack(s)
    std::string arena_tag_;             // active arena/PPV tag ("@raw", "@wrestlemania", "@backlash", "@wcw", etc.)
    std::string belt_;                  // the title on the line ("" none)
    uint32_t cue_ = 0;                  // CueBit of the event being called
    struct Man { int id; bool female; };
    std::vector<Man> field_;            // who is wrestling now
    std::vector<std::pair<int, uint64_t>> last_shot_by_;   // each wrestler's last weapon shot (by id & 0xFFF): with what, when
    std::vector<int> picked_up_;        // how often each kind of object was picked up in this match
    std::vector<int> done_before_;      // how often each wrestler had each event that is counted (counted_slot) in this match
    int champ_[2] = { -1, -1 };         // who holds the title on the line (No Mercy ids; two for a tag title)
    mutable int about_ = -1;            // the wrestler the line being weighed is about, for @champ
    bool place_fits(const std::string& key, int ev, int move) const;
    // the booth: after one man's line an active partner may come in on the same moment (works for 2-man and 3-man booths)
    struct { int ev = 0, a = -1, b = -1, move = -1; bool female = false, repeat = false; uint32_t cue = 0; } ctx_;   // the line picked last: its moment
    struct { int ev = 0, a = -1, b = -1, move = -1; bool female = false, repeat = false; uint32_t cue = 0; char from = 0; char target = 0; bool to = false;
             int depth = 0; uint64_t at = 0; } follow_;
    char want_spk_ = 0;                 // pick(): only this man's lines (0: anyone's)
    bool following_ = false;            // the line picked is an answer
    int chain_ = -1;                    // the name clip to splice with the clip picked
    bool chain_before_ = false;         // true: NAME + clip (prefix); false: clip + NAME (suffix)
    std::vector<std::vector<int>> names_;   // each wrestler's name clips (by id & 0xFFF)
    // a name of his for lead-in `lead`: the same game's, about as worked up; each way of saying it as likely
    int name_for(int w, int lead);
    bool has_name(int w, int lead) const;
    bool name_fits(int n, int lead, bool strict_heat = true) const;
    bool splice_on_ = true;
    float chain_gain_ = 1.0f;
    struct { int ev = 0, a = -1, b = -1, arg = 0; bool female = false; uint64_t until = 0; int move = -1; bool repeat = false; uint32_t cue = 0; } pend;
    bool replaying_ = false;            // event() called again for the pending one (its repeat_ as it was)  // waiting for the line on now
};

} // namespace comm
