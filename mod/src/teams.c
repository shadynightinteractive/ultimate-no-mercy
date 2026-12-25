// teams.c -- N-on-N tag teams (2 .. 8 a side) on the per-slot match model (slots.c), and the Survivor Series
// elimination over them. New feature (Ultimate No Mercy) -- survivor, 2026-11-26. The design: docs\MATCH_SLOTS.md,
// section 4, "Survivor Series elimination / 3-on-3 .. 8-on-8 tag".
//
// THE TEAM LAYER. The match is the game's own tag match (match flags 0x2000, not the tornado rule 0x40): its slots 0..3
// are set up by the game as ever (0 and 2 legal in the ring, 1 and 3 on their apron, partners slot ^ 1). The men past
// two a side are extra slots (slots.c match_slots_add_at, job MS_JOB_TEAM), made COMPETITORS of the tag match here:
//   - the side of a slot is its bit 1 (slot & 2: team A 0, 1, 4, 5, 8, 9, 12, 13; team B 2, 3, 6, 7, 10, 11, 14, 15), the
//     game's own reading of a tag team's side wherever it asks the slot (the apron zones, tag_man_must_return; the corner,
//     ai_off_own_corner; plan 60's mirror). With an odd number a side one slot is left empty (3 a side: slot 5) so every
//     man's slot names his own side. Team A's men carry +0xE9 0x20 (the game sets it from match flags 0x10..0x80 for
//     slots 0..3: at_own_tag_corner and the corner tag read it);
//   - one LEGAL man a team (+0xE9 0x10, the game's "taking part"), the rest WAITING on their team's apron, in the game's own
//     tag corner (at_own_tag_corner: the apron in the team's quarter of the ring, x and z past 20 toward its corner): the
//     first where the game puts him (slot 1 / 3), the next across the ring post on the other side of the corner, then
//     further along the two sides, a line on the apron from the corner (the game's "in place" for a tag man, so its own
//     out-of-place count never sends one back);
//   - partners: a waiting man's partner (+0x0C) is his legal man (saves, double teams, the corner tag's hand-over all read
//     it); the legal man's partner is the man he tags next -- the waiting man who has waited longest (a player's legal man:
//     the nearest one on the apron), so the tags go round the whole team. The game's own tag does the rest: its computer
//     player walks to his partner and tags (plan 61, try_corner_tag), set_corner_tag_states plays it, hand_over_legal_man
//     moves the legal bit and the computer bit, state 146 sends the man tagged out back to his apron.
// Alone (elimination off) that is a plain N-on-N tag match: the first fall ends it, by the game's own decision.
//
// THE ELIMINATION LAYER (elimination on). Every fall on a man -- pinfall, submission, disqualification, count-out -- reaches
// the game's "a slot eliminated: is the match over?" (func_8011723C, logic.c arcade_elim_check, which asks teams_on_elim):
// his team has men left -> 0, the game records the elimination (end_match_with_result without the match's end: his +0x94
// out of the match, +0xE9 0x10 taken away) and the match goes on; his team's next man (the one who waited longest) becomes
// the legal man. The last man of a team out -> 1: the game ends the match (the same call the stock tag makes for its one
// fall). An eliminated man leaves the ring (the game's own state 150 for a man out of the match) and walks up the aisle to
// the back (his computer player's walk, plan 60's legs); out of sight he is hidden and put away.
//
// Never written here: a player's state, buttons or plan (a slot without the computer bit +0xE9 8). The referee's count on a
// waiting man is stopped (only the legal man may be pinned, the real rule); targets and plans are set for computer men only,
// and only when the team changes (a tag, an elimination), never step by step.
#include "arcade.h"
#include "gamefn.h"
#include "slots.h"

void removal_s(const char* s); void removal_num(s32 v); void removal_say(void);   // (the game's log: roster.c)

GAMEFN(s32, func_8012EC28, 0x8012EC28u, (u32 vec));     // quadrant_of_vector: the ring side (0..3) a point is on
GAMEFN(void, func_80116378, 0x80116378u, (s32 slot));   // stop_pin_count: the referee's count ended, its clock reset
GAMEFN(void, func_801166B8, 0x801166B8u, (s32 mode));   // update_count_out: mode 1 -- the count-out's clock and count reset
extern void func_80118A20(s32* win, s32* lose, u32 how, s32 tally);   // end_match_with_result (lists of 3, -1 ended; as story.c)
void plat_sound(u32 id);                                  // (hooks_recomp.c: func_800173C0, the match's sounds -- 1 the bell)

#define T_REC(s)        (SIXA_80159990 + 0x358u * (u32)(s))
#define T_TARGET        0x08u    // s32: the slot he is after
#define T_PARTNER       0x0Cu    // s32: his partner (the tag: partner_slot_c; his own slot: none)
#define T_STATE         0x14u    // s32: what he is doing
#define T_AREA          0x82u    // u16: 1 the ring, 2 the apron, 4 the floor outside
#define T_RESULT        0x94u    // u16: & 1 out of the match
#define T_ID            0xA0u    // s16: the Superstar (-1 nobody)
#define T_STAMINA       0xAAu    // s16
#define T_OUT_COUNT     0x54u    // s32: a tag man's steps out of his place (count_tag_man_out_of_place)
#define T_TAG_FLAGS     0xF2u    // u8: & 1 out of his place, & 2 told to go back (the tag rule), & 4 just tagged out
#define T_LEGAL_TIME    0xDCu    // s16: steps as the legal man (count_legal_man_time; the hand-over clears it)
#define T_TAG_STAMINA   0xDEu    // s16: his stamina when he came in (the hand-over sets it)
#define T_ROLE          0xE9u    // u8: & 8 the computer's, & 0x10 the legal man, & 0x20 team A's corner, & 4 / 2 / 1 others' roles
#define T_X             0xFCu
#define T_Y             0x100u
#define T_Z             0x104u
#define T_FACING        0x10Cu   // s32 0..4095
#define T_LAST_X        0x120u   // the last steps' positions (12 bytes each, to +0x15C): a teleport writes them too
#define T_LAST_END      0x15Cu
#define T_PIN_MAN       0x80159204u   // s32: the man the referee is counting (-1 none)
#define T_SLOT_CTRL     0x80189D10u   // s32 a slot: the controller the match reads for him (set_up_match_memory copies the
                                      //  menus' match_slot_controllers, NM_SLOT_PAD, into it; read_slot_controls reads it)
#define T_COUNT_LEFT    0x8016B594u   // s32: the count-out's numbers still to come (update_count_out; 0: the next step decides --
                                      //  while the count-out runs: with count-outs off it is 0 at every step, see teams_step)
#define T_COUNT_SHOWN   0x8016B578u   // s32: the count-out's numbers shown so far (update_count_out mode 3 counts it up, mode 1 clears)
#define T_COUNT_ON      0x80162A80u   // u8: bit 0 the count-out runs in this match (update_count_out mode 0: count-out kind != 0)
#define T_AREA_NOW      0x80159628u   // s32: the area the match is in (under 10 the ring's: update_count_out counts only there)
#define T_STRUCK_BY     0x00u         // s32: the man whose blow last landed on him (the game's winner of a fall)
#define T_MATCH_FRAMES  0x801532C0u   // u16: 0xFFFF outside a match
#define T_TAG_SPOTS     0x80146538u   // s16 x, z a slot (4 slots): the tag match's start places (odd slots: the apron)
#define T_SIDE_ANGLES   0x8014D1E8u   // s32 a ring side: the facing of a man on that side's apron (set_up_match_wrestlers)
#define T_RULES         0x800A9950u   // the match's rules: 0x40 the tornado tag
#define T_AI_CURRENT    0x8015A6F0u   // the computer player's record while it decides a slot
#define T_PLAN_SAME     0x8018A130u   // u16 a slot: run_cpu_step's steps with one plan (reset as a plan is given)
#define AI_PLAN         0x00u
#define AI_STEP         0x04u
#define AI_SUB          0x08u
#define AI_HELD         0x0Cu
#define AI_PRESSED      0x0Eu
#define AI_BUILT        0x10u    // u16: plan 60's walk: the D-pad it holds
#define AI_COUNT        0x18u    // s32: plan 60's walk: the steps left
#define AI_TSTATE       0x56u
#define AI_FLAGS        0x80u
#define P_WAIT          55       // ai_plan_55_wait_for_target: no buttons
#define P_WALK          60       // ai_plan_60_walk_back_along_apron: its step 1 holds +0x10 for +0x18 steps (a walk leg)

#define T_SECOND        30
#define T_APRON_IN      120.0f   // the line of waiting men on the apron past the first of a side: the first this far from the
#define T_APRON_STEP    30.0f    //  side's middle (the game's apron walk reaches ~120), the next ones this much nearer it
#define T_APRON_MIN     60.0f    // ... and never nearer the side's middle than this: the game's tag zone is past 20
                                 //  (at_own_tag_corner), and a waiting man drifts up to ~40 from his place (svfix 11-28:
                                 //  with the innermost place at 40, 4-16% of the apron samples stood outside the zone, where
                                 //  no tag reaches him and the player's C-up beside him went out through the ropes)
#define T_AISLE_Z       620.0f   // the aisle, just up from its mouth by the ring (z 530)
#define T_BACK_Z        1150.0f  // up the ramp: past here an eliminated man is out of sight (hidden, put away)
#define T_EXIT_MAX      (35 * T_SECOND)   // an eliminated man is put away at most this long after his elimination
#define T_PARK_Z        7000.0f

enum { T_EXIT_NONE = 0, T_EXIT_RING, T_EXIT_WALK, T_EXIT_GONE };

typedef struct {
    u8 team[NM_SLOTS_CAP];      // 0 team A, 1 team B, 0xFF none (an empty slot)
    u8 state[NM_SLOTS_CAP];     // MS_LEGAL / MS_WAITING / MS_ELIMINATED
    u32 since[NM_SLOTS_CAP];    // the step he last began waiting (the longest waiting is tagged next)
    u8 exit[NM_SLOTS_CAP];      // T_EXIT_*
    u8 leg[NM_SLOTS_CAP];       // his walk out: the waypoint he is walking to
    u16 exit_t[NM_SLOTS_CAP];   // steps since his elimination
    s32 prev_tgt[NM_SLOTS_CAP]; // each man's target as the last step left it (the hand-over's side-writes are put back)
    s32 st_last[NM_SLOTS_CAP]; u16 st_steps[NM_SLOTS_CAP];   // (QA: his state and how long he has been in it)
    int live, armed, per_side, elim, slots, legal[2], left[2], winner, over;
    u32 steps;
    // QA (state.csv lj_a .. lj_h while a team match is up; the game's log "teams:" lines)
    u32 q_tags[2], q_elims, q_legal_seen, q_elim_mask, q_apron, q_pins_stopped, q_left_ring, q_gone, q_next_legal, q_stray,
        q_picks, q_tagged_in, q_ring_max, q_waiting_in, q_errors, q_qa, q_targets_fixed, q_pairs_kept, q_stuck, q_countouts, q_walked, q_takeovers, q_player_acts, q_player_steps, q_player_first;
    u8 q_player_slot, q_player_team;
    int last_out;
    int co_final;                       // (the last man of a side counted out, for the game's end check: teams_co_call)
    u16 floor_t[NM_SLOTS_CAP];          // (svfix QA: steps each legal man has been on the floor outside the ring, without a break)
    u32 q_co_shown, q_co_floor_min, q_floor_max, q_floor_steps;   // (svfix QA: the count-outs' last number shown, the shortest time
                                        //  on the floor before one, the longest a legal man stayed out, legal-man steps outside)
} Teams;
static Teams tm;
#ifdef ARCADE_TEST
static s8 hud_corner[NM_SLOTS_CAP], hud_pic[NM_SLOTS_CAP];   // (the HUD: each panel's corner and picture -- teams_hud, below)
#endif
static int tm_pending_n, tm_pending_elim;
int teams_trace;                 // (QA: the game's log traces every man every 5 s -- logic.c sets it for a QA team match)

#ifdef ARCADE_TEST
static u32 rec(int s) { return T_REC(s); }
static int present(int s) { return RDS16(rec(s) + T_ID) != -1; }
static int cpu(int s) { return (RD8(rec(s) + T_ROLE) & 8) != 0; }   // (the computer plays him: the game runs his AI)
static float wx(int s) { return *(volatile float*)(rec(s) + T_X); }
static float wz(int s) { return *(volatile float*)(rec(s) + T_Z); }
static float fabs_f(float v) { return v < 0 ? -v : v; }
static float sqrt_f(float v) { if (v <= 0) return 0; float x = v > 1 ? v : 1; for (int i = 0; i < 20; i++) x = 0.5f * (x + v / x); return x; }
static float dist2(int a, int b) { float dx = wx(a) - wx(b), dz = wz(a) - wz(b); return sqrt_f(dx * dx + dz * dz); }
static int other(int t) { return t ^ 1; }
#endif

// Shared RDRAM state accessed by logic.c, native_story.cpp, native_teams.cpp, and native_teams_rt.cpp:
int sv_size = 4, sv_pick, sv_pick_b;       // F2 > SURVIVOR SERIES > MEN A SIDE (2..8), TEAM 1 / TEAM 2 PICKED (0 random, 1 select)
static int sv_armed;
u32 sv_rules_word; int sv_rules_set;        // (logic.c keeps them: config survivor_rules_lo / _hi / _set)
u32 dbg_sv_rules;                           // (QA: loads given ours | stores taken << 8 | defaults made << 16 | count-out row << 24)
u32 dbg_sv_rules_qa;                        // (QA, logic.c: the RULES page driver -- qa_sv_rules_co)
u32 dbg_sv_boxes;                           // (QA: the boxes the panel was last given | frames drawn so << 8)
u32 dbg_sv_panel_calls, dbg_sv_panel_last;  // (QA: calls | their last kind & 0xF << 16 | count << 20 | asked for << 24 | n << 28)
static s32 sv_box_frame[16][4], sv_box_photo[16][4], sv_box_mark[16][4], sv_box_idle[16][4];
static char sv_caption_text[64], sv_sole_name[24], sv_result_text[64];
static int sv_sole, sv_result;
static const char sv_cap_default[] = "Survivor Series";
int arcade_draw_lumberjacks(u16* ids, u8* looks, int n, const u16* not_these, int n_not);   // (logic.c: the pool, wrestlers only)

void teams_story_share_fill(u32* ptrs) {
    ptrs[23] = (u32)&sv_result;
    ptrs[24] = (u32)&sv_sole;
    ptrs[25] = (u32)sv_caption_text;
    ptrs[26] = (u32)sv_sole_name;
    ptrs[27] = (u32)sv_result_text;
    ptrs[28] = (u32)&tm.live;
    ptrs[29] = (u32)&tm.elim;
    ptrs[30] = (u32)&sv_armed;
    ptrs[31] = (u32)&tm_pending_n;
    ptrs[32] = (u32)&tm_pending_elim;
    ptrs[33] = (u32)sv_cap_default;
}

#ifdef ARCADE_TEST
// the slots of a side for n a side: team A 0, 1, 4, 5, 8, 9 ..., team B 2, 3, 6, 7, 10, 11 ... (slot & 2: the side)
static int side_slot(int t, int k) { return ((k >> 1) << 2) | (t << 1) | (k & 1); }
static int count_for(int n) { int a = side_slot(0, n - 1), b = side_slot(1, n - 1); return (a > b ? a : b) + 1; }

// ---- arming: the next match is an n-a-side tag match -----------------------------------------------------------------
// ids / looks: team A's men past the first two (n - 2 of them), then team B's (n - 2); the match itself must be the game's
// tag match (its slots 0..3 the four the menus or the QA set filled). elim: the Survivor Series rule. -> the slots, 0 none.
int teams_arm(int n, int elim, const u16* ids, const u8* looks) {
    tm_pending_n = 0;
    if (n < 2 || n > 8) return 0;
    int count = count_for(n);
    u16 rid[NM_SLOTS_CAP]; u8 rlook[NM_SLOTS_CAP];
    int next[2] = { 0, 0 };
    for (int s = 4; s < count; s++) {
        int t = (s >> 1) & 1, k = ((s >> 2) << 1) | (s & 1);   // (his side, and his place in it)
        rid[s - 4] = 0xFFFF; rlook[s - 4] = 0;                  // (0xFFFF: a slot kept empty)
        if (k < n) {
            int i = t * (n - 2) + next[t]++;
            rid[s - 4] = ids[i]; rlook[s - 4] = looks ? looks[i] : 0;
        }
    }
    tm_pending_n = n; tm_pending_elim = elim;
    removal_s("teams: armed "); removal_num(n); removal_s(" a side, elimination "); removal_num(elim);
    removal_s(", slots "); removal_num(count); removal_say();
    if (count <= 4) return 4;                                    // (two a side: the game's own tag match)
    return match_slots_add_at(4, count - 4, rid, rlook, MS_RULE_RINGSIDE, 0, MS_JOB_TEAM);
}
void teams_disarm(void) { tm_pending_n = 0; }

// ---- the request from the menus (round 3): a Survivor Series chosen -- Multi Play's / Versus's Survivor Series row ------
static int sv_m_size = -1, sv_m_pick = -1, sv_drawn, sv_n, sv_rule10 = -1, sv_drawn_mask = -1;
static u16 sv_pair[4], sv_ids[16]; static u8 sv_looks[16];
int arcade_picked_lumberjacks(u16* ids, u8* looks, int from, int n);                     // (logic.c: the select's picks from `from`)
int arcade_not_a_wrestler(u16 id);
static int eff_size(void) { int n = sv_m_size >= 2 ? sv_m_size : sv_size; return n < 2 ? 2 : n > 8 ? 8 : n; }
static int eff_pick(void) { return sv_m_pick >= 0 ? (sv_m_pick & 3) : ((sv_pick & 1) | (sv_pick_b & 1) << 1); }   // (bit 0 team 1 Select, bit 1 team 2)
static int sel_on;                         // (svfix: the select in team order -- 1 up, 2 its picks put in the game's order)
void survivor_arm(int on) { sv_armed = on; sel_on = 0; if (!on) { sv_drawn = 0; sv_m_size = sv_m_pick = -1; } }
void survivor_menu_set(int size, int pick) { sv_m_size = size; sv_m_pick = pick; }
int survivor_armed(void) { return sv_armed; }
int survivor_size(void) { return eff_size(); }

// ---- the Superstar Select in TEAM order (svfix) ---------------------------------------------------------------------------
// The play test of 7a574258: the select took the first two of the player's team, then the
// first two of the opposing team, even with that team on random. Wanted: the whole team for player
// 1, then the whole team for the CPU or player 2, with no move to the next team's selection until all of the first team
// is picked; a random team is passed over entirely, its boxes left as CPU.
// Why it ran in pairs: the select is the game's tag select -- its picks 0 / 1 are team 1's men (slots 0 / 1), 2 / 3 team 2's
// (slots 2 / 3), and set_up_match_from_picks (func_80136784) puts pick k in slot k; round 3 only added picks past the four
// for the men past two a side. So the game asked for A1 A2 B1 B2 and then the rest, and a Random team's first two were still
// picked by hand.
// Now the select takes the picks in team order: every man of each Select team, team 1's then team 2's (n each); a Random team
// is not on the select at all (its boxes the computer's). Pick j is the select's own next pick as ever (picks_placed); what
// changes is what pick j MEANS:
//   - the picks wanted (0x800A9582): n for each Select team;
//   - each pick's controller (+3, the PLAYER page's set_pick_controllers gave picks 0..3 theirs): a team's first two men keep
//     their own (team 1's picks 0 / 1, team 2's 2 / 3), the rest the computer's -- the controller of a pick is also who
//     picks it (set_menu_input_controller: pick_controller(picks_placed), the computer's picked on controller 1, as in a
//     stock tag select);
//   - the select's slide to the other team's screen (finish_select_and_pick_next_screen: when first_pick_of_team of the next
//     pick differs from the one kept at 0x8015B9E4 -- for the tag select every two picks) comes only where the team changes:
//     the kept value is set to the next pick's own while the next pick is still the same team's;
//   - when the menus set the match up from the picks (func_80136784, finalize_pre below), the picks are put in the game's
//     order -- team 1's first two, team 2's first two, team 1's men past two, team 2's -- with a Random team's whole team
//     drawn there (never the same person as anyone picked: arcade_draw_lumberjacks' not_these), so the game puts the right
//     men in slots 0..3 and teams_on_records takes the men past two from picks 4.. . Back on the select (B on the VS screen)
//     the picks go back to the select's order.
// Both teams Random: nothing to pick by team -- the select stays the game's own four (the first two a side) with the rest
// drawn, as before.
#define SEL_PICKS_WANTED 0x800A9582u        // s16: the picks the select asks for
#define SEL_PLACED       0x800BD948u        // s32: picks_placed -- the pick being made now
#define SEL_TEAM_FIRST   0x8015B9E4u        // s32: select_current_team_first_pick (finish_select_and_pick_next_screen's slide test)
#define SEL_REC          0x800A95A0u        // the picks: 12 bytes each (u16 Superstar, u8 costume, u8 controller)
GAMEFN(s32, func_8010B1C8, 0x8010B1C8u, (s32 pick));   // first_pick_of_team: the game's own team of a pick, for its slide
static u8 sel_orig[4], sel_layout[16], sel_saved[16][12];
static int sel_total, sel_scr = -1;
u32 dbg_sel_slides, dbg_sel_first_slide = 0xFF, dbg_sel_moved, dbg_sel_drawn, dbg_sel_restored;   // (QA: lj_u / lj_v)
static int sel_mask(void) { return eff_pick(); }
static int sel_teams(void) { int m = sel_mask(); return (m & 1) + ((m >> 1) & 1); }
static int sel_live(void) { return sv_armed && sel_mask() != 0; }
// pick j in the select's order -> its team and its place k in the team (j past the Select teams' picks: the Random teams' men)
static int sel_tk(int j, int* k) {
    int n = eff_size(), m = sel_mask();
    for (int pass = 0; pass < 2; pass++)
        for (int t = 0; t < 2; t++) {
            if (((m >> t) & 1) != (pass == 0)) continue;
            if (j < n) { *k = j; return t; }
            j -= n;
        }
    *k = 0; return -1;
}
// a man's index in the game's order: a team's first two its tag pair (0 / 1, 2 / 3), then team 1's men past two, team 2's
static int game_index(int t, int k) { int e = eff_size() - 2; return k < 2 ? 2 * t + k : 4 + t * e + (k - 2); }
static u8 sel_ctrl(int t, int k) { return k < 2 ? sel_orig[2 * t + k] : 0; }
// the picks the Superstar Select takes (logic.c, while the select is up): every man of each Select team
int survivor_select_picks(void) {
    if (!sel_live()) return 0;
    return sel_teams() * eff_size();
}
// logic.c, every frame of the menus: on the Superstar Select (on_select, its screen), or not
void survivor_select_step(int on_select, s32 scr) {
    if (!on_select) { if (sel_on == 1) sel_on = 0; sel_scr = -1; return; }   // (left the select unfinished: a fresh start next time)
    if (!sel_live()) return;
    int n = eff_size(), total = sel_teams() * n, placed = RDS32(SEL_PLACED);
    if (placed < 0 || placed > 16) return;
    sel_total = total;
    if (sel_on == 2 && placed > 0) {
        // back on the select after its picks were put in the game's order (B on the VS screen): the select's order again, the
        // picks past the one being made empty (the game took its last one off)
        for (int j = 0; j < total && j < 16; j++) for (u32 b = 0; b < 12; b++) RD8(SEL_REC + 12u * (u32)j + b) = sel_saved[j][b];
        for (int j = placed; j < 2 * n && j < 16; j++) RD16(SEL_REC + 12u * (u32)j) = 0xFFFF;
        sel_on = 1; dbg_sel_restored++;
        removal_s("teams: back on the select: the picks in team order again, "); removal_num(placed); removal_s(" placed"); removal_say();
    }
    if (sel_on != 1) {
        // a select starting: the PLAYER page's controllers for picks 0..3 (unless they are still the ones written here: the
        // select left and come back to without the PLAYER page in between)
        int ours = sel_on == 0 && sel_total > 0;
        for (int j = 0; j < total && j < 16 && ours; j++) ours = RD8(SEL_REC + 12u * (u32)j + 3u) == sel_layout[j];
        if (!ours) for (int j = 0; j < 4; j++) sel_orig[j] = RD8(SEL_REC + 12u * (u32)j + 3u);
        sel_on = 1; dbg_sel_slides = 0; dbg_sel_first_slide = 0xFF;
        removal_s("teams: the select in team order: "); removal_num(n); removal_s(" a side, team 1 "); removal_s(sel_mask() & 1 ? "Select" : "Random");
        removal_s(", team 2 "); removal_s(sel_mask() & 2 ? "Select" : "Random"); removal_s("; picks "); removal_num(total);
        removal_s("; controllers "); for (int j = 0; j < 4; j++) { removal_num(sel_orig[j]); removal_s(" "); } removal_say();
    }
    for (int j = 0; j < total && j < 16; j++) {
        int k, t = sel_tk(j, &k);
        sel_layout[j] = sel_ctrl(t, k);
        RD8(SEL_REC + 12u * (u32)j + 3u) = sel_layout[j];
    }
    // the slide to the other team's screen only where the team changes
    if (placed + 1 < total) {
        int k0, k1, t0 = sel_tk(placed, &k0), t1 = sel_tk(placed + 1, &k1);
        s32 next = func_8010B1C8(placed + 1);
        RDS32(SEL_TEAM_FIRST) = t0 == t1 ? next : (next == -1 ? -2 : -1);
    }
    // (QA) the select's screen changes while it is up: each a slide to the other team's screen, and the first one's pick
    if (sel_scr >= 0 && scr != sel_scr) { dbg_sel_slides++; if (dbg_sel_first_slide == 0xFF) dbg_sel_first_slide = (u32)placed; }
    sel_scr = scr;
}
// set_up_match_from_picks is about to read the picks (finalize_pre): the select's team order -> the game's order
static void sel_to_game_order(void) {
    if (!sel_live() || sel_on != 1) return;
    int n = eff_size(), total = sel_teams() * n, placed = RDS32(SEL_PLACED);
    if (placed < total) return;                                     // (the select not done: not ours to touch)
    u8 man[2][8][12];
    for (int j = 0; j < total && j < 16; j++) {
        for (u32 b = 0; b < 12; b++) sel_saved[j][b] = RD8(SEL_REC + 12u * (u32)j + b);
        int k, t = sel_tk(j, &k);
        for (u32 b = 0; b < 12; b++) man[t][k][b] = sel_saved[j][b];
    }
    // a Random team's men: drawn, never the same person as anyone picked (nor one another)
    u16 not_these[16]; int nn = 0;
    for (int j = 0; j < total && nn < 16; j++) { u16 id = RD16(SEL_REC + 12u * (u32)j); if (id && id < 0x1000) not_these[nn++] = id; }
    dbg_sel_drawn = 0;
    for (int t = 0; t < 2; t++) {
        if ((sel_mask() >> t) & 1) continue;
        u16 ids[8]; u8 looks[8];
        int got = arcade_draw_lumberjacks(ids, looks, n, not_these, nn);
        for (int k = 0; k < n; k++) {
            for (u32 b = 0; b < 12; b++) man[t][k][b] = 0;
            u16 id = k < got ? ids[k] : 0xFFFF;
            man[t][k][0] = (u8)(id >> 8); man[t][k][1] = (u8)id;     // (big-endian halfword, as RD16 reads it)
            man[t][k][2] = k < got ? looks[k] : 0;
            man[t][k][3] = sel_ctrl(t, k);
            if (k < got && nn < 16) not_these[nn++] = id;
        }
        dbg_sel_drawn += (u32)got;
    }
    for (int t = 0; t < 2; t++) for (int k = 0; k < n; k++) {
        u32 at = SEL_REC + 12u * (u32)game_index(t, k);
        for (u32 b = 0; b < 12; b++) RD8(at + b) = man[t][k][b];
    }
    sel_on = 2; dbg_sel_moved++;
    removal_s("teams: the picks in the game's order: team 1");
    for (int k = 0; k < n; k++) { removal_s(" "); removal_num(RD16(SEL_REC + 12u * (u32)game_index(0, k))); }
    removal_s("; team 2"); for (int k = 0; k < n; k++) { removal_s(" "); removal_num(RD16(SEL_REC + 12u * (u32)game_index(1, k))); }
    removal_s("; drawn "); removal_num((s32)dbg_sel_drawn); removal_say();
}
// ---- the Survivor Series' own RULES (svfix, launch) -------------------------------------------------------------------------
// (Count-out eliminations are required; the real rules eliminate by
// count-out): a Survivor Series starts with the game's 20 count-out ON. The game keeps each match type's RULES in its save --
// 14 packed words (the save image *0x800F6134 + 0x6E28, 4 bytes a slot) -- the RULES page opens on the type's slot
// (load_rules_for_context -> apply_rules_preset(0x4B + slot) -> load_rules_preset unpacks it into the page's rows
// 0x800AA044) and the rules played are packed back into it (apply_match_type_rules(1) -> store_rules_in_save). A new save
// fills the slots from the ROM's presets; the tag match's (preset 1) has COUNT OUT on its last choice, none at all. A
// Survivor Series is the game's tag match, so it would share the tag slot. Here it has its own slot word instead, the way
// the game keeps a type's rules: while a Survivor Series is asked for, the tag slot's load and store go through the
// Survivor Series' word (the tag slot's own word put back after each), so the stock tag match keeps its own rules and the
// player's own Survivor Series rules -- COUNT OUT too -- are kept for the next one (config survivor_rules_*). Before the
// player has ever played one: the ROM's own tag preset with COUNT OUT on its 20 count (row 2 = 1: set_match_flags_from_kind
// gives count-out kind 2, the count table's 20).
#define SV_RULE_ROWS   0x800AA044u          // the RULES page's rows (the match's rules)
#define SV_SAVE_IMAGE  0x800F6134u          // u32: the save image
#define SV_RULES_WORDS 0x6E28u              // + 4 x slot: the packed rules a match type
#define SV_ROM_PRESETS 0x800F5E78u          // 12 bytes a preset (the game's own)
#define SV_COUNT_OUT_20 1                   // the COUNT OUT row's choice for the 20 count
static int sv_rules_slot = -1, sv_load_swap, sv_apply_swap;
static u32 sv_slot_saved, sv_apply_words[14];
static u32 sv_tag_first; static int sv_tag_seen;   // (QA: the tag slot's word as first seen this run)
static u8 sv_tag_rows[12] __attribute__((aligned(8)));
static u32 sv_q_loads, sv_q_stores, sv_q_defaults, sv_q_tag_ok, sv_q_tag_co = 0xF;
GAMEFN(void, func_800E2B44, 0x800E2B44u, (s32 e, u32 dst));   // load_rules_preset
static u32 sv_word_at(int slot) { u32 img = RD32(SV_SAVE_IMAGE); return GAME_PTR(img) ? img + SV_RULES_WORDS + 4u * (u32)slot : 0; }
// load_rules_preset (func_800E2B44) is about to put preset e into rows dst
void survivor_rules_load_pre(s32 e, u32 dst) {
    sv_load_swap = 0;
    if (!sv_armed || e < 0x4B || e >= 0x4B + 14 || (dst | 0x80000000u) != SV_RULE_ROWS) return;
    u32 at = sv_word_at(e - 0x4B);
    if (!at) return;
    sv_rules_slot = e - 0x4B; sv_slot_saved = RD32(at); sv_load_swap = 1;
    if (!sv_tag_seen) { sv_tag_seen = 1; sv_tag_first = sv_slot_saved; }
    if (sv_rules_set) RD32(at) = sv_rules_word;                     // (the game unpacks the Survivor Series' own word)
}
void survivor_rules_load_post(void) {
    if (!sv_load_swap) return;
    sv_load_swap = 0;
    u32 at = sv_word_at(sv_rules_slot);
    if (at) RD32(at) = sv_slot_saved;                               // (the tag slot as it was)
    if (!sv_rules_set) {                                            // (never played: the ROM's tag preset, the 20 count on)
        for (u32 i = 1; i < 12; i++) RD8(SV_RULE_ROWS + i) = RD8(SV_ROM_PRESETS + 12u * (u32)sv_rules_slot + i);
        RD8(SV_RULE_ROWS + 2) = SV_COUNT_OUT_20;
        dbg_sv_rules += 1u << 16; sv_q_defaults++;
    } else { dbg_sv_rules += 1u; sv_q_loads++; }
    dbg_sv_rules = (dbg_sv_rules & 0x00FFFFFFu) | (u32)RD8(SV_RULE_ROWS + 2) << 24;
    removal_s("teams: the Survivor Series' RULES loaded ("); removal_s(sv_rules_set ? "its own" : "the tag preset, the 20 count");
    removal_s("): COUNT OUT row "); removal_num(RD8(SV_RULE_ROWS + 2)); removal_s(", slot "); removal_num(sv_rules_slot); removal_say();
}
// apply_match_type_rules (func_80134140) is about to store the rules played (apply 1) in the type's slot
void survivor_rules_apply_pre(s32 apply) {
    sv_apply_swap = 0;
    if (!sv_armed || !apply || sv_rules_slot < 0 || !sv_word_at(0)) return;
    for (int k = 0; k < 14; k++) sv_apply_words[k] = RD32(sv_word_at(k));
    sv_apply_swap = 1;
}
void survivor_rules_apply_post(void) {
    if (!sv_apply_swap) return;
    sv_apply_swap = 0;
    if (!sv_word_at(0)) return;
    int k = sv_rules_slot;
    for (int j = 0; j < 14; j++) if (RD32(sv_word_at(j)) != sv_apply_words[j]) k = j;   // (the slot the game stored in)
    u32 at = sv_word_at(k);
    sv_rules_word = RD32(at); sv_rules_set = 1;                     // (the Survivor Series' own, as the game packed them)
    for (int j = 0; j < 14; j++) RD32(sv_word_at(j)) = sv_apply_words[j];   // (every slot as it was: the tag match's own)
    plat_config_set("survivor_rules_lo", sv_rules_word & 0xFFFFu); plat_config_set("survivor_rules_hi", sv_rules_word >> 16);
    plat_config_set("survivor_rules_set", 1);
    dbg_sv_rules = ((dbg_sv_rules + (1u << 8)) & 0x00FFFFFFu) | (u32)RD8(SV_RULE_ROWS + 2) << 24;
    removal_s("teams: the Survivor Series' RULES kept (its own word; the tag slot untouched): COUNT OUT row "); removal_num(RD8(SV_RULE_ROWS + 2));
    removal_say();
    // (QA) the tag slot after it: its word as first seen this run, and its own COUNT OUT as the game unpacks it
    sv_q_stores++;
    sv_q_tag_ok = RD32(sv_word_at(sv_rules_slot)) == sv_tag_first;
    func_800E2B44(0x4B + sv_rules_slot, (u32)sv_tag_rows);
    sv_q_tag_co = sv_tag_rows[2];
    removal_s("teams: the tag slot after the Survivor Series' store: "); removal_s(sv_q_tag_ok ? "as it was" : "CHANGED");
    removal_s(", its COUNT OUT row "); removal_num(sv_q_tag_co); removal_say();
}

// The RULES page's tag row is the player's: a Survivor Series is a tag match with tags, never tornado (the RULES page's tag
// row 5) -- normal while the match flags are made (func_80136784, logic.c's finalize hooks round it), then put back.
#define T_RULE_ROWS 0x800AA044u            // u8[12]: the RULES page's choices; row 10 a tag match's (5 tornado)
void survivor_finalize_pre(void) {
    sel_to_game_order();                    // (svfix: the select's team order -> the game's, a Random team drawn)
    sv_rule10 = -1;
    if (!sv_armed || RD8(T_RULE_ROWS + 10) != 5) return;
    sv_rule10 = RD8(T_RULE_ROWS + 10); RD8(T_RULE_ROWS + 10) = 0;
}
void survivor_finalize_post(void) { if (sv_rule10 >= 0) RD8(T_RULE_ROWS + 10) = (u8)sv_rule10; sv_rule10 = -1; }
// The match card's caption (story.c story_card_text: the tag match's text 0xF0F1): "Survivor Series" while one is asked for
// After the match (round 3: the results name the sole survivor): with one man of the winning side left, the
// caption names him -- "Survivor Series: Sole Survivor <his name>" (his name as his match record has it, +0xDC, kept when
// the match ends: the records are the menus' again after it).
static void note_sole_survivor(void) {
    sv_sole = 0; sv_result = 1;
    int wt = tm.winner - 1, n = 0, who = -1;
    if (wt < 0) return;
    for (int s = 0; s < tm.slots; s++) if (tm.team[s] == wt && tm.state[s] != MS_ELIMINATED && present(s)) { n++; who = s; }
    if (n != 1) return;
    const char* head = "Survivor Series: Sole Survivor ";
    int k = 0;
    while (head[k] && k < 40) { sv_caption_text[k] = head[k]; k++; }
    u32 name = 0x80097FE0u + 0x114u * (u32)who + 0xDCu;
    int nk = 0;
    for (int i = 0; i < 20 && k < 62; i++) { char c = (char)RD8(name + (u32)i); if (!c) break; sv_caption_text[k++] = c; if (nk < 22) sv_sole_name[nk++] = c; }
    sv_caption_text[k] = 0; sv_sole_name[nk] = 0;
    sv_sole = 1;
    removal_s("teams: the sole survivor: slot "); removal_num(who); removal_s(" -- "); removal_s(sv_caption_text); removal_say();
}
// The results (screen 29, draw_results_panel): its middle has the match's time and the finish's text (text_for_code: id
// 0xF1AF + code, two lines at most, the game's table 0x800B6F58). After a Survivor Series the finish's text is ours, two
// lines in the box: with one man of the winning side left "Sole Survivor" over his name, else "Survivor Series" over the
// game's own words for the finish (Pinfall, Count out ...). (The box holds two lines under the time: the card has the
// "Survivor Series" caption.)
static u32 survivor_results_text(s32 id) {
    if (!sv_result || RDS16(NM_SCREEN) != 29 || id < 0xF1AF || id >= 0xF1C6) return 0;   // (0xF1C6.. are the W / L / D marks: draw_result_word)
    int k = 0;
    const char* a = sv_sole ? "Sole Survivor\n" : "Survivor Series\n";
    while (a[k] && k < 40) { sv_result_text[k] = a[k]; k++; }
    if (sv_sole) { for (int i = 0; sv_sole_name[i] && k < 62; i++) sv_result_text[k++] = sv_sole_name[i]; }
    else {
        u32 o = RD32(0x800B0000u + (u32)id * 4u + 0x6F58u);         // (the game's own text for it: its first line)
        if (o >= 0x80000000u && o < 0x80800000u)
            for (int i = 0; i < 20 && k < 62; i++) { char c = (char)RD8(o + (u32)i); if (!c || c == '\n') break; sv_result_text[k++] = c; }
    }
    sv_result_text[k] = 0;
    return (u32)sv_result_text;
}
u32 survivor_caption(s32 id) {
    { u32 r = survivor_results_text(id); if (r) return r; }
    if (id != 0xF0F1) return 0;
    if (sv_sole && !tm.live) return (u32)sv_caption_text;          // (the match over: the results)
    if (!(sv_armed || (tm_pending_n >= 2 && tm_pending_elim) || (tm.live && tm.elim))) return 0;
    return (u32)sv_cap_default;
}
// The match records have been built (slots.c's return hook; the menus build them as the select ends and again as they leave
// for the match): a Survivor Series asks for its men past two a side -- the same ones while the four are the same. 1: asked.
int teams_on_records(void) {
    sv_result = 0; sv_sole = 0;                                     // (a new match: the last one's results are gone)
    if (!sv_armed) return 0;
    u32 f = RD32(NM_MATCH_FLAGS);
    if (!(f & 0x2000u) || (f & 0x134000u)) return 0;                // (the game's tag match only)
    u16 four[4];
    for (int k = 0; k < 4; k++) { s32 id = RDS32(NM_SLOT_WRESTLER + 4u * (u32)k); if (id <= 0) return 0; four[k] = (u16)id; }
    int n = eff_size(), want = 2 * (n - 2), mask = eff_pick();
    if (sel_on == 2) mask = 3 | 4;                                  // (svfix: every man is in the picks, game order -- read them)
    int same = sv_drawn && sv_n == want && sv_drawn_mask == mask && sel_on != 2;
    for (int k = 0; k < 4 && same; k++) same = sv_pair[k] == four[k];
    if (!same) {
        // each team's men past two: picked on the select (its picks after the four: team 1's, then team 2's, for a team that
        // is Select), or drawn at random -- never the same person as anyone in the match already (the four, the picked men,
        // those drawn for the other team: arcade_draw_lumberjacks' not_these), wrestlers only (sameperson, rostertags)
        int e = n - 2, at = 4, got[2] = { 0, 0 };
        u16 ids[2][8]; u8 looks[2][8];
        if (e > 0) for (int t = 0; t < 2; t++) if (mask >> t & 1) { got[t] = arcade_picked_lumberjacks(ids[t], looks[t], at, e); at += e; }
        for (int t = 0; t < 2 && e > 0; t++) {
            if (mask >> t & 1) continue;
            u16 not_these[16]; int nn = 0;
            for (int k = 0; k < 4; k++) not_these[nn++] = four[k];
            for (int u = 0; u < 2; u++) for (int i = 0; i < got[u] && nn < 16; i++) not_these[nn++] = ids[u][i];
            got[t] = arcade_draw_lumberjacks(ids[t], looks[t], e, not_these, nn);
        }
        sv_n = 0;
        int each = got[0] < got[1] ? got[0] : got[1];             // (too few on one side: as many a side as both have)
        for (int t = 0; t < 2; t++) for (int i = 0; i < each; i++) { sv_ids[sv_n] = ids[t][i]; sv_looks[sv_n] = looks[t][i]; sv_n++; }
        for (int k = 0; k < 4; k++) sv_pair[k] = four[k];
        sv_drawn = 1; sv_drawn_mask = mask;
        int bad = 0; for (int i = 0; i < sv_n; i++) bad += arcade_not_a_wrestler(sv_ids[i]) != 0;
        removal_s("teams: a Survivor Series from the menus: "); removal_num(n); removal_s(" a side; team 1's men past two ");
        removal_s(mask & 1 ? "picked " : "drawn "); removal_num(got[0]); removal_s(", team 2's ");
        removal_s(mask & 2 ? "picked " : "drawn "); removal_num(got[1]); removal_s(" of "); removal_num(e > 0 ? e : 0);
        removal_s(" each; not wrestlers among the drawn "); removal_num(bad); removal_say();
        if (sv_n < want) { n = 2 + sv_n / 2; want = 2 * (n - 2); }   // (too few: as many a side as there are men for)
    }
    teams_arm(n, 1, sv_ids, sv_looks);
    return 1;
}
int teams_armed(void) { return tm_pending_n; }
int teams_live(void) { return tm.live; }
int teams_elim_live(void) { return tm.live && tm.elim && !tm.over; }

// ---- the apron line --------------------------------------------------------------------------------------------------
// his facing on the apron: the side the point is on, that side's angle (set_up_match_wrestlers does the same for 1 / 3)
static s32 apron_facing(int s) { s32 q = func_8012EC28(rec(s) + T_X); return (q >= 0 && q < 4) ? RDS32(T_SIDE_ANGLES + 4u * (u32)q) : RDS32(rec(s) + T_FACING); }
static void put_on_apron(int s, float x, float z) {
    u32 r = rec(s);
    float y = *(volatile float*)(r + T_Y);
    *(volatile float*)(r + T_X) = x; *(volatile float*)(r + T_Z) = z;
    for (u32 a = T_LAST_X; a + 8u <= T_LAST_END; a += 12u) { *(volatile float*)(r + a) = x; *(volatile float*)(r + a + 4u) = y; *(volatile float*)(r + a + 8u) = z; }
    RD16(r + T_AREA) = (u16)((RD16(r + T_AREA) & ~7u) | 2u);
    RDS32(r + T_FACING) = apron_facing(s);
}
// waiting man k of team t (k 0: where the game puts slot 1 / 3), along the team's two apron sides from its corner
static void apron_spot(int t, int k, float* x, float* z) {
    float x1 = (float)RDS16(T_TAG_SPOTS + 4u * (u32)(t * 2 + 1)), z1 = (float)RDS16(T_TAG_SPOTS + 4u * (u32)(t * 2 + 1) + 2u);
    float sx = x1 < 0 ? -1.0f : 1.0f, sz = z1 < 0 ? -1.0f : 1.0f, ax = fabs_f(x1), az = fabs_f(z1);
    int on_x = ax >= az;                                         // (his side: the apron line x = +-ax, else z = +-az)
    float line = on_x ? ax : az, along = on_x ? az : ax;         // (along: from the side's middle toward the corner)
    int side_x = (k & 1) ? !on_x : on_x;                         // (odd k: the other side of the corner, the same distance)
    // (the first of each side at the game's tag spot (180 from the side's middle: where it puts slot 1 / 3, and where the
    //  game's climb back onto the apron, state 146, lands a man); the others inside the game's apron walk, which reaches
    //  about 120 from the middle -- 120, 90, 60 (svfix 11-28; were 110, 75, 40) -- so a man knocked off walks back to his
    //  place (apronaudit fix 3) and the innermost one, with his drift, stays in the team's tag zone)
    float a = (k >> 1) == 0 ? along : T_APRON_IN - T_APRON_STEP * (float)((k >> 1) - 1);
    if (a < T_APRON_MIN) a = T_APRON_MIN;
    if (side_x) { *x = sx * line; *z = sz * a; } else { *x = sx * a; *z = sz * line; }
}

// ---- partners: a waiting man's is his legal man; the legal man's the man he tags next --------------------------------
static void set_partner(int s, int p) { if (RDS32(rec(s) + T_PARTNER) != p) RDS32(rec(s) + T_PARTNER) = p; }
static int on_apron(int s) { return (RD16(rec(s) + T_AREA) & 7u) == 2u; }
static int pick_next(int t) {
    int L = tm.legal[t], best = -1, near_best = -1; u32 since = 0xFFFFFFFFu; float nd = 1e9f;
    for (int pass = 0; pass < 2 && best < 0; pass++)            // (on the apron first; then any of them)
        for (int s = 0; s < tm.slots; s++) {
            if (tm.team[s] != t || tm.state[s] != MS_WAITING || !present(s)) continue;
            if (pass == 0 && !on_apron(s)) continue;
            if (tm.since[s] < since) { since = tm.since[s]; best = s; }
            float d = L >= 0 ? dist2(L, s) : 0; if (d < nd) { nd = d; near_best = s; }
        }
    if (L >= 0 && !cpu(L) && near_best >= 0) return near_best;   // (a player's legal man: the one nearest him)
    return best;
}
// ONE PARTNER (b8): the legal man and the man he tags next are each other's partner -- the game's own tag pair, as in its
// two-a-side match; the other waiting men have none (+0x0C their own slot: the game's "a man without a partner"), so they
// wait on the apron (non_legal_man_free_to_act 0: they neither come in for saves nor roam) until the turn comes round to
// them. b6, every waiting man the legal man's partner: each fall broken up by three men at once, all eight brawling on the
// floor and backstage (where no count-out runs) -- 2 eliminations in 80 minutes of a 4-on-4.
static void relink(int t) {
    int L = tm.legal[t];
    int p = L >= 0 ? pick_next(t) : -1;
    for (int s = 0; s < tm.slots; s++) {
        if (tm.team[s] != t || !present(s) || s == L) continue;
        if (tm.state[s] == MS_ELIMINATED || s != p) set_partner(s, s);
        else set_partner(s, L);
    }
    if (L < 0) return;
    if (p >= 0 && RDS32(rec(L) + T_PARTNER) != p) tm.q_picks++;
    set_partner(L, p >= 0 ? p : L);
}
// a computer man's target: the other side's legal man (a player picks his own -- C-right)
static void aim(int s) {
    if (s < 0 || !cpu(s) || tm.state[s] == MS_ELIMINATED) return;
    int o = tm.legal[other(tm.team[s])];
    if (o >= 0 && RDS32(rec(s) + T_TARGET) != o) {
        s32 st = RDS32(rec(s) + T_STATE);
        if (st <= 3) RDS32(rec(s) + T_TARGET) = o;               // (only on his feet: in a hold or a move +0x08 is his pair's)
    }
}
static void aim_all(void) { for (int s = 0; s < tm.slots; s++) if (tm.team[s] != 0xFF && present(s)) aim(s); }

static void home_reset(void); static void home_set(int s, int kk); static void home_tag(int out, int in); static int teams_steady_partner(void);   // (more than three a side: below)
// ---- the tag zone of a team match (svfix 11-28) ------------------------------------------------------------------------------
// The game's tag reaches a man on the apron only "at his team's corner" (at_own_tag_corner, 0x801381E0, and only it reads these
// two ROM constants: past 20 on both x and z toward his corner -- f64 20.0 at 0x80151750 for the team with +0xE9 0x20, -20.0
// at 0x80151758 for the other), the quarter of the apron round a stock tag team's one waiting man. A team of three or more
// waits in a line along its two sides, and the game keeps the men on it about 66 apart (the bodies push each other: the
// apron_* traces), so a side's part of that quarter (20 .. 180 from the side's middle) holds three men at most -- the fourth
// of an 8-on-8's side is pushed past the line, out of every tag (the player's C-up before him went out through the ropes;
// f12 .. f15). With the team layer live the zone is the team's own two apron sides instead -- what "his corner" is for a
// team that waits along both: the same test with the bounds at the far ends of those sides (-260 / +260), so only the other
// team's two sides are out. Put back to the ROM's 20 / -20 whenever no team match is live (the stock tag match: as ever).
#define T_ZONE_HI  0x80151750u     // f64: the +0xE9 0x20 team's bound (x and z past it)
#define T_ZONE_LO  0x80151758u     // f64: the other team's (x and z under it)
static int zone_set;
static void zone_team(int on) {
    if (on == zone_set && !on) return;                            // (on: every step -- an overlay load would bring the ROM's back)
    *(volatile double*)T_ZONE_HI = on ? -260.0 : 20.0;
    *(volatile double*)T_ZONE_LO = on ? 260.0 : -20.0;
    zone_set = on;
}
void teams_zone_reset(void) { zone_set = -1; zone_team(0); }   // (slots.c match_slots_setup: every match starts with the ROM's)
#endif
// ---- set-up (slots.c match_slots_setup, after the game's set_up_match_wrestlers) --------------------------------------
extern void plat_teams_elim_mask(u32 mask);
extern void plat_teams_share(u32 ptrs);
extern void plat_teams_eliminate(s32 slot, u32 how);
extern u32 dbg_rt_calls, dbg_pm_calls, dbg_tl_calls, dbg_tl_dropped, dbg_tl_partner;
u32 dbg_rb_calls, dbg_rb_spared;      // (QA: the rebound/dive steps reached; teammates within reach (66) kept on the apron)
u32 dbg_ho_steps, dbg_ho_kept;        // (QA: the 147 steps in a team match; targets put back to their pair's man)
static u32 teams_share_ptrs[39] __attribute__((aligned(8)));
static int teams_shared;
static void teams_share_once(void) {
    if (teams_shared) return;
    teams_shared = 1;
    teams_share_ptrs[0]  = (u32)&tm.live;
    teams_share_ptrs[1]  = (u32)&tm.per_side;
    teams_share_ptrs[2]  = (u32)&tm.slots;
    teams_share_ptrs[3]  = (u32)tm.team;
    teams_share_ptrs[4]  = (u32)&dbg_rb_calls;
    teams_share_ptrs[5]  = (u32)&dbg_rb_spared;
    teams_share_ptrs[6]  = (u32)&dbg_ho_steps;
    teams_share_ptrs[7]  = (u32)&dbg_ho_kept;
    teams_share_ptrs[8]  = (u32)&tm.elim;
    teams_share_ptrs[9]  = (u32)&tm.over;
    teams_share_ptrs[10] = (u32)&tm.winner;
    teams_share_ptrs[11] = (u32)&tm.co_final;
    teams_share_ptrs[12] = (u32)&tm.last_out;
    teams_share_ptrs[13] = (u32)tm.legal;
    teams_share_ptrs[14] = (u32)tm.left;
    teams_share_ptrs[15] = (u32)tm.state;
    teams_share_ptrs[16] = (u32)tm.since;
    teams_share_ptrs[17] = (u32)tm.exit;
    teams_share_ptrs[18] = (u32)tm.leg;
    teams_share_ptrs[19] = (u32)tm.exit_t;
    teams_share_ptrs[20] = (u32)&tm.steps;
    teams_share_ptrs[21] = (u32)&tm.q_elims;
    teams_share_ptrs[22] = (u32)&tm.q_elim_mask;
    teams_share_ptrs[23] = (u32)&tm.q_next_legal;
    teams_share_ptrs[24] = (u32)&tm.q_legal_seen;
    teams_share_ptrs[25] = (u32)&tm.q_picks;
    teams_share_ptrs[26] = (u32)&tm.q_takeovers;
    teams_share_ptrs[27] = (u32)&tm.q_player_slot;
    teams_share_ptrs[28] = (u32)&tm.q_player_acts;
    teams_share_ptrs[29] = (u32)&tm.q_player_steps;
    teams_share_ptrs[30] = (u32)&sv_sole;
    teams_share_ptrs[31] = (u32)&sv_result;
    teams_share_ptrs[32] = (u32)sv_caption_text;
    teams_share_ptrs[33] = (u32)sv_sole_name;
    teams_share_ptrs[34] = (u32)&dbg_rt_calls;
    teams_share_ptrs[35] = (u32)&dbg_tl_calls;
    teams_share_ptrs[36] = (u32)&dbg_tl_dropped;
    teams_share_ptrs[37] = (u32)&dbg_tl_partner;
    teams_share_ptrs[38] = 0u;   // (sv_panel_args is native in native_teams_rt.cpp)
    plat_teams_share((u32)teams_share_ptrs);
}
void teams_share(void) { teams_share_once(); }
#ifndef ARCADE_TEST
extern void plat_tm_rt_share(u32 ptrs);
extern int plat_tm_arm(int n, int elim, const u16* ids, const u8* looks);
extern void plat_tm_disarm(void);
extern void plat_tm_sv_arm(int on);
extern void plat_tm_sv_menu_set(int size, int pick);
extern int plat_tm_sv_armed(void);
extern int plat_tm_sv_size(void);
extern int plat_tm_sv_select_picks(void);
extern void plat_tm_sv_select_step(int on_select, s32 scr);
extern void plat_tm_sv_rules_load_pre(s32 e, u32 dst);
extern void plat_tm_sv_rules_load_post(void);
extern void plat_tm_sv_rules_apply_pre(s32 apply);
extern void plat_tm_sv_rules_apply_post(void);
extern void plat_tm_sv_finalize_pre(void);
extern void plat_tm_sv_finalize_post(void);
extern int plat_tm_on_records(void);
extern int plat_tm_armed(void);
extern int plat_tm_live(void);
extern int plat_tm_elim_live(void);
extern int plat_tm_qa_on(void);
extern void plat_tm_sv_panel_args(u32 area);
extern void plat_tm_zone_reset(void);
extern void plat_tm_setup(int slots);
extern void plat_tm_area_change(void);
extern int plat_tm_co_call(void);
extern int plat_tm_on_elim(s32 slot);
extern void plat_tm_cpu(s32 s);
extern void plat_tm_cpu_pre(s32 s);
extern void plat_tm_step(void);
extern void plat_tm_after(void);
extern int plat_tm_hud(void);
extern void plat_tm_qa(u32 q);
extern void plat_tm_qa_more(u32 q);
extern void plat_tm_qa_pad(u32 pad);
extern void plat_tm_dodge(s32 s, int from_hook);
extern void plat_tm_dodge_watch(s32 s);
extern void plat_tm_aa_cpu(s32 s);
extern void plat_tm_aa_step(void);
extern void plat_tm_aa_qa(u32 q);
extern void plat_tm_aa_pad(u32 pad, int q);
extern void plat_tm_taunt_note(s32 s);
extern void plat_tm_taunt_measure(void);
int qa_sv_p1;
int qa_tag_reach;
int qa_apron;
int qa_sv_taunt_stock;
u32 dbg_taunt_kept, dbg_taunt_dropped;
static u32 tm_rt_share_ptrs[63] __attribute__((aligned(8)));
static u32 tm_rt_scratch[48] __attribute__((aligned(8)));
static int tm_rt_shared;
static void tm_rt_ensure_shared(void) {
    if (tm_rt_shared) return;
    tm_rt_shared = 1;
    teams_share_once();
    tm_rt_share_ptrs[0]  = (u32)&tm.live;
    tm_rt_share_ptrs[1]  = (u32)&tm.per_side;
    tm_rt_share_ptrs[2]  = (u32)&tm.slots;
    tm_rt_share_ptrs[3]  = (u32)tm.team;
    tm_rt_share_ptrs[4]  = (u32)&dbg_rb_calls;
    tm_rt_share_ptrs[5]  = (u32)&dbg_rb_spared;
    tm_rt_share_ptrs[6]  = (u32)&dbg_ho_steps;
    tm_rt_share_ptrs[7]  = (u32)&dbg_ho_kept;
    tm_rt_share_ptrs[8]  = (u32)&tm.elim;
    tm_rt_share_ptrs[9]  = (u32)&tm.over;
    tm_rt_share_ptrs[10] = (u32)&tm.winner;
    tm_rt_share_ptrs[11] = (u32)&tm.co_final;
    tm_rt_share_ptrs[12] = (u32)&tm.last_out;
    tm_rt_share_ptrs[13] = (u32)tm.legal;
    tm_rt_share_ptrs[14] = (u32)tm.left;
    tm_rt_share_ptrs[15] = (u32)tm.state;
    tm_rt_share_ptrs[16] = (u32)tm.since;
    tm_rt_share_ptrs[17] = (u32)tm.exit;
    tm_rt_share_ptrs[18] = (u32)tm.leg;
    tm_rt_share_ptrs[19] = (u32)tm.exit_t;
    tm_rt_share_ptrs[20] = (u32)&tm.steps;
    tm_rt_share_ptrs[21] = (u32)&tm.q_elims;
    tm_rt_share_ptrs[22] = (u32)&tm.q_elim_mask;
    tm_rt_share_ptrs[23] = (u32)&tm.q_next_legal;
    tm_rt_share_ptrs[24] = (u32)&tm.q_legal_seen;
    tm_rt_share_ptrs[25] = (u32)&tm.q_picks;
    tm_rt_share_ptrs[26] = (u32)&tm.q_takeovers;
    tm_rt_share_ptrs[27] = (u32)&tm.q_player_slot;
    tm_rt_share_ptrs[28] = (u32)&tm.q_player_acts;
    tm_rt_share_ptrs[29] = (u32)&tm.q_player_steps;
    tm_rt_share_ptrs[30] = (u32)&sv_sole;
    tm_rt_share_ptrs[31] = (u32)&sv_result;
    tm_rt_share_ptrs[32] = (u32)&dbg_rt_calls;
    tm_rt_share_ptrs[33] = (u32)&dbg_tl_calls;
    tm_rt_share_ptrs[34] = (u32)&dbg_tl_dropped;
    tm_rt_share_ptrs[35] = (u32)&tm.q_qa;
    tm_rt_share_ptrs[36] = (u32)&tm_pending_n;
    tm_rt_share_ptrs[37] = (u32)&tm_pending_elim;
    tm_rt_share_ptrs[38] = (u32)&teams_trace;
    tm_rt_share_ptrs[39] = (u32)&qa_sv_p1;
    tm_rt_share_ptrs[40] = (u32)&qa_tag_reach;
    tm_rt_share_ptrs[41] = (u32)&qa_apron;
    tm_rt_share_ptrs[42] = (u32)&dbg_taunt_kept;
    tm_rt_share_ptrs[43] = (u32)&dbg_taunt_dropped;
    tm_rt_share_ptrs[44] = (u32)&qa_sv_taunt_stock;
    tm_rt_share_ptrs[45] = (u32)tm_rt_scratch;
    tm_rt_share_ptrs[46] = (u32)&sv_size;
    tm_rt_share_ptrs[47] = (u32)&sv_pick;
    tm_rt_share_ptrs[48] = (u32)&sv_pick_b;
    tm_rt_share_ptrs[49] = (u32)&sv_armed;
    tm_rt_share_ptrs[50] = (u32)&sv_rules_word;
    tm_rt_share_ptrs[51] = (u32)&sv_rules_set;
    tm_rt_share_ptrs[52] = (u32)&dbg_sv_rules;
    tm_rt_share_ptrs[53] = (u32)&dbg_sv_rules_qa;
    tm_rt_share_ptrs[54] = (u32)&dbg_sv_boxes;
    tm_rt_share_ptrs[55] = (u32)&dbg_sv_panel_calls;
    tm_rt_share_ptrs[56] = (u32)&dbg_sv_panel_last;
    tm_rt_share_ptrs[57] = (u32)sv_box_frame;
    tm_rt_share_ptrs[58] = (u32)sv_box_photo;
    tm_rt_share_ptrs[59] = (u32)sv_box_mark;
    tm_rt_share_ptrs[60] = (u32)sv_box_idle;
    tm_rt_share_ptrs[61] = 0u;   // (arcade_draw_lumberjacks is native in native_logic_rumble.cpp)
    tm_rt_share_ptrs[62] = (u32)&dbg_pm_calls;
    plat_tm_rt_share((u32)tm_rt_share_ptrs);
}
void teams_rt_share(void) { tm_rt_ensure_shared(); }
int teams_arm(int n, int elim, const u16* ids, const u8* looks) { tm_rt_ensure_shared(); return plat_tm_arm(n, elim, ids, looks); }
void teams_disarm(void) { tm_rt_ensure_shared(); plat_tm_disarm(); }
void survivor_arm(int on) { tm_rt_ensure_shared(); plat_tm_sv_arm(on); }
void survivor_menu_set(int size, int pick) { tm_rt_ensure_shared(); plat_tm_sv_menu_set(size, pick); }
int survivor_armed(void) { tm_rt_ensure_shared(); return plat_tm_sv_armed(); }
int survivor_size(void) { tm_rt_ensure_shared(); return plat_tm_sv_size(); }
int survivor_select_picks(void) { tm_rt_ensure_shared(); return plat_tm_sv_select_picks(); }
void survivor_select_step(int on_select, s32 scr) { tm_rt_ensure_shared(); plat_tm_sv_select_step(on_select, scr); }
void survivor_rules_load_pre(s32 e, u32 dst) { tm_rt_ensure_shared(); plat_tm_sv_rules_load_pre(e, dst); }
void survivor_rules_load_post(void) { tm_rt_ensure_shared(); plat_tm_sv_rules_load_post(); }
void survivor_rules_apply_pre(s32 apply) { tm_rt_ensure_shared(); plat_tm_sv_rules_apply_pre(apply); }
void survivor_rules_apply_post(void) { tm_rt_ensure_shared(); plat_tm_sv_rules_apply_post(); }
void survivor_finalize_pre(void) { tm_rt_ensure_shared(); plat_tm_sv_finalize_pre(); }
void survivor_finalize_post(void) { tm_rt_ensure_shared(); plat_tm_sv_finalize_post(); }
int teams_on_records(void) { tm_rt_ensure_shared(); return plat_tm_on_records(); }
int teams_armed(void) { tm_rt_ensure_shared(); return plat_tm_armed(); }
int teams_live(void) { tm_rt_ensure_shared(); return plat_tm_live(); }
int teams_elim_live(void) { tm_rt_ensure_shared(); return plat_tm_elim_live(); }
int teams_qa_on(void) { tm_rt_ensure_shared(); return plat_tm_qa_on(); }
void sv_panel_args(u32 area) { tm_rt_ensure_shared(); plat_tm_sv_panel_args(area); }
void teams_qa_more(u32 q) { tm_rt_ensure_shared(); plat_tm_qa_more(q); }
void teams_zone_reset(void) { tm_rt_ensure_shared(); plat_tm_zone_reset(); }
void teams_setup(int slots) { tm_rt_ensure_shared(); plat_tm_setup(slots); }
void teams_area_change(void) { tm_rt_ensure_shared(); plat_tm_area_change(); }
int teams_co_call(void) { tm_rt_ensure_shared(); return plat_tm_co_call(); }
int teams_on_elim(s32 slot) { tm_rt_ensure_shared(); return plat_tm_on_elim(slot); }
void teams_cpu(s32 s) { tm_rt_ensure_shared(); plat_tm_cpu(s); }
void teams_cpu_pre(s32 s) { tm_rt_ensure_shared(); plat_tm_cpu_pre(s); }
void teams_step(void) { tm_rt_ensure_shared(); plat_tm_step(); }
void teams_after(void) { tm_rt_ensure_shared(); plat_tm_after(); }
int teams_hud(void) { tm_rt_ensure_shared(); return plat_tm_hud(); }
void teams_qa(u32 q) { tm_rt_ensure_shared(); plat_tm_qa(q); }
void teams_qa_pad(u32 pad) { tm_rt_ensure_shared(); plat_tm_qa_pad(pad); }
void teams_dodge(s32 s, int from_hook) { tm_rt_ensure_shared(); plat_tm_dodge(s, from_hook); }
void teams_dodge_watch(s32 s) { tm_rt_ensure_shared(); plat_tm_dodge_watch(s); }
void apron_audit_cpu(s32 s) { tm_rt_ensure_shared(); plat_tm_aa_cpu(s); }
void apron_audit_step(void) { tm_rt_ensure_shared(); plat_tm_aa_step(); }
void apron_audit_qa(u32 q) { tm_rt_ensure_shared(); plat_tm_aa_qa(q); }
void apron_audit_pad(u32 pad, int q) { tm_rt_ensure_shared(); plat_tm_aa_pad(pad, q); }
void teams_taunt_note(s32 s) { tm_rt_ensure_shared(); plat_tm_taunt_note(s); }
void teams_taunt_measure(void) { tm_rt_ensure_shared(); plat_tm_taunt_measure(); }
#else
void teams_setup(int slots) {
    teams_share_once();
    zone_team(0);
    tm.live = 0;
    plat_teams_elim_mask(0);
    int n = tm_pending_n;
    tm_pending_n = 0;
    u32 mf = RD32(NM_MATCH_FLAGS);
    if (n < 2) return;
    if (!(mf & 0x2000u) || (RD32(T_RULES) & 0x40u)) {            // (the game's tag match, one legal man a side: else nothing)
        removal_s("teams: not a tag match with tags (flags "); removal_num((s32)mf); removal_s(") -- left as it is"); removal_say();
        return;
    }
    for (int s = 0; s < NM_SLOTS_CAP; s++) { tm.team[s] = 0xFF; tm.state[s] = MS_LEGAL; tm.since[s] = 0; tm.exit[s] = 0; tm.leg[s] = 0; tm.exit_t[s] = 0; }
    tm.per_side = n; tm.elim = tm_pending_elim; tm.slots = slots; tm.winner = 0; tm.over = 0; tm.steps = 0;
    tm.q_tags[0] = tm.q_tags[1] = 0; tm.q_elims = tm.q_legal_seen = tm.q_elim_mask = tm.q_apron = tm.q_pins_stopped = 0;
    tm.q_left_ring = tm.q_gone = tm.q_next_legal = tm.q_stray = tm.q_picks = tm.q_tagged_in = tm.q_ring_max = tm.q_waiting_in = tm.q_errors = tm.q_targets_fixed = tm.q_pairs_kept = tm.q_stuck = tm.q_countouts = tm.q_walked = tm.q_takeovers = tm.q_player_acts = tm.q_player_steps = 0;
    tm.q_player_slot = 0xFF; tm.q_player_team = 0xFF; tm.q_player_first = 0xFF; tm.last_out = -1;
    for (int s = 0; s < NM_SLOTS_CAP; s++) { tm.st_last[s] = -1; tm.st_steps[s] = 0; tm.floor_t[s] = 0; }
    tm.q_co_shown = tm.q_co_floor_min = tm.q_floor_max = tm.q_floor_steps = 0;
    tm.left[0] = tm.left[1] = 0; tm.legal[0] = tm.legal[1] = -1;
    int k[2] = { 0, 0 };
    home_reset();
    for (int s = 0; s < slots; s++) {
        if (!present(s)) continue;
        int t = (s >> 1) & 1;
        tm.team[s] = (u8)t; tm.left[t]++;
        u32 r = rec(s);
        if (s == t * 2) { tm.state[s] = MS_LEGAL; tm.legal[t] = s; continue; }   // (slot 0 / 2: the game's legal men)
        tm.state[s] = MS_WAITING; tm.since[s] = (u32)k[t];
        int kk = k[t]++;
        home_set(s, kk);                                         // (his place in the line: more than three a side, home_cpu)
        if (s >= 4) {                                            // (slots 1 / 3 are the game's own: as it set them)
            u8 role = RD8(r + T_ROLE) & (u8)~0x37u;              // (no legal, corner, waiting-outside, held-back, valet bits)
            role |= RD8(rec(t * 2) + T_ROLE) & 0x20u;            // (his team's corner bit, as the game gave its first man: b1's
                                                                 //  log -- team B, slots 2 / 3, carry it; their corner is + +)
            RD8(r + T_ROLE) = role;
            float x, z; apron_spot(t, kk, &x, &z); put_on_apron(s, x, z);
        }
        if (on_apron(s)) tm.q_apron++;
    }
    if (tm.legal[0] < 0 || tm.legal[1] < 0) { tm.q_errors++; removal_s("teams: a side has no man in its first slot -- left as it is"); removal_say(); return; }
    for (int s = 0; s < slots; s++) if (tm.team[s] != 0xFF && s != tm.legal[tm.team[s]]) RD8(rec(s) + T_ROLE) &= (u8)~0x10u;
    // a player's team: every man of it on his controller (the computer's bit on all but the legal man, as the game gives the
    // partner of a one-player tag team), so the tag and the take-over pass the player from man to man
    for (int tt = 0; tt < 2; tt++) {
        int lead = tt * 2;
        if (cpu(lead)) continue;
        tm.q_player_slot = (u8)lead; tm.q_player_team = (u8)tt; tm.q_player_first = (u32)lead;
        for (int s = 0; s < slots; s++) {
            if (tm.team[s] != tt || s == lead) continue;
            RDS32(T_SLOT_CTRL + 4u * (u32)s) = RDS32(T_SLOT_CTRL + 4u * (u32)lead);
            RDS32(NM_SLOT_PAD + 4u * (u32)s) = RDS32(NM_SLOT_PAD + 4u * (u32)lead);
            RD8(rec(s) + T_ROLE) |= 8u;
        }
        removal_s("teams: team "); removal_num(tt); removal_s(" is a player's (slot "); removal_num(lead); removal_s(", controller ");
        removal_num(RDS32(T_SLOT_CTRL + 4u * (u32)lead)); removal_s(")"); removal_say();
    }
    relink(0); relink(1);
    for (int s = 0; s < slots; s++) if (tm.team[s] != 0xFF && s >= 4) RDS32(rec(s) + T_TARGET) = tm.legal[other(tm.team[s])];
    tm.q_legal_seen = (1u << tm.legal[0]) | (1u << tm.legal[1]);
    for (int s = 0; s < NM_SLOTS_CAP; s++) tm.prev_tgt[s] = s < slots ? RDS32(rec(s) + T_TARGET) : -1;
    for (int s = 0; s < NM_SLOTS_CAP; s++) { hud_corner[s] = -1; hud_pic[s] = -1; }   // (every panel placed by teams_hud at its first call: rc1 showed UNDERTAKER at 0:05 in team A's lower corner -- the game's own corners are not slot k at k)
    tm.live = 1; tm.armed = 1; tm.q_qa = 1; sv_sole = 0; tm.co_final = -1;
    plat_teams_elim_mask(0);
    removal_s("teams: set up "); removal_num(n); removal_s(" a side, slots "); removal_num(slots); removal_s(", elimination "); removal_num(tm.elim);
    removal_s(", tag spots "); for (int i = 0; i < 4; i++) { removal_num(RDS16(T_TAG_SPOTS + 4u * (u32)i)); removal_s(","); removal_num(RDS16(T_TAG_SPOTS + 4u * (u32)i + 2u)); removal_s(" "); }
    removal_say();
    for (int s = 0; s < slots; s++) {
        if (tm.team[s] == 0xFF) continue;
        u32 r = rec(s);
        removal_s("teams:  slot "); removal_num(s); removal_s(" team "); removal_num(tm.team[s]); removal_s(" id "); removal_num(RDS16(r + T_ID));
        removal_s(" role "); removal_num(RD8(r + T_ROLE)); removal_s(" partner "); removal_num(RDS32(r + T_PARTNER)); removal_s(" target "); removal_num(RDS32(r + T_TARGET));
        removal_s(" area "); removal_num(RD16(r + T_AREA)); removal_s(" at "); removal_num((s32)wx(s)); removal_s(","); removal_num((s32)wz(s)); removal_s(" facing "); removal_num(RDS32(r + T_FACING));
        removal_say();
    }
}
// an area change (the men taken to another area and set up there again by the game): the team stays as it is
static void put_away(int s);
void teams_area_change(void) {
    if (!tm.live) return;
    // (the game's area change takes every man to the new area's arrival places, the eliminated ones put away too -- b6: two
    //  eliminated men back among the others backstage): out of sight again
    int n = 0;
    for (int s = 0; s < tm.slots; s++) if (tm.team[s] != 0xFF && tm.state[s] == MS_ELIMINATED && tm.exit[s] == T_EXIT_GONE) { put_away(s); n++; }
    removal_s("teams: the area changed -- the teams kept, eliminated men put away again: "); removal_num(n); removal_say();
}

// ---- the elimination ---------------------------------------------------------------------------------------------------
static void begin_waiting(int s) { tm.state[s] = MS_WAITING; tm.since[s] = 1000u + tm.steps; }
#ifdef ARCADE_TEST
static void make_legal(int t, int s) {
    u32 r = rec(s);
    tm.legal[t] = s; tm.state[s] = MS_LEGAL;
    RD8(r + T_ROLE) |= 0x10u;                                     // (the legal man, as the hand-over makes him)
    RDS16(r + T_LEGAL_TIME) = 0; RDS16(r + T_TAG_STAMINA) = RDS16(r + T_STAMINA);
    tm.q_legal_seen |= 1u << s;
}
// THE TAKE-OVER (2026-11-26: when a human's man is eliminated, the human takes over his team's next man still in
// and plays on until his whole team is out). The game's own way, as its tag hand-over passes a player from one man to the
// other (hand_over_legal_man): the computer bit +0xE9 8 moves -- the eliminated man becomes the computer's (his walk out is
// its), the man taking over loses it, and the game reads the player's controller for him from then on (read_slot_controls:
// a man without the computer bit gets his controller's buttons; his controller is the team's, set at the start as the game
// gives a one-player tag team -- set_up_wrestlers' partners share one controller). Nothing of his is written: state, target,
// buttons and plans stay the game's and the player's. The man taking over: the legal man now, else the first still in.
static void note_sole_survivor(void);
static void aim(int s);
static void take_over(int t, int s) {
    int n = tm.legal[t];
    if (n < 0 || n == s) for (int k = 0; k < tm.slots; k++) if (tm.team[k] == t && tm.state[k] != MS_ELIMINATED && present(k)) { n = k; break; }
    if (n < 0 || !cpu(n)) return;
    // (round 6, b26: the man taken over kept the target his computer player had -- a waiting man's is his legal partner, the
    //  tag's -- so the player started on a teammate. While he is still the computer's: aimed as every computer man is, at the
    //  other side's legal man (aim); from then on his target is the player's, C-right)
    aim(n);
    RDS32(T_SLOT_CTRL + 4u * (u32)n) = RDS32(T_SLOT_CTRL + 4u * (u32)s);
    RDS32(NM_SLOT_PAD + 4u * (u32)n) = RDS32(NM_SLOT_PAD + 4u * (u32)s);
    RD8(rec(n) + T_ROLE) &= (u8)~8u;
    RD8(rec(s) + T_ROLE) |= 8u;
    tm.q_takeovers++; tm.q_player_slot = (u8)n; tm.q_player_acts = 0; tm.q_player_steps = 0;
    removal_s("teams: TAKE-OVER: the player's slot "); removal_num(s); removal_s(" out -> he plays slot "); removal_num(n);
    removal_s(" (controller "); removal_num(RDS32(T_SLOT_CTRL + 4u * (u32)n)); removal_s(")"); removal_say();
}
static void eliminate(int s, const char* how) {
    int t = tm.team[s];
    if (t == 0xFF || tm.state[s] == MS_ELIMINATED) return;
    int was_legal = tm.state[s] == MS_LEGAL, was_player = !cpu(s);
    tm.state[s] = MS_ELIMINATED; tm.exit[s] = T_EXIT_RING; tm.exit_t[s] = 0; tm.leg[s] = 0;
    tm.left[t]--; tm.q_elims++; tm.q_elim_mask |= 1u << s; tm.last_out = s;
    plat_teams_elim_mask(tm.q_elim_mask);
    RD8(rec(s) + T_ROLE) &= (u8)~0x10u;
    removal_s("teams: ELIMINATED slot "); removal_num(s); removal_s(" (team "); removal_num(t); removal_s(", "); removal_s(how);
    removal_s(") at "); removal_num((s32)(tm.steps / T_SECOND)); removal_s(" s; left "); removal_num(tm.left[0]); removal_s(" - "); removal_num(tm.left[1]);
    removal_say();
    if (tm.left[t] <= 0) { tm.over = 1; tm.winner = other(t) + 1; tm.legal[t] = -1; removal_s("teams: the match is over: team "); removal_num(other(t)); removal_s(" wins"); removal_say(); note_sole_survivor(); return; }
    if (was_legal || tm.legal[t] == s) {
        tm.legal[t] = -1;
        int n = pick_next(t);
        if (n >= 0) { make_legal(t, n); tm.q_next_legal++; removal_s("teams: next legal man: slot "); removal_num(n); removal_say(); }
    }
    if (was_player) take_over(t, s);
    relink(t); relink(other(t));
    aim_all();
}
#else
static void eliminate(int s, const char* how) {
    teams_share_once();
    u32 kind = (how && how[0] == 'c') ? 1u : (how && how[0] == 'o') ? 2u : 0u;
    plat_teams_eliminate((s32)s, kind);
}
#endif
// The match over by our own count (the count-out above): the game's end -- end_match_with_result with the winners (the side
// left, its legal man first, three at most: the game's lists) and the last man out, the count-out and the match's end -- and
// the bell, as a story's scripted count-out ends it (story.c story_co_call).
static void end_by_sides(int tally) {
    int wt = tm.winner - 1;
    if (wt < 0) return;
    s32 w[4] = { -1, -1, -1, -1 }, l[4] = { tm.last_out, -1, -1, -1 };
    int k = 0;
    if (tm.legal[wt] >= 0) w[k++] = tm.legal[wt];
    for (int s = 0; s < tm.slots && k < 3; s++) if (tm.team[s] == wt && tm.state[s] != MS_ELIMINATED && s != tm.legal[wt] && present(s)) w[k++] = s;
    func_80118A20(w, l, 0x80400u, tally);
    removal_s("teams: the match ended by the count-out: team "); removal_num(wt); removal_s(" wins"); removal_say();
}
// story.c story_co_call, the game's end check's count-out decision (match_end_check, a man's lost bit 0x10): 1 -- a Survivor
// Series' last man counted out (tm.co_final): the match's end with the side left as the winners (the game's check plays the
// bell and answers 1); 0 not ours
int teams_co_call(void) {
    if (!tm.live || !tm.elim || tm.co_final < 0) return 0;
    int L = tm.co_final;
    tm.co_final = -1;
    if (tm.state[L] != MS_ELIMINATED) eliminate(L, "count-out");
    if (!tm.over) return 0;
    end_by_sides(0);                                             // (the end check has tallied the count-out already)
    return 1;
}
// func_8011723C (logic.c arcade_elim_check): slot is out (a fall on him) -> 1 the match is over, 0 it goes on; -1 not ours
#ifdef ARCADE_TEST
int teams_on_elim(s32 slot) {
    if (!tm.live || !tm.elim) return -1;
    if (slot < 0 || slot >= tm.slots || tm.team[slot] == 0xFF) return -1;
    if (tm.over) return 1;
    eliminate(slot, slot == tm.co_final ? "count-out" : "a fall");
    return tm.over ? 1 : 0;
}
#endif

// ---- the eliminated man's walk out -------------------------------------------------------------------------------------
static u16 dpad_to(float dx, float dz) {                         // (the eight ways: up +z, right +x -- gameplay.c)
    float ax = fabs_f(dx), az = fabs_f(dz);
    u16 b = 0;
    if (az > ax * 0.414f) b |= dz > 0.0f ? 0x0800 : 0x0400;
    if (ax > az * 0.414f) b |= dx > 0.0f ? 0x0100 : 0x0200;
    return b;
}
static void give_plan(int s, u32 ai, s32 plan) {
    RDS32(ai + AI_PLAN) = plan; RDS32(ai + AI_STEP) = 0; RDS32(ai + AI_SUB) = 0;
    RDS16(ai + AI_TSTATE) = 0;
    RD8(ai + AI_FLAGS) = (u8)((RD8(ai + AI_FLAGS) & 0xFC) | 1);
    RD16(T_PLAN_SAME + 2u * (u32)s) = 0;
}
static void give_leg(int s, u32 ai, float tx, float tz) {        // (plan 60 at its walking step: the D-pad held for a leg)
    float dx = tx - wx(s), dz = tz - wz(s);
    u16 dp = dpad_to(dx, dz);
    if (!dp) { give_plan(s, ai, P_WAIT); return; }
    int steps = (int)(sqrt_f(dx * dx + dz * dz) / 3.5f);
    if (steps < 12) steps = 12; else if (steps > 40) steps = 40;
    give_plan(s, ai, P_WALK);
    RDS32(ai + AI_STEP) = 1; RD16(ai + AI_BUILT) = dp; RDS32(ai + AI_COUNT) = steps;
}
// the next point of his walk to the back: round the ring by its corner on the aisle's side, then up the aisle
static void exit_waypoint(int s, float* tx, float* tz) {
    float x = wx(s), z = wz(s), sx = x < 0 ? -1.0f : 1.0f;
    if (z > T_AISLE_Z - 60.0f) { *tx = 0.0f; *tz = T_BACK_Z + 100.0f; return; }   // (in the aisle: up it)
    if (z > 380.0f) { *tx = 0.0f; *tz = T_AISLE_Z; return; }                     // (by the aisle's side of the ring)
    if (fabs_f(x) > 380.0f) { *tx = sx * 470.0f; *tz = 470.0f; return; }         // (along his side to the corner)
    *tx = sx * 470.0f; *tz = z;                                                  // (behind the far side: out to its corner first)
}
static void put_away(int s) {
    u32 r = rec(s);
    int back = wz(s) > T_BACK_Z;                                 // (walked there himself)
    float x = -1500.0f + 100.0f * (float)s, z = T_PARK_Z;
    *(volatile float*)(r + T_X) = x; *(volatile float*)(r + T_Y) = 0.0f; *(volatile float*)(r + T_Z) = z;
    for (u32 a = T_LAST_X; a + 8u <= T_LAST_END; a += 12u) { *(volatile float*)(r + a) = x; *(volatile float*)(r + a + 4u) = 0.0f; *(volatile float*)(r + a + 8u) = z; }
    RD16(r + T_AREA) = (u16)((RD16(r + T_AREA) & ~7u) | 4u);
    plat_game_call(GF_PLAYER_SHOW, (u32)s, 0, 0);
    if (tm.exit[s] == T_EXIT_GONE) return;                       // (again, after an area change)
    tm.exit[s] = T_EXIT_GONE; tm.q_gone++;
    removal_s("teams: slot "); removal_num(s); removal_s(back ? " walked to the back after " : " put away (not back by himself) after "); removal_num(tm.exit_t[s] / T_SECOND); removal_s(" s"); removal_say();
}

// ---- more than three a side (apronaudit fixes, approved 2026-11-28) ---------------------------------------
// The apron line of a team of four or more covers most of each rope side; the audit (STATE_apronaudit.md) measured what
// the stock rules do to it: a rebound knocks off every man on the apron within 66 whatever his team (knock_men_off_apron,
// 0x801211F8), a man knocked off climbs back at his team's corner (state 146's fixed points), and a player's legal man's
// tag partner moved to the nearest waiting man every second. Here, only above three a side:
//   1. a man's rope rebound (state 4) and his dives over the ropes (113, 114) never knock his own waiting teammates off
//      the apron: for the step the game's own skip (+0x80 bit 0, "busy", which knock_men_off_apron passes over) is set on
//      his teammates on the apron and put back after (teams_rebound_pre / _post, hooks_recomp.c on the three state steps,
//      reached through the state table 0x80144CF0). An opponent's rebound knocks them off as ever;
//   2. a player's legal man keeps his tag partner until a tag or an elimination (teams_steady_partner, teams_step);
//   3. a waiting man back on the apron after he was off it walks along the apron to his own place in the line
//      (apron_spot, his home_k; teams_home_target: the nearest the game's apron walk reaches): the game's plan 60 legs (the
//      D-pad along the side he is on; a place on the team's other side is swapped for its mirror on his), a computer man's
//      only, standing only, given when a leg is over (home_cpu, teams_cpu). His place passes at a tag from the man tagged in
//      to the man tagged out.
#define T_BUSY          0x80u    // u16: bit 0 -- a state step / state change under way (knock_men_off_apron leaves such a man be)
static int big_teams(void) { return tm.live && tm.per_side > 3; }
// (1) the rebound's own team spared: runs natively in exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp
//     (func_8010F624, func_8013BB78, func_8013B0B4). Kept under ARCADE_TEST for headless N64 tests only.
#ifdef ARCADE_TEST
static u16 rb_marked;
void teams_rebound_pre(u32 step) {
    dbg_rb_calls++;
    if (rb_marked) { for (int o = 0; o < NM_SLOTS_CAP; o++) if (rb_marked & (1u << o)) RD16(rec(o) + T_BUSY) &= (u16)~1u; rb_marked = 0; }
    if (!big_teams()) return;
    u32 me = RD32(step + 0x2Cu);                                  // (the step context's +0x2C: his record)
    if (me < 0x80000000u || me >= 0x80800000u) return;
    int s = RDS16(me + 0x9Eu);
    if (s < 0 || s >= tm.slots || tm.team[s] == 0xFF) return;
    for (int o = 0; o < tm.slots; o++) {
        if (o == s || tm.team[o] != tm.team[s] || !present(o)) continue;
        u32 r = rec(o);
        if ((RD16(r + T_AREA) & 3u) != 2u || (RD16(r + T_BUSY) & 1u)) continue;   // (on the apron, not busy already)
        RD16(r + T_BUSY) |= 1u; rb_marked |= (u16)(1u << o);
        if (RDS32(me + T_STATE) == 4 && dist2(s, o) <= 66.0f) dbg_rb_spared++;
    }
}
void teams_rebound_post(void) {
    for (int o = 0; o < NM_SLOTS_CAP; o++) if (rb_marked & (1u << o)) RD16(rec(o) + T_BUSY) &= (u16)~1u;
    rb_marked = 0;
}
#endif
// (2) a player's legal man keeps his partner (stock relinks only when the partner is no longer waiting)
static int teams_steady_partner(void) { return big_teams(); }
// (3) back to his own place on the apron
static s8 home_k[NM_SLOTS_CAP];           // his place in the line (apron_spot's k), -1 none (the legal men)
static u8 home_off[NM_SLOTS_CAP], home_go[NM_SLOTS_CAP];
static u16 home_t[NM_SLOTS_CAP];
u32 dbg_home_legs, dbg_home_done, dbg_home_gaveup, dbg_home_swaps;
static void home_set(int s, int kk) { if (s >= 0 && s < NM_SLOTS_CAP) home_k[s] = (s8)kk; }
static void home_reset(void) { for (int s = 0; s < NM_SLOTS_CAP; s++) { home_k[s] = -1; home_off[s] = 0; home_go[s] = 0; home_t[s] = 0; } }
// where his walk ends: his place in the line (apron_spot puts every place but the corner's inside the game's apron walk)
void teams_home_target(int t, int k, float* x, float* z) { apron_spot(t, k, x, z); }
static void home_tag(int out, int in) {   // (the man tagged out takes the place the man tagged in leaves)
    if (out < 0 || in < 0 || out >= NM_SLOTS_CAP || in >= NM_SLOTS_CAP) return;
    home_k[out] = home_k[in]; home_k[in] = -1; home_go[out] = 0; home_off[out] = 1;   // (he walks back off the ring: home then)
}
static void home_cpu(int s) {
    if (!big_teams() || s < 0 || s >= tm.slots || tm.team[s] == 0xFF || tm.state[s] != MS_WAITING) return;
    if (!present(s) || !cpu(s) || home_k[s] < 0) return;
    u32 r = rec(s);
    if ((RD16(r + T_AREA) & 7u) != 2u) { home_off[s] = 1; home_go[s] = 0; return; }   // (off the apron: when he is back)
    if (home_off[s]) { home_off[s] = 0; home_go[s] = 1; home_t[s] = 0; }
    if (!home_go[s]) return;
    if (++home_t[s] > 25 * T_SECOND) { home_go[s] = 0; dbg_home_gaveup++; return; }   // (not there in 25 s: the game's as he is)
    u32 ai = RD32(T_AI_CURRENT);
    if (ai < 0x80000000u || ai >= 0x80800000u) return;
    if (RDS32(r + T_STATE) != 1) return;                                              // (standing: walking by the D-pad)
    if (RDS32(ai + AI_PLAN) == P_WALK && RDS32(ai + AI_COUNT) > 0) return;             // (on a leg)
    float hx, hz; teams_home_target(tm.team[s], home_k[s], &hx, &hz);
    float x = wx(s), z = wz(s);
    int on_z = fabs_f(z) >= fabs_f(x), home_z = fabs_f(hz) >= fabs_f(hx);            // (the side: the line z = +-265, walked along x)
    if (on_z != home_z) {
        // (his place is on the team's other side: a tag man does not walk round his own corner (apron_walk_not_blocked keeps
        //  the stick that would carry him off his side), so he takes a place on the side he is on whose man is not standing
        //  on it -- its mirror across the corner (k ^ 1) first -- and that man takes his. None such: he stays where he is)
        int want = -1, owner = -1;
        for (int pass = 0; pass < 2 && want < 0; pass++)
            for (int k = 0; k < tm.per_side && want < 0; k++) {                       // (the line's places, 0 .. per_side - 2, and the last one's mirror)
                if (pass == 0 && k != (home_k[s] ^ 1)) continue;
                float kx, kz; apron_spot(tm.team[s], k, &kx, &kz);
                if ((fabs_f(kz) >= fabs_f(kx)) != on_z) continue;                       // (a place on his side)
                int o = -1;
                for (int q = 0; q < tm.slots; q++) if (q != s && tm.team[q] == tm.team[s] && home_k[q] == k) { o = q; break; }
                if (o >= 0 && tm.state[o] == MS_WAITING && (RD16(rec(o) + T_AREA) & 7u) == 2u &&
                    (fabs_f(wz(o)) >= fabs_f(wx(o))) == on_z) continue;                    // (its man stands on this side: his)
                want = k; owner = o;
            }
        if (want < 0) { home_go[s] = 0; dbg_home_gaveup++; return; }
        if (owner >= 0) home_k[owner] = home_k[s];
        home_k[s] = (s8)want;
        teams_home_target(tm.team[s], home_k[s], &hx, &hz);
        dbg_home_swaps++;
    }
    float d = on_z ? hx - x : hz - z;
    if ((home_k[s] >> 1) == 0 && fabs_f(on_z ? x : z) >= 110.0f && d * (on_z ? x : z) >= 0.0f) d = 0.0f;   // (the corner's place: past the walk's reach -- at its end is there)
    if (fabs_f(d) < 12.0f) { home_go[s] = 0; dbg_home_done++; give_plan(s, ai, 0); return; }   // (there: the game's choice again)
    u16 dp = on_z ? (d > 0.0f ? BTN_DR : BTN_DL) : (d > 0.0f ? BTN_DU : BTN_DD);
    int steps = (int)(fabs_f(d) / 3.5f);                                             // (legs of 8 steps at most: held 9 at a side's end the
    if (steps > 8) steps = 8; else if (steps < 2) steps = 2;                         //  game would try its corner turn)
    give_plan(s, ai, P_WALK);
    RDS32(ai + AI_STEP) = 1; RD16(ai + AI_BUILT) = dp; RDS32(ai + AI_COUNT) = steps;
    dbg_home_legs++;
}

// ---- the tag's hand-over keeps the game's pairs (2026-11-28, launch: the stuck hold) -----------------------------------
// The man tagged in (state 147, wrestler_state_147_tagged_in_at_corner) runs hand_over_legal_man (0x80138994), which aims
// him at slot ^ 2 (or ^ 3) and that man and his slot ^ 1 at him -- whatever they are doing. With more than two a side
// those are any men (fx2's run: a waiting man held the player's legal man across the ropes, 81 / 82, as the other team
// tagged; the hand-over aimed the held man at the man tagged in and he stayed in 82 for good, his hold's pair gone). The
// game's pairing is the two men's +0x08 each naming the other (put_pair_in_states_linked), both in a move or hold (not
// standing, walking or running). Around the 147 step (hooks_recomp.c: the state table reaches the hooked copy) every man
// of the match whose target the step changed is given his pair's man back when the two were such a pair as the step
// began -- human or computer alike: the game's own pairing kept, not a choice of target -- except the tag's own two men
// (the man tagged in and his +0x0C, the man tagged out), whom the hand-over aims as it means to.
// On PC, func_8013874C (tag handover pair guard) runs natively in exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp.
#ifdef ARCADE_TEST
static s32 ho_tg[NM_SLOTS_CAP], ho_st[NM_SLOTS_CAP]; static s32 ho_in = -1, ho_out = -1;
void teams_handover_pre(u32 step) {
    ho_in = -1;
    if (!tm.live) return;
    u32 me = RD32(step + 0x2Cu);
    if (me < 0x80000000u || me >= 0x80800000u) return;
    ho_in = RDS16(me + 0x9Eu); ho_out = RDS32(me + T_PARTNER);
    for (int s = 0; s < tm.slots; s++) { ho_tg[s] = present(s) ? RDS32(rec(s) + T_TARGET) : -1; ho_st[s] = present(s) ? RDS32(rec(s) + T_STATE) : -1; }
    dbg_ho_steps++;
}
void teams_handover_post(void) {
    if (ho_in < 0 || !tm.live) return;
    for (int s = 0; s < tm.slots; s++) {
        if (!present(s) || s == ho_in || s == ho_out) continue;
        s32 p = ho_tg[s];
        if (RDS32(rec(s) + T_TARGET) == p) continue;                                   // (not changed)
        if (p < 0 || p >= tm.slots || p == s || p == ho_in || p == ho_out || !present(p)) continue;
        if (ho_tg[p] != s || ho_st[s] <= 3 || ho_st[p] <= 3) continue;                  // (no pair as the step began)
        s32 now = RDS32(rec(s) + T_TARGET);
        RDS32(rec(s) + T_TARGET) = p; dbg_ho_kept++;
        removal_s("teams: the hand-over (slot "); removal_num(ho_in); removal_s(" in) aimed slot "); removal_num(s); removal_s(" at "); removal_num(now);
        removal_s(" in state "); removal_num(ho_st[s]); removal_s(": his pair's man "); removal_num(p); removal_s(" kept"); removal_say();
    }
    ho_in = -1;
}
#endif

// the computer player has decided slot s's buttons (slots.c match_slots_cpu): an eliminated man's walk out is his role
void teams_cpu(s32 s) {
    if (tm.live && s >= 0 && s < tm.slots && tm.state[s] == MS_WAITING) { home_cpu(s); return; }   // (more than three a side: back to his place)
    if (!tm.live || s < 0 || s >= tm.slots || tm.team[s] == 0xFF || tm.state[s] != MS_ELIMINATED) return;
    u32 ai = RD32(T_AI_CURRENT);
    if (ai < 0x80000000u || ai >= 0x80800000u) return;
    if (tm.exit[s] == T_EXIT_GONE) { RD16(ai + AI_HELD) = 0; RD16(ai + AI_PRESSED) = 0; return; }
    u32 r = rec(s);
    if (tm.exit[s] == T_EXIT_RING) {
        if (RD16(r + T_AREA) & 1u) return;                       // (in the ring: the game's own way out, state 150)
        if (!(RD16(r + T_AREA) & 4u)) return;                    // (on the apron: off it the game's way, as he came)
        tm.exit[s] = T_EXIT_WALK; tm.q_left_ring++;
    }
    s32 st = RDS32(r + T_STATE);
    if (st > 3) return;                                          // (down, getting up, in a move: when he is on his feet)
    // (nobody to turn to: the stage steering leaves him be. Only now, on his feet -- in a hold +0x08 is his pair's other
    //  man: b6 wrote it while the man was held (82), and the hold never ended)
    if (RDS32(r + T_TARGET) != s) RDS32(r + T_TARGET) = s;
    if (wz(s) > T_BACK_Z) { tm.q_walked++; put_away(s); RD16(ai + AI_HELD) = 0; RD16(ai + AI_PRESSED) = 0; return; }
    if (RDS32(ai + AI_PLAN) == P_WALK && RDS32(ai + AI_COUNT) > 0) return;   // (on a leg)
    float tx, tz; exit_waypoint(s, &tx, &tz);
    give_leg(s, ai, tx, tz);
}

// A target that names no man in the match: the game's own hand-over (hand_over_legal_man) aims the man tagged in at slot ^ 2,
// or ^ 1 when that one is not legal -- a four-slot rule: slot 4 tagged in got slot 7, past a 3-a-side match's seven slots,
// and his computer player read that empty record the same step (b2's crash in ai_update_estimates, a null moveset). Such a
// target is put right to the other side's legal man, as the stock four-slot hand-over means it; a man's real choice is never
// touched (any present man of the match is left as he is).
static int target_bad(int s) {
    s32 t = RDS32(rec(s) + T_TARGET);
    return t < 0 || t >= tm.slots || tm.team[t] == 0xFF || !present(t);
}
static void target_fix(int s) {
    if (tm.team[s] == 0xFF || !cpu(s) || !target_bad(s)) return;          // (a player's man: never)
    int o = tm.legal[other(tm.team[s])];
    if (o < 0) for (int k = 0; k < tm.slots; k++) if (tm.team[k] == other(tm.team[s]) && present(k)) { o = k; break; }
    if (o >= 0) { RDS32(rec(s) + T_TARGET) = o; tm.q_targets_fixed++; }
}
// the computer player is about to decide slot s (run_cpu_step's start, hooks_recomp.c arcade_on_cpu): his target a man present
#ifdef ARCADE_TEST
s32 teams_retarget(u32 self, u32 flags);
#endif
void teams_cpu_pre(s32 s) {
    if (!tm.live || s < 0 || s >= tm.slots) return;
    target_fix(s);
    // (round 6: players can't focus on their own team members, and the CPU's target choice keeps
    //  the same rule) A computer man in the ring, standing, whose target is a teammate (b25: a waiting man's target is
    //  his legal partner -- the tag's, as in a stock tag match -- and a man who came in for a save kept it and grappled him):
    //  the game's own target switch for him (func_800EC484, as C-right: the nearest man of the other side). A waiting man on
    //  the apron keeps his partner (the tag). Never a player's man.
    s32 tg = RDS32(rec(s) + T_TARGET), st = RDS32(rec(s) + T_STATE);
    if (cpu(s) && tg >= 0 && tg < tm.slots && tg != s && tm.team[tg] == tm.team[s] && tm.state[s] != MS_ELIMINATED &&
        (RD16(rec(s) + T_AREA) & 1u) && st >= 1 && st <= 3 &&
#ifdef ARCADE_TEST
        teams_retarget(rec(s), 1))
#else
        plat_game_call(GF_RETARGET, rec(s), 1, 0))
#endif
        tm.q_targets_fixed++;
}

// (svfix QA) how long each legal man has been on the floor outside the ring, and the count-outs as they come: the number the
// referee had shown (10 / 20 at the count's real end) and the man's time outside before it (an "instant" count-out: 0 s)
static void count_floor_time(void) {
    for (int s = 0; s < tm.slots && s < NM_SLOTS_CAP; s++) {
        int out = tm.team[s] != 0xFF && tm.state[s] == MS_LEGAL && present(s) && !(RD16(rec(s) + T_AREA) & 3u);
        if (!out) { tm.floor_t[s] = 0; continue; }
        if (tm.floor_t[s] < 0xFFFF) tm.floor_t[s]++;
        tm.q_floor_steps++;
        if (tm.floor_t[s] > tm.q_floor_max) tm.q_floor_max = tm.floor_t[s];
    }
}
static void note_count_out(int s) {
    u32 shown = (u32)RDS32(T_COUNT_SHOWN), t = s < NM_SLOTS_CAP ? tm.floor_t[s] : 0;
    tm.q_co_shown = shown;
    if (!tm.q_co_floor_min || t < tm.q_co_floor_min) tm.q_co_floor_min = t ? t : 1;
    removal_s("teams: COUNT-OUT slot "); removal_num(s); removal_s(" at the count's end: "); removal_num((s32)shown);
    removal_s(" counted, "); removal_num((s32)(t / T_SECOND)); removal_s(" s on the floor (count-out kind "); removal_num(RD8(0x800A9462u));
    removal_s(")"); removal_say();
}

// ---- after every step of the match (slots.c match_slots_step) --------------------------------------------------------
static void r6_measure(void);
void teams_step(void) {
    if (!tm.live) { zone_team(0); return; }
    zone_team(1);
    tm.steps++;
    r6_measure();
    // the tag: the game moved the legal bit (hand_over_legal_man) -- the team as it is now
    for (int t = 0; t < 2; t++) {
        int L = tm.legal[t], seen = -1, n = 0;
        if (L < 0) continue;
        for (int s = 0; s < tm.slots; s++)
            if (tm.team[s] == t && tm.state[s] != MS_ELIMINATED && present(s) && (RD8(rec(s) + T_ROLE) & 0x10u)) { seen = s; n++; }
        if (n == 1 && seen != L) {
            begin_waiting(L); tm.state[seen] = MS_LEGAL; tm.legal[t] = seen;
            tm.q_tags[t]++; tm.q_legal_seen |= 1u << seen; tm.q_tagged_in |= 1u << seen;
            removal_s("teams: TAG team "); removal_num(t); removal_s(": slot "); removal_num(L); removal_s(" -> slot "); removal_num(seen);
            removal_s(" at "); removal_num((s32)(tm.steps / T_SECOND)); removal_s(" s"); removal_say();
            // the game's hand-over also aims the other side's men at the man tagged in -- by slot ^ 2 / ^ 1, the four-slot
            // pairs -- whatever they are doing. With three or more a side that can be a man in a move with another (b3: an
            // apron man held slot 0 across the ropes, 19 / 20, while his partners tagged; the hand-over set slot 0's +0x08,
            // the other man of his pair, to the man tagged in, and slot 0 stayed in 20 for good -- 1300 s). A man in a move
            // or a hold whose target the hand-over changed this step gets his pair's man back.
            for (int s = 0; s < tm.slots; s++) {
                if (tm.team[s] == 0xFF || s == seen || !present(s) || !cpu(s)) continue;   // (a player's man: never)
                s32 tg = RDS32(rec(s) + T_TARGET), st = RDS32(rec(s) + T_STATE);
                s32 pm = tm.prev_tgt[s];                         // (his man as the step began, in a move with him: both
                int pair = pm >= 0 && pm < tm.slots && pm != s && present(pm) &&   //  in a move, each the other's man; a man
                           RDS32(rec(pm) + T_STATE) > 3 && RDS32(rec(pm) + T_TARGET) == s;   //  lying alone takes the new aim)
                if (tg == seen && tg != pm && st > 3 && pair) {
                    RDS32(rec(s) + T_TARGET) = tm.prev_tgt[s]; tm.q_pairs_kept++;
                    removal_s("teams: slot "); removal_num(s); removal_s(" in state "); removal_num(st); removal_s(" keeps his man "); removal_num(tm.prev_tgt[s]); removal_say();
                }
            }
            home_tag(L, seen);                                   // (the man tagged out takes the place the man tagged in left)
            relink(t); aim_all();
        } else if (n == 0 && !tm.over && !(RD16(rec(L) + T_RESULT) & 1u)) {
            RD8(rec(L) + T_ROLE) |= 0x10u;                       // (the legal bit lost outside a tag: his again)
            tm.q_errors++;
        }
    }
    // (a target the game's four-slot hand-over left on no man: put right -- target_fix)
    for (int s = 0; s < tm.slots; s++) if (tm.team[s] != 0xFF && present(s) && tm.state[s] != MS_ELIMINATED) target_fix(s);
    // THE COUNT-OUT: the referee has counted to the end (the count's numbers all shown -- the next step the game decides the
    // match by who is out, decide_match_result(0x80000), which ends a tag match). Under the elimination rule every legal man
    // on the floor is counted out -- eliminated as the game's own count-out records a man out (end_match_with_result, the
    // count-out, not the match's end) -- and the count starts again; the last man of a side out ends the match (b5's first
    // elimination run: slot 1 counted out in a brawl outside ended the whole match at 77 s).
    // (svfix, the play test of 7a574258: leaving the ring or being thrown out of it gave an instant
    //  count-out loss. The count's numbers still to come (0x8016B594) are the count's length while no count runs: update_
    //  count_out's reset (mode 1) sets them from the table 0x80146568 by the count-out kind 0x800A9462 -- { 0, 10, 20 } -- and
    //  mode 3 takes one off per number shown. With count-outs off (kind 0: the RULES page's COUNT OUT row on its last
    //  choices -- the game's own tag preset has it so) they are 0 at every step, and a legal man was "counted out" the step
    //  he reached the floor. The game itself decides by them only while its count-out runs: mode 2 reads them only with
    //  0x80162A80 bit 0, which mode 0 sets at the match's start from that kind, and only in the ring's own area (0x80159628
    //  under 10). So the same here: no count-out without the game's count -- as in the stock tag match, a man outside gets
    //  the referee's full count, and with count-outs off none at all.)
    { extern void teams_player_reach(void); teams_player_reach(); }   // (svfix: the player's tag partner by reach, below)
    count_floor_time();
    if (tm.elim && !tm.over && (RD8(T_COUNT_ON) & 1u) && RDS32(T_AREA_NOW) < 10 && RDS32(T_COUNT_LEFT) == 0) {
        int out[2] = { -1, -1 }, n = 0;
        for (int t = 0; t < 2; t++) {
            int L = tm.legal[t];
            if (L >= 0 && present(L) && !(RD16(rec(L) + T_RESULT) & 1u) && !(RD16(rec(L) + T_AREA) & 3u)) out[n++] = L;
        }
        if (n) {
            // (b15: the last man of a side counted out ended nothing -- end_match_with_result from here records the result, but
            //  the match only stops when the game's own end check answers 1 to the match step. So the last man is marked as the
            //  game's count-out marks a man out, his result's lost bit 0x10 (award_fall's way for a fall), and the game's end
            //  check finds him: eliminate_slot (teams_on_elim) and then the count-out's decision, story.c story_co_call, which
            //  asks teams_co_call for the result -- the match's end as the game makes it.)
            for (int i = 0; i < n; i++) {
                int L = out[i];
                note_count_out(L);
                if (tm.left[tm.team[L]] <= 1) { RD16(rec(L) + T_RESULT) |= 0x10u; tm.co_final = L; tm.q_countouts++; continue; }
                s32 w[4] = { tm.legal[other(tm.team[L])], -1, -1, -1 }, l[4] = { L, -1, -1, -1 };
                func_80118A20(w, l, 0x80000u, 1);
                tm.q_countouts++;
                eliminate(L, "count-out");
            }
            func_801166B8(1);
            if (tm.co_final >= 0) { removal_s("teams: the last man counted out: slot "); removal_num(tm.co_final); removal_s(" (the game's end check ends it)"); removal_say(); }
        }
    }
    // a man out of the match the elimination never saw (the count-out takes every man out at once, then asks about one)
    for (int s = 0; s < tm.slots; s++)
        if (tm.team[s] != 0xFF && tm.state[s] != MS_ELIMINATED && present(s) && (RD16(rec(s) + T_RESULT) & 1u) && tm.elim && !tm.over) {
            tm.q_stray++; eliminate(s, "out of the match");
        }
    // only the legal man may be pinned: the referee's count on a waiting or eliminated man is stopped
    s32 man = RDS32(T_PIN_MAN);
    if (man >= 0 && man < tm.slots && tm.team[man] != 0xFF && tm.state[man] != MS_LEGAL) { func_80116378(man); tm.q_pins_stopped++; }
    // the legal man's next tag: a new choice when the one chosen is no longer waiting (each second; a player's: the nearest)
    if (tm.steps % T_SECOND == 0) {
        for (int t = 0; t < 2; t++) {
            int L = tm.legal[t];
            if (L < 0) continue;
            int p = RDS32(rec(L) + T_PARTNER);
            if (p == L || p < 0 || p >= tm.slots || tm.state[p] != MS_WAITING || (!cpu(L) && !teams_steady_partner())) relink(t);   // (a save of his: still his; a player's: the nearest, but kept above three a side)
        }
        // a computer man still after a man eliminated: the other side's legal man (aim: only on his feet)
        for (int s = 0; s < tm.slots; s++) {
            if (tm.team[s] == 0xFF || !present(s) || tm.state[s] == MS_ELIMINATED) continue;
            s32 tg = RDS32(rec(s) + T_TARGET);
            if (tg >= 0 && tg < tm.slots && tm.state[tg] == MS_ELIMINATED) aim(s);
        }
    }
    // the eliminated men: the tag rule's "back to your corner" is not theirs. The game tells a man outside the legal pair who
    // is off his apron to go back (tag_man_must_return: his out-of-place count +0x54 past the option's limit sets +0xF2 bit 1,
    // and state 1 sends him to 146, the walk back to his apron) -- it never asks whether he is still in the match (a stock tag
    // match ends at its first fall). b8: every eliminated man walking out was turned round by it and walked back to his
    // corner from up the aisle, even from where he was put away. His count is kept at nothing.
    for (int s = 0; s < tm.slots; s++) {
        if (tm.team[s] == 0xFF || tm.state[s] != MS_ELIMINATED || !present(s)) continue;
        RDS32(rec(s) + T_OUT_COUNT) = 0;
        RD8(rec(s) + T_TAG_FLAGS) &= (u8)~3u;
    }
    // ... and put away at last, wherever they are
    for (int s = 0; s < tm.slots; s++) {
        if (tm.team[s] == 0xFF || tm.state[s] != MS_ELIMINATED || tm.exit[s] == T_EXIT_GONE) continue;
        if (tm.exit_t[s] < 0xFFFF) tm.exit_t[s]++;
        if (tm.exit_t[s] < T_EXIT_MAX || (RD16(rec(s) + T_AREA) & 1u)) continue;
        int held = 0;                                            // (not while another man has him in a move: his would break)
        for (int o = 0; o < tm.slots; o++) if (o != s && present(o) && RDS32(rec(o) + T_TARGET) == s && RDS32(rec(o) + T_STATE) > 3) held = 1;
        if (!held) put_away(s);
    }
    // QA: the player's man after a take-over -- his steps, and each attack he begins (a strike 34, a grab 80: his own
    // buttons, the game's moves)
    if (tm.q_takeovers && tm.q_player_slot < tm.slots && tm.state[tm.q_player_slot] != MS_ELIMINATED && !cpu(tm.q_player_slot)) {
        static s32 last_st = -1;
        s32 st = RDS32(rec(tm.q_player_slot) + T_STATE);
        tm.q_player_steps++;
        if (st != last_st && (st == 34 || st == 80)) tm.q_player_acts++;
        last_st = st;
    }
    for (int s = 0; s < tm.slots; s++) tm.prev_tgt[s] = RDS32(rec(s) + T_TARGET);
    // QA: a man held in one state (not standing, walking or waiting outside the match) 60 s on end -- stuck
    for (int s = 0; s < tm.slots; s++) {
        if (tm.team[s] == 0xFF || !present(s) || tm.state[s] == MS_ELIMINATED) continue;
        s32 st = RDS32(rec(s) + T_STATE);
        if (st != tm.st_last[s]) { tm.st_last[s] = st; tm.st_steps[s] = 0; continue; }
        if (st <= 3 || tm.st_steps[s] == 0xFFFF) continue;
        if (++tm.st_steps[s] == 60 * T_SECOND) {
            tm.q_stuck++;
            removal_s("teams: STUCK slot "); removal_num(s); removal_s(" in state "); removal_num(st); removal_s(" 60 s, target "); removal_num(RDS32(rec(s) + T_TARGET)); removal_say();
        }
    }
    // QA: men in the ring now, waiting men among them
    u32 in = 0, wait_in = 0;
    for (int s = 0; s < tm.slots; s++) {
        if (tm.team[s] == 0xFF || !present(s) || tm.state[s] == MS_ELIMINATED) continue;
        if (RD16(rec(s) + T_AREA) & 1u) { in++; if (tm.state[s] == MS_WAITING) wait_in++; }
    }
    if (in > tm.q_ring_max) tm.q_ring_max = in;
    if (wait_in) tm.q_waiting_in++;
    // QA trace (teams_trace, logic.c: a QA team match): every man every 5 s -- "teams: t <s> | slot state area role partner
    // target x z st"
    if (teams_trace && tm.steps % (5 * T_SECOND) == 0) {
        removal_s("teams: t "); removal_num((s32)(tm.steps / T_SECOND));
        for (int s = 0; s < tm.slots; s++) {
            if (tm.team[s] == 0xFF) continue;
            u32 r = rec(s);
            removal_s(" | "); removal_num(s); removal_s(" "); removal_num(tm.state[s]); removal_s(" a"); removal_num(RD16(r + T_AREA) & 0x7FF);
            removal_s(" r"); removal_num(RD8(r + T_ROLE)); removal_s(" p"); removal_num(RDS32(r + T_PARTNER)); removal_s(" t"); removal_num(RDS32(r + T_TARGET));
            removal_s(" "); removal_num((s32)wx(s)); removal_s(","); removal_num((s32)wz(s)); removal_s(" st"); removal_num(RDS32(r + T_STATE));
        }
        removal_say();
    }
}

// The match is over and its overlay gone (slots.c match_slots_after): nothing more of ours.
void teams_after(void) {
    zone_team(0);
    if (!tm.live) return;
    removal_s("teams: the match is over: tags "); removal_num((s32)tm.q_tags[0]); removal_s(" / "); removal_num((s32)tm.q_tags[1]);
    removal_s(", eliminations "); removal_num((s32)tm.q_elims); removal_s(", winner "); removal_num(tm.winner); removal_say();
    { extern u32 dbg_dodge_hook, dbg_dodge_late, dbg_dodge_runners, dbg_dodge_added, dbg_dodge_game, dbg_dodge_partner, dbg_dodge_watch;   // (svfix item 5)
      removal_s("teams: waiting men's dodges: the game's "); removal_num((s32)dbg_dodge_game); removal_s(", extra at the plan choice "); removal_num((s32)dbg_dodge_added); removal_s(", as a man ran at him "); removal_num((s32)dbg_dodge_watch);
      removal_s(" (partner "); removal_num((s32)dbg_dodge_partner); removal_s("), runners met "); removal_num((s32)dbg_dodge_runners);
      removal_s("; plan-choice hook calls "); removal_num((s32)dbg_dodge_hook); removal_s(", late path "); removal_num((s32)dbg_dodge_late); removal_say(); }
    tm.live = 0;
    plat_teams_elim_mask(0);
}

// ---- the HUD (round 3): the panels of the legal men -------------------------------------------------------------------
// The tag match's HUD has a panel a slot (panel k is slot k's: his name plate, spirit, the player's letter), each at a corner
// of the screen -- its HUD entry's byte 0 (0x8016B9F0, 0xC a panel; place_player_hud_parts gives a tag match's slot k corner
// k: 0 top left, 1 bottom left, 2 top right, 3 bottom right; the six-man engine has 4 / 5 at the top and bottom middle).
// A team match shows each side's legal man at its top corner and the man he tags next under him (team A left, team B
// right), the others' panels hidden; when the legal man changes (a tag, an elimination) the panels move: the corner byte,
// the panel's place (+8 / +0xA), its three quads placed again as place_player_hud_parts places them (the panel, the name
// plate, the icon), its picture copied again for its side (copy_player_hud_picture: by the corner's half). The spirit bar
// and the SPECIAL quads follow by themselves (update_hud_panels places them by the corner each frame).
GAMEFN(void, func_800DC85C, 0x800DC85Cu, (u32 bones, u32 parts, u32 spec));   // place_hud_quad_points
GAMEFN(void, func_8000F944, 0x8000F944u, (u32 pair, s32 file, s32 palette));   // load_picture_and_palette
GAMEFN(void, func_800DC818, 0x800DC818u, (u32 part, u32 pair));               // set_part_picture_pointers
#define HUD_PICS          0x8016D6F0u                       // 8 a panel: its picture's copy (picture, palette)
#define HUD_PIC_BY_PAD_A  0x80144BC0u                       // s8 a controller: the left panels' picture (+ 0x340), palette 0x32D
#define HUD_PIC_BY_PAD_B  0x80144BC8u                       // ... the right panels', palette 0x331
#define HUD_ENTRY(p)      (0x8016B9F0u + 0xCu * (u32)(p))   // +0 corner (& 7; bits 0x40 / 0x80 the spirit's up / down), +8 x, +0xA y
#define HUD_PANELS        0x80158E98u                       // u16: the panels set up
#define HUD_START_X       0x807847F0u                       // s16 a corner: the panel's place (the six-man engine's tables)
#define HUD_START_Y       0x807847FCu
#define HUD_PLATE_X       0x80784808u
#define HUD_PLATE_Y       0x80784814u
#define HUD_ICON_X        0x807847D8u
static struct { s16 x, y; s32 ax, ay; float sx, sy; u8 r, g, b, a; } hud_spec __attribute__((aligned(8)));
// (hud_corner / hud_pic: each panel's corner and the picture -- side | controller << 1 -- it shows: declared with tm, above)
// The panel's picture is the game's by its side and its controller (set_up_match_hud: file 0x340 + the table's entry for the
// slot's controller -- the player's letter, or C for the computer). Its letter follows the player: the man without the
// computer bit has the player's controller's picture, the others the computer's (so a tag or a take-over moves the "1").
static void hud_picture(int p, int side) {
    int pad = cpu(p) ? 0 : RDS32(NM_SLOT_PAD + 4u * (u32)p);
    if (pad < 0 || pad > 7) pad = 0;
    int want = side | pad << 1;
    if (hud_pic[p] == want) return;
    s32 file = 0x340 + (s32)(s8)RD8((side ? HUD_PIC_BY_PAD_B : HUD_PIC_BY_PAD_A) + (u32)pad);
    func_8000F944(HUD_PICS + 8u * (u32)p, file, side ? 0x331 : 0x32D);
    func_800DC818(0x8016D7F0u + 0x34u * (u32)p, HUD_PICS + 8u * (u32)p);
    hud_pic[p] = (s8)want;
}
u32 dbg_hud_moves;
static u32 dbg_hud_shown, dbg_hud_max, dbg_hud_panels, dbg_hud_missing;   // (svfix QA: lj_x)
static void hud_place(int p, int c) {
    u32 e = HUD_ENTRY(p);
    RD8(e) = (u8)((RD8(e) & 0xC0u) | (u32)c);
    RDS16(e + 8) = RDS16(HUD_START_X + 2u * (u32)c); RDS16(e + 0xA) = RDS16(HUD_START_Y + 2u * (u32)c);
    hud_spec.ax = 0; hud_spec.ay = 0; hud_spec.r = hud_spec.g = hud_spec.b = hud_spec.a = 0xFF;
    hud_spec.x = RDS16(e + 8); hud_spec.y = RDS16(e + 0xA); hud_spec.sx = 1.0f; hud_spec.sy = 1.0f;
    func_800DC85C(0x8016BB70u + 0xDCu * (u32)p, 0x8016D7F0u + 0x34u * (u32)p, (u32)&hud_spec);
    hud_spec.x = RDS16(HUD_PLATE_X + 2u * (u32)c); hud_spec.y = RDS16(HUD_PLATE_Y + 2u * (u32)c); hud_spec.sx = 0.95f; hud_spec.sy = 0.6f;
    func_800DC85C(0x80175390u + 0xDCu * (u32)p, 0x80176F10u + 0x34u * (u32)p, (u32)&hud_spec);
    hud_spec.x = RDS16(HUD_ICON_X + 2u * (u32)c); hud_spec.y = RDS16(e + 0xA); hud_spec.sx = 2.0f; hud_spec.sy = 1.0f;
    func_800DC85C(0x80170E90u + 0xDCu * (u32)p, 0x80172A10u + 0x34u * (u32)p, (u32)&hud_spec);
    hud_corner[p] = (s8)c; dbg_hud_moves++;
}
// ---- the score (svfix): each team's eliminations, on screen ---------------------------------------------------------------
// Requested: in the match, a score of how many pins each team has, placed the way the Royal Rumble places its
// extra on-screen text. The game's own numbers beside the HUD panels: show_player_hud_counts
// (func_800E0A0C, ovl_e) -- a two-digit number a side in the HUD's digit pictures (0x80153730), which the game's match HUD
// (update_hud_popups_and_counts, func_800E0304) shows for the Royal Rumble's counts (the men left to enter) and, under the
// falls rule 0x80000, for a tag match's falls a side (slot_fall_count of the side's two slots summed: counts[0] team 1's,
// counts[1] team 2's -- the two-player places, beside each side's top panel). A Survivor Series is the tag match without
// that rule, so the game never calls it; here it is called each frame the HUD updates with the same two numbers the tag
// match's falls would give: the men each team has eliminated. Its digit pictures are rebuilt only when a digit changes
// (its cache 0x8017C810, 3 bytes a side): the cache is cleared once a match so the first numbers are drawn.
GAMEFN(void, func_800E0A0C, 0x800E0A0Cu, (u32 counts));   // show_player_hud_counts
#define SCORE_DIGITS_SEEN 0x8017C810u      // s8 x 3 a side: the digits last drawn
#define SCORE_DIGIT_OBJ   0x80177590u      // the number bones: 0x294 a side, 3 digits 0xDC each (+0x14: the draw object -- hud_number_draw_objects)
static s16 score_counts[NM_SLOTS_CAP] __attribute__((aligned(8)));   // (one a side; past them -1: hidden)
static u32 score_calls, score_seen_steps = 0xFFFFFFFFu;
static int score_of(int t) {                 // (the men of the other team eliminated)
    int n = 0;
    for (int s = 0; s < tm.slots; s++) if (tm.team[s] == other(t) && tm.state[s] == MS_ELIMINATED) n++;
    return n;
}
static void show_score(void) {
    if (!tm.elim) return;                    // (plain N-on-N tag: one fall ends it, no score)
    if (tm.steps < score_seen_steps) for (u32 i = 0; i < 6; i++) RD8(SCORE_DIGITS_SEEN + i) = 0xFF;   // (a new match)
    score_seen_steps = tm.steps;
    for (int i = 2; i < NM_SLOTS_CAP; i++) score_counts[i] = -1;
    score_counts[0] = (s16)score_of(0); score_counts[1] = (s16)score_of(1);
    func_800E0A0C((u32)score_counts);
    score_calls++;
}
static int score_shown(int t) {
    u32 inst = RD32(SCORE_DIGIT_OBJ + 0x294u * (u32)t + 0x14u);
    return inst >= 0x80000400u && inst < 0x80800000u && !(RD32(inst) & 0x80u);
}
// (QA) lj_y  team 1's score | team 2's << 8 | the score's units shown on screen (bit 0 team 1, bit 1 team 2) << 16 |
//            frames drawn (/ 30, 8 bits) << 24
static u32 score_qa(void) {
    return (u32)(score_counts[0] & 0xFF) | (u32)(score_counts[1] & 0xFF) << 8 | (u32)(score_shown(0) | score_shown(1) << 1) << 16 |
           ((score_calls / T_SECOND) & 0xFF) << 24;
}
// the match HUD has updated (slots.c match_slots_hud): each slot's panel shown at its corner or hidden. 1: done (a team match)
int teams_hud(void) {
    static const u32 obj[3] = { SIXA_80154668, SIXA_801556F0, SIXA_80155B50 };
    if (!tm.live) return 0;
    int want[NM_SLOTS_CAP];
    for (int s = 0; s < NM_SLOTS_CAP; s++) want[s] = -1;
    // (svfix: power bars kept to 4 -- always the legal wrestlers in the match, then the next
    //  two in line, swapped as wrestlers are tagged in, eliminated, etc. Each side's legal man at its top corner and its NEXT IN
    //  LINE under him: the waiting man who has waited longest -- the one who comes in when the legal man is eliminated
    //  (pick_next's order). It was the legal man's partner, which for a player's legal man is the waiting man nearest him,
    //  so the lower panels changed as he walked about the ring. Four panels at most; every other one hidden.)
    for (int t = 0; t < 2; t++) {
        int L = tm.legal[t];
        if (L < 0) continue;
        want[L] = t * 2;
        int p = -1; u32 since = 0xFFFFFFFFu;
        for (int s = 0; s < tm.slots; s++)
            if (tm.team[s] == t && tm.state[s] == MS_WAITING && present(s) && tm.since[s] < since) { since = tm.since[s]; p = s; }
        if (p >= 0 && p != L) want[p] = t * 2 + 1;
    }
    int panels = RD16(HUD_PANELS), shown = 0;
    for (int s = 0; s < tm.slots && s < panels && s < NM_SLOTS_CAP; s++) {
        // (placed again whenever the panel is not where it should be: its corner byte as the HUD has it now -- an area
        //  change sets the HUD up again, slot k at place k, which a remembered corner would not see)
        if (want[s] >= 0 && (hud_corner[s] != want[s] || (int)(RD8(HUD_ENTRY(s)) & 7u) != want[s])) hud_place(s, want[s]);
        if (want[s] >= 0) shown++;
        if (want[s] >= 0) hud_picture(s, want[s] >> 1);
        for (int k = 0; k < 3; k++) {
            u32 inst = RD32(obj[k] + 0xDCu * (u32)s + 0x14u);
            if (inst < 0x80000400u || inst >= 0x80800000u) continue;
            if (want[s] < 0) RD32(inst) |= 0x80u; else RD32(inst) &= ~0x80u;
        }
    }
    show_score();
    int missing = 0;
    for (int s = panels; s < tm.slots && s < NM_SLOTS_CAP; s++) if (want[s] >= 0) missing++;
    dbg_hud_shown = (u32)shown; if ((u32)shown > dbg_hud_max) dbg_hud_max = (u32)shown;
    dbg_hud_panels = (u32)panels; if ((u32)missing > dbg_hud_missing) dbg_hud_missing = (u32)missing;
    return 1;
}

// QA: state.csv lj_a .. lj_h (QA_STATE + 0x244 ..) while a team match is up and after it (logic.c qa_state)
//  lj_a  tags team A | tags team B << 8 | eliminations << 16 | a side << 24
//  lj_b  slots that were ever the legal man (bits 0..15) | slots eliminated << 16
//  lj_c  legal A | legal B << 8 | men left A << 16 | left B << 24
//  lj_d  winner (1 A, 2 B, 0 none) | over << 2 | elimination << 3 | live << 4 | waiting men on the apron at the set-up << 8 |
//        referee's counts stopped on a waiting man << 16 | errors << 24
//  lj_e  eliminated men out of the ring | put away (out of sight) << 8 | next legal men after an elimination << 16 | of those
//        put away, walked up the aisle all the way << 24 (4 bits) | men out the elimination did not see << 28 (4 bits)
//  lj_f  the legal man's next tag chosen anew (rotation) | slots tagged in (bits) << 16
//  lj_g  the most men in the ring at once | men held 60 s in one state (stuck) << 8 | match seconds << 16
//  lj_h  steps with a waiting man in the ring (12 bits) | men counted out << 12 | targets on no man put right (target_fix) << 16 | pairs kept through a
//        hand-over << 24
int teams_qa_on(void) { return tm.q_qa; }
void teams_qa(u32 q) {
    RD32(q + 0x00) = (tm.q_tags[0] & 0xFF) | (tm.q_tags[1] & 0xFF) << 8 | (tm.q_elims & 0xFF) << 16 | (u32)tm.per_side << 24;
    RD32(q + 0x04) = (tm.q_legal_seen & 0xFFFF) | (tm.q_elim_mask & 0xFFFF) << 16;
    RD32(q + 0x08) = (u32)(tm.legal[0] & 0xFF) | (u32)(tm.legal[1] & 0xFF) << 8 | (u32)(tm.left[0] & 0xFF) << 16 | (u32)(tm.left[1] & 0xFF) << 24;
    RD32(q + 0x0C) = (u32)tm.winner | (u32)tm.over << 2 | (u32)(tm.elim & 1) << 3 | (u32)tm.live << 4 | (tm.q_apron & 0xFF) << 8 |
                     (tm.q_pins_stopped & 0xFF) << 16 | (tm.q_errors & 0xFF) << 24;
    RD32(q + 0x10) = (tm.q_left_ring & 0xFF) | (tm.q_gone & 0xFF) << 8 | (tm.q_next_legal & 0xFF) << 16 | (tm.q_walked & 0xF) << 24 | (tm.q_stray & 0xF) << 28;
    RD32(q + 0x14) = (tm.q_picks & 0xFFFF) | (tm.q_tagged_in & 0xFFFF) << 16;
    RD32(q + 0x18) = (tm.q_ring_max & 0xFF) | (tm.q_stuck & 0xFF) << 8 | ((tm.steps / T_SECOND) & 0xFFFF) << 16;
    RD32(q + 0x1C) = (tm.q_waiting_in & 0xFFF) | (tm.q_countouts & 0xF) << 12 | (tm.q_targets_fixed & 0xFF) << 16 | (tm.q_pairs_kept & 0xFF) << 24;
}
// (survivor round 2) lj_i  take-overs | the player's slot now << 8 | his first slot << 16 | his team << 24 (0xFF: none)
//                    lj_j  attacks the player began after a take-over (strikes 34, grabs 80) | his steps since (/30) << 16
// (round 6) lj_k  steps a human's man had a teammate (or an eliminated man) as his target | a CPU's man's << 16
//            lj_l  the player's C-right presses (qa_sv_p1 & 2) | the different men he has targeted since (bits, 8) << 16 | the
//                  presses after which his target was a teammate << 24 (4 bits)
//            lj_m  steps an eliminated man walked out far from the ring (past 650 from its middle), nobody else out there (past
//                  500), with the camera's look point nearer the ring's middle than him | nearer him << 16 (following him)
static u32 r6_tt_h, r6_tt_c, r6_cr, r6_cr_bad, r6_tmask, r6_cam_ok, r6_cam_far;
void teams_qa_more(u32 q) {
    RD32(q + 0x00) = (tm.q_takeovers & 0xFF) | (u32)tm.q_player_slot << 8 | (tm.q_player_first & 0xFF) << 16 | (u32)tm.q_player_team << 24;
    RD32(q + 0x04) = (tm.q_player_acts & 0xFFFF) | ((tm.q_player_steps / T_SECOND) & 0xFFFF) << 16;
    RD32(q + 0x08) = (r6_tt_h & 0xFFFF) | (r6_tt_c & 0xFFFF) << 16;
    RD32(q + 0x0C) = (r6_cr & 0xFFFF) | (r6_tmask & 0xFF) << 16 | (r6_cr_bad & 0xF) << 24;
    RD32(q + 0x10) = (r6_cam_ok & 0xFFFF) | (r6_cam_far & 0xFFFF) << 16;
    { extern u32 dbg_rt_calls, dbg_pm_calls; RD32(q + 0x1C) = (dbg_rt_calls & 0xFFFF) | (dbg_pm_calls & 0xFFFF) << 16; }   // (lj_p: the patches reached)
    { extern u32 dbg_tl_calls, dbg_tl_dropped; RD32(q + 0x20) = (dbg_tl_calls & 0xFFFF) | (dbg_tl_dropped & 0xFFFF) << 16; }   // (lj_q, round 7: the
                                                                    //  target lists built | teammates taken off them << 16)
    // (svfix) lj_s  count-outs | the count's numbers shown at the last one << 8 | the count-out runs (0x80162A80 bit 0) << 16 |
    //               count-out kind (0x800A9462) << 20 | the shortest time on the floor before a count-out, seconds (8 bits) << 24
    //         lj_t  the longest a legal man stayed on the floor, seconds | legal-man seconds on the floor in all << 16
    RD32(q + 0x28) = (tm.q_countouts & 0xFF) | (tm.q_co_shown & 0xFF) << 8 | (RD8(T_COUNT_ON) & 1u) << 16 | (RD8(0x800A9462u) & 0xFu) << 20 |
                     ((tm.q_co_floor_min / T_SECOND) & 0xFF) << 24;
    RD32(q + 0x2C) = ((tm.q_floor_max / T_SECOND) & 0xFFFF) | ((tm.q_floor_steps / T_SECOND) & 0xFFFF) << 16;
    // (svfix) lj_u  the select's picks put in the game's order (times, 4 bits) | its state << 4 (2 bits) | the Select teams
    //               (bit 0 team 1, bit 1 team 2) << 6 | the picks it took << 8 | men drawn for the Random teams << 16 |
    //               times back on it (B) << 24
    //         lj_v  the select's slides to the other team's screen | the picks placed at the first one << 8 (0xFF: none) |
    //               the PLAYER page's controllers of picks 0..3, 4 bits each << 16
    RD32(q + 0x30) = (dbg_sel_moved & 0xF) | (u32)(sel_on & 3) << 4 | (u32)(sel_mask() & 3) << 6 | (u32)(sel_total & 0xFF) << 8 |
                     (dbg_sel_drawn & 0xFF) << 16 | (dbg_sel_restored & 0xFF) << 24;
    RD32(q + 0x34) = (dbg_sel_slides & 0xFF) | (dbg_sel_first_slide & 0xFF) << 8 | (u32)(sel_orig[0] & 0xF) << 16 | (u32)(sel_orig[1] & 0xF) << 20 |
                     (u32)(sel_orig[2] & 0xF) << 24 | (u32)(sel_orig[3] & 0xF) << 28;
    // (svfix) lj_w  the men in the match against the select's picks (once the match is up, the men's own records +0xA0):
    //               team 1's men who are team 1's picks | team 2's men who are team 2's picks << 8 | team 2's men who are any
    //               of team 1's picks << 16 | checked << 24
    static u32 sel_check, sel_check_steps = 0xFFFFFFFFu;
    if (tm.steps < sel_check_steps) { sel_check = 0; dbg_hud_max = dbg_hud_missing = 0; }   // (a new match)
    sel_check_steps = tm.steps;
    if (!(sel_check >> 24) && tm.steps > T_SECOND && dbg_sel_moved) {
        int n = eff_size(), a = 0, b = 0, cross = 0;
        for (int s = 0; s < tm.slots; s++) {
            if (tm.team[s] == 0xFF || !present(s)) continue;
            u16 id = (u16)(RDS16(rec(s) + T_ID) & 0x0FFF);
            for (int j = 0; j < sel_total && j < 16; j++) {
                int k, t = sel_tk(j, &k);
                u16 pid = (u16)(((u16)sel_saved[j][0] << 8 | sel_saved[j][1]) & 0x0FFF);
                if (pid != id) continue;
                if (t == tm.team[s]) { if (t == 0) a++; else b++; } else if (t == 0) cross++;
            }
        }
        (void)n;
        sel_check = (u32)a | (u32)b << 8 | (u32)cross << 16 | 1u << 24;
    }
    RD32(q + 0x38) = sel_check;
    // (svfix) lj_x  the HUD's panels shown now | the most shown at once << 4 | the HUD's panels (0x80158E98) << 8 | the most
    //               men to show who had no panel << 16 | panel moves << 24
    RD32(q + 0x3C) = (dbg_hud_shown & 0xF) | (dbg_hud_max & 0xF) << 4 | (dbg_hud_panels & 0xFF) << 8 | (dbg_hud_missing & 0xFF) << 16 |
                     (dbg_hud_moves & 0xFF) << 24;
    // (svfix, the Survivor Series' RULES) lj_r  its RULES loaded from its own word | from the tag preset with the 20 count << 4 |
    //               stored in its own word << 8 | the tag slot as first seen after the store << 12 | the tag slot's own COUNT
    //               OUT row << 16 | the match's COUNT OUT row << 20 | the RULES page driver (qa_sv_rules_co) done << 24
    { extern u32 dbg_sv_rules_qa;
      RD32(q + 0x24) = (sv_q_loads & 0xF) | (sv_q_defaults & 0xF) << 4 | (sv_q_stores & 0xF) << 8 | (sv_q_tag_ok & 1u) << 12 |
                       (sv_q_tag_co & 0xF) << 16 | (u32)(RD8(SV_RULE_ROWS + 2) & 0xF) << 20 | ((dbg_sv_rules_qa >> 24) & 1u) << 24; }
    RD32(q + 0x40) = score_qa();                                    // (svfix: lj_y -- the score on screen, below)
    // (svfix item 5) lj_z  extra dodges given | runners that met the game's test << 12 | the plan-choice hook fired << 24 |
    //                      the late path ran << 25 | the game's own dodges seen (6 bits) << 26
    { extern u32 dbg_dodge_hook, dbg_dodge_late, dbg_dodge_runners, dbg_dodge_added, dbg_dodge_game, dbg_dodge_watch;
      RD32(q + 0x44) = ((dbg_dodge_added + dbg_dodge_watch) & 0xFFFu) | (dbg_dodge_runners & 0xFFFu) << 12 | (dbg_dodge_hook ? 1u : 0u) << 24 |
                       (dbg_dodge_late ? 1u : 0u) << 25 | (dbg_dodge_game > 63 ? 63u : dbg_dodge_game) << 26; }
    { extern int qa_tag_reach; extern u32 qa_tag_reach_word(void); if (qa_tag_reach) RD32(q + 0x44) = qa_tag_reach_word(); }       // (svfix: the tag-by-reach driver's counts in its place)
}
static int r6_cr_wait = -1;
static void r6_measure(void) {
    if (tm.steps == 1) { r6_tt_h = r6_tt_c = r6_cr = r6_cr_bad = r6_tmask = r6_cam_ok = r6_cam_far = 0; r6_cr_wait = -1; }
    int far_walker = 0, others_out = 0, walker = -1;
    for (int s = 0; s < tm.slots; s++) {
        if (tm.team[s] == 0xFF || !present(s)) continue;
        if (tm.state[s] == MS_ELIMINATED) {
            float x = wx(s), z = wz(s);
            if (tm.exit[s] != T_EXIT_GONE && x * x + z * z > 650.0f * 650.0f && z < 3000.0f) { far_walker = 1; walker = s; }
            continue;
        }
        s32 tg = RDS32(rec(s) + T_TARGET), st = RDS32(rec(s) + T_STATE);
        { float x = wx(s), z = wz(s); if (x * x + z * z > 500.0f * 500.0f) others_out = 1; }
        if (tg < 0 || tg >= tm.slots || tg == s || tm.team[tg] == 0xFF) continue;
        if (!(RD16(rec(s) + T_AREA) & 1u) || st < 1 || st > 3 || tm.state[s] == MS_WAITING) continue;   // (in the ring, standing, not waiting)
        if (tm.team[tg] == tm.team[s] || tm.state[tg] == MS_ELIMINATED) {
            if (cpu(s)) r6_tt_c++;
            else if (tm.team[tg] == tm.team[s]) r6_tt_h++;          // (a player's target an eliminated man: his till he presses
                                                                    //  C-right, as a stock player's is -- the game never turns him)
            static u8 said; static s8 said_s = -1, said_t = -1;
            if (said < 40 && (said_s != s || said_t != tg)) {          // (the log: who, what he was in, his target before)
                said++; said_s = (s8)s; said_t = (s8)tg;
                removal_s("teams: r6 target "); removal_s(cpu(s) ? "CPU " : "HUMAN "); removal_num(s); removal_s(" -> "); removal_num(tg);
                removal_s(tm.team[tg] == tm.team[s] ? " (teammate)" : " (eliminated)"); removal_s(" state "); removal_num(st);
                removal_s(" prev target "); removal_num(tm.prev_tgt[s]); removal_s(" tm.state "); removal_num(tm.state[s]);
                removal_s(" at "); removal_num((s32)(tm.steps / T_SECOND)); removal_say();
            }
        }
    }
    if (far_walker && !others_out) {                               // (only he is out there: does the camera go after him?)
        float cx = *(volatile float*)(0x80158FF4u + 12u), cz = *(volatile float*)(0x80158FF4u + 20u);   // (the frame's camera: the point looked at)
        float dx = cx - wx(walker), dz = cz - wz(walker);
        if (dx * dx + dz * dz < cx * cx + cz * cz) r6_cam_far++; else r6_cam_ok++;   // (nearer him than the ring's middle: following him)
    }
    // (the player's C-right: 20 steps after each press, his target -- a teammate is a bad press; the men he reaches)
    int h = tm.q_player_slot;
    if (r6_cr_wait > 0 && --r6_cr_wait == 0 && h < tm.slots && !cpu(h)) {
        s32 tg = RDS32(rec(h) + T_TARGET);
        if (tg >= 0 && tg < tm.slots && tg != h) { r6_tmask |= 1u << (tg & 7); if (tm.team[tg] == tm.team[h]) r6_cr_bad++; }
    }
}
void teams_qa_cright(void) { r6_cr++; r6_cr_wait = 20; }

// QA (qa_sv_p1): player 1's controller pressed as a player would. Until his man is eliminated he does nothing (the computer
// side beats and pins him: the take-over is what is tried); after the take-over he plays the man he has now -- into the ring
// (from the apron: toward the middle with C-up, through the ropes; from the floor the same at the apron), at his man, B to
// strike and A to grab when close. Buttons only, on the controller: the game turns them into his man's moves.
int qa_sv_p1;
// (QA, qa_tag_reach) player 1 tags by reach as a player does: his legal man walks to a point just inside the ropes in front
// of a waiting teammate on the apron (each teammate in turn), then C-up with the stick toward that teammate (the tag at the
// ropes); with 2, every third try C-up toward the ropes in front of a side with no man of his on that apron (the way out),
// then back into the ring. Buttons only. Counted: tries beside a teammate, tags of that very man, the way out taken beside
// a teammate (110 within 2 s of such a press: the bug), tries away from them, the way out taken there.
int qa_tag_reach;
u32 dbg_tr_zone_waits, dbg_tr_tries, dbg_tr_tagged, dbg_tr_other, dbg_tr_exit_beside, dbg_tr_away, dbg_tr_exit_away;
static int tr_target = -1, tr_mode, tr_phase, tr_count, tr_last_legal = -1;
static u32 tr_press_t, tr_wait;
static void tr_inner(int s, float* x, float* z) {               // (the point inside the ropes in front of the apron man s)
    float ax = wx(s), az = wz(s);
    if (fabs_f(az) > fabs_f(ax)) { *x = ax; *z = az > 0 ? 205.0f : -205.0f; } else { *x = ax > 0 ? 205.0f : -205.0f; *z = az; }
}
static void qa_pad_tag(u32 pad) {
    if (!tm.live || tm.over) return;
    int t = tm.q_player_team;
    if (t > 1) return;
    int h = tm.legal[t];
    if (h < 0 || cpu(h)) return;
    u32 r = rec(h);
    s32 st = RDS32(r + T_STATE);
    u16 area = RD16(r + T_AREA), b = 0;
    if (h != tr_last_legal) {                                       // (a tag happened, or a new legal man)
        if (tr_last_legal >= 0 && tr_phase == 2 && tr_mode == 0) { if (h == tr_target) dbg_tr_tagged++; else dbg_tr_other++; }
        tr_last_legal = h; tr_phase = 0; tr_target = -1; tr_wait = tm.steps + 3 * T_SECOND;
        removal_s("qa tag: legal man now slot "); removal_num(h); removal_s(" (tries "); removal_num((s32)dbg_tr_tries); removal_s(", tagged as aimed ");
        removal_num((s32)dbg_tr_tagged); removal_s(", another "); removal_num((s32)dbg_tr_other); removal_s(", out beside a teammate ");
        removal_num((s32)dbg_tr_exit_beside); removal_s(")"); removal_say();
    }
    // the way out taken: within 2 s of a press
    if (st == 110 && tr_phase == 2) {
        if (tr_mode == 0) dbg_tr_exit_beside++; else dbg_tr_exit_away++;
        removal_s(tr_mode == 0 ? "qa tag: OUT THROUGH THE ROPES beside teammate slot " : "qa tag: out through the ropes away from his men, as asked (slot ");
        removal_num(tr_target); removal_s(tr_mode == 0 ? "" : ")");
        { int p = RDS32(r + T_PARTNER); extern s32 func_801381E0(u32 w); extern s32 func_801384A0(u32 a, u32 b);
          if (tr_mode == 0 && p >= 0 && p < tm.slots && p != h) { removal_s(" -- partner "); removal_num(p); removal_s(" st "); removal_num(RDS32(rec(p) + T_STATE));
            removal_s(" bits "); removal_num(RD8(rec(p) + T_TAG_FLAGS)); removal_s(" zone "); removal_num(func_801381E0(rec(p)));
            removal_s(" reach "); removal_num(func_801384A0(r, rec(p))); removal_s(" at "); removal_num((s32)wx(p)); removal_s(","); removal_num((s32)wz(p)); } }
        removal_say();
        tr_phase = 3;
    }
    if (tm.steps < tr_wait || st > 3) return;
    if (!(area & 1u)) {                                             // (outside: back in, toward the middle, C-up at the ropes)
        b = dpad_to(-wx(h), -wz(h)); if ((tm.steps & 7u) < 2u) b |= 0x0008u;
        RD16(pad) |= b; tr_phase = 0; tr_target = -1; return;
    }
    if (tr_phase == 2 || tr_phase == 3) {                          // (a try made: the next one after a while)
        if (tm.steps - tr_press_t > 2 * T_SECOND) { tr_phase = 0; tr_target = -1; }
        return;
    }
    if (tr_target < 0) {
        tr_count++;
        tr_mode = (qa_tag_reach >= 2 && tr_count % 3 == 0) ? 1 : 0;
        if (tr_mode == 0) {                                         // (the next teammate on the apron, in turn)
            for (int k = 0; k < tm.slots && tr_target < 0; k++) {
                int s = (int)((u32)(tr_count + k) % (u32)tm.slots);
                if (s != h && tm.team[s] == t && tm.state[s] == MS_WAITING && present(s) && (RD16(rec(s) + T_AREA) & 7u) == 2u) tr_target = s;
            }
            if (tr_target < 0) return;
        } else tr_target = 99;                                      // (the far side's ropes: the other team's corner)
        tr_phase = 1;
    }
    float px, pz, sx, sz;
    if (tr_mode == 0) {
        if (tr_target >= tm.slots || tm.state[tr_target] != MS_WAITING || (RD16(rec(tr_target) + T_AREA) & 7u) != 2u) { tr_target = -1; tr_phase = 0; return; }
        tr_inner(tr_target, &px, &pz); sx = wx(tr_target); sz = wz(tr_target);
    } else {                                                        // (team A's corner is - -, team B's + +: the other side's middle)
        float sg = t == 0 ? 1.0f : -1.0f;
        px = sg * 205.0f; pz = 0.0f; sx = sg * 300.0f; sz = 0.0f;
    }
    float dx = px - wx(h), dz = pz - wz(h);
    if (dx * dx + dz * dz > 22.0f * 22.0f) { RD16(pad) |= dpad_to(dx, dz); return; }   // (walk there)
    // (a player waits for his man to stand ready on the apron -- half a second: f8 pressed the very step the man stood up after a
    //  blow, a step before the partner by reach was set after it, and went out; a player's reaction is slower than that)
    static u32 tr_ready_since; static int tr_ready_who = -1;
    if (tr_mode == 0) {
        if (RDS32(rec(tr_target) + T_STATE) != 1) { tr_ready_who = -1; return; }
        // (f9: a teammate who has stepped past his corner's line toward the side's middle is out of the game's own tag zone
        //  -- at_own_tag_corner, x and z past 20 -- and no tag reaches him, in a stock tag match too: wait for him to be in it)
        // (svfix 11-28: the driver no longer waits for the zone -- the line now keeps the men in it; it counts a press beside a
        //  man out of the zone, dbg_tr_zone_waits, to tell such an exit from a real one)
        { extern s32 func_801381E0(u32 w); if (!func_801381E0(rec(tr_target))) dbg_tr_zone_waits++; }
        if (tr_ready_who != tr_target) { tr_ready_who = tr_target; tr_ready_since = tm.steps; }
        if (tm.steps - tr_ready_since < 15u) return;
    }
    RD16(pad) |= (u16)(dpad_to(sx - wx(h), sz - wz(h)) | 0x0008u);  // (at the ropes: the stick toward him, C-up)
    tr_phase = 2; tr_press_t = tm.steps;
    if (tr_mode == 0) dbg_tr_tries++; else dbg_tr_away++;
    removal_s(tr_mode == 0 ? "qa tag: C-up beside teammate slot " : "qa tag: C-up at the ropes away from his men");
    if (tr_mode == 0) { removal_num(tr_target); removal_s(" (partner "); removal_num(RDS32(r + T_PARTNER)); removal_s(")"); }
    removal_s(" at "); removal_num((s32)(tm.steps / T_SECOND)); removal_s(" s"); removal_say();
}
// (QA) lj_z while qa_tag_reach: tries beside | tagged as aimed << 8 | out beside << 16 (the bug) | away tries << 20 | out away << 26
u32 qa_tag_reach_word(void) {
    return (dbg_tr_tries & 0xFF) | (dbg_tr_tagged & 0xFF) << 8 | (dbg_tr_exit_beside & 0xF) << 16 | (dbg_tr_away & 0x3F) << 20 | (dbg_tr_exit_away & 0x3F) << 26;
}
// (svfix, qa_sv_p1 & 4) player 1 LEAVES THE RING and stays out on the floor, from the bell on and with every man he takes over:
// the referee's count is what is tried -- with the count-out on, his man is counted out at the count's end (not the step he
// lands outside: the play test of 7a574258), with it off he stays out as long as he likes. Buttons only: through the
// ropes the way he came in (the stick out from the ring's middle, C-up at the ropes; off the apron the stick out), then on
// the floor a few steps out from the apron and nothing more. Back in the ring (thrown in): out again.
static void qa_pad_leave(u32 pad) {
    int h = tm.q_player_slot;
    if (h >= tm.slots || tm.state[h] != MS_LEGAL || cpu(h)) return;    // (waiting on the apron: the game's own tag rules)
    u32 r = rec(h);
    if (RDS32(r + T_STATE) > 3) return;                                // (in a move or down: his buttons as the game takes them)
    u16 area = RD16(r + T_AREA), b = 0;
    float x = wx(h), z = wz(h), far = fabs_f(x) > fabs_f(z) ? fabs_f(x) : fabs_f(z);
    if ((area & 3u) || far < 330.0f) {
        b = dpad_to(x, z);                                             // (out from the middle; z toward the far side when centred)
        if (!b) b = 0x0400u;
        if ((area & 1u) && (tm.steps & 7u) < 2u) b |= 0x0008u;         // (C-up at the ropes: through them)
    }
    RD16(pad) |= b;
}
void teams_qa_pad(u32 pad) {
    if (qa_tag_reach) { qa_pad_tag(pad); return; }                   // (svfix: player 1 tags by reach)
    if (qa_sv_p1 & 4) { if (tm.live && !tm.over) qa_pad_leave(pad); return; }
    if (!qa_sv_p1 || !tm.live || tm.over || !tm.q_takeovers) return;
    int h = tm.q_player_slot;
    if (h >= tm.slots || tm.state[h] == MS_ELIMINATED || cpu(h)) return;
    u32 r = rec(h);
    s32 st = RDS32(r + T_STATE), tg = RDS32(r + T_TARGET);
    if (st > 3) return;                                            // (in a move or down: his buttons as the game takes them)
    u16 area = RD16(r + T_AREA), b = 0;
    u32 now = tm.steps;
    float x = wx(h), z = wz(h);
    if (!(area & 1u)) {                                            // (not in the ring: toward its middle, C-up at the ropes)
        b = dpad_to(-x, -z);
        if ((now & 7u) < 2u) b |= 0x0008u;
    } else if (tg < 0 || tg >= tm.slots || !present(tg)) {
        b = (now & 7u) == 0 ? 0x0001u : 0;                         // (C-right: his focus on a man)
    } else if ((qa_sv_p1 & 2) && (now % 90u) == 0u) {
        b = 0x0001u; teams_qa_cright();                           // (round 6: C-right every 3 s -- the target switch, as a player tries it)
    } else {
        float dx = wx(tg) - x, dz = wz(tg) - z, d = sqrt_f(dx * dx + dz * dz);
        if (d > 85.0f) b = dpad_to(dx, dz);
        else b = (now % 24u) < 2u ? 0x8000u : ((now % 6u) < 2u ? 0x4000u : 0);   // (a grab now and then, else strikes)
    }
    RD16(pad) |= b;
}

// ---- the waiting men's dodge (svfix item 5) --------------------------------------------------------------------------------
// Requested: the AI much stronger in Survivor Series matches with more than 3 men a team -- dodging about 50% more
// at least. The apron audit (2026-11-27, its QA block below): a waiting man is knocked off the apron by a man rebounding off the
// ropes beside him (knock_men_off_apron, 0x801211F8: every man on the apron within 66 of the rebounder, team-blind), and the
// line of three to seven waiting men covers most of a side's ropes -- rebounds with a waiting man within reach: stock 3 in
// 93, 4-on-4 14 in 43, 8-on-8 28 in 60. The game's own answer is the dodge: when a computer man on the apron picks a new
// plan with his target in the ring (ai_choose_on_apron_in_tag_match, 0x800F3D70), on a skill roll, a man RUNNING (state 3)
// within 160 of him and facing him (within 0x11C of the line to him) makes him back away -- plan 7, defend briefly: R on the
// apron is state 9, the back-away, and a man backing away is skipped by the knock-off (+0x80 bit 0) -- on 800 in 1000, 400
// for his own partner (+0x0C). Here, with more than three a side, a computer waiting man on the apron whose new plan is not
// the dodge, with such a runner by the game's own test (measure_between_points from the runner's place to his, the same 160
// and 0x11C), gets one more roll at it: 1000 in 1000 for any runner but his partner (80% -> 100%, the skill roll's misses
// too) and 333 for his partner (40% -> 60%); the dodge is set the game's way (ai_set_plan(7)). Not when the game sent him
// into the ring (plans 33 / 35: a man free to act).
// Where: at the end of the CPU's plan choice -- ai_plan_0_choose (0x800FD970, converted) is reached through the plan table
// 0x80145A10 by run_cpu_step (0x800F03F0, translated), so a return hook on it (hooks_recomp.c) can fire; if it never does
// (a converted function's hook not reached), the same choice is looked at after run_cpu_step's step (arcade_on_cpu_done),
// one step late. QA counts which path ran.
GAMEFN(void, func_8012EB34, 0x8012EB34u, (u32 from, u32 to, u32 out));   // measure_between_points: 9 floats to out
GAMEFN(s32, func_8012E294, 0x8012E294u, (s32 a, s32 b));                 // angle_difference (-2048 .. 2048)
GAMEFN(s32, func_8012E040, 0x8012E040u, (s32 chance));                   // chance_in_1000
GAMEFN(void, func_800FCEB4, 0x800FCEB4u, (s32 plan));                    // ai_set_plan (the AI record being decided)
#define AI_WRESTLER_NOW 0x8016B8E8u      // the record of the man the CPU is deciding
#define AI_OWN_POS      0x80159674u      // his place, as the CPU's step copied it (ai_own_x)
#define T_RUN_FROM      0x120u           // a man's place the measure starts from (the last steps' first)
static float dodge_out[9] __attribute__((aligned(8)));
u32 dbg_dodge_hook, dbg_dodge_late, dbg_dodge_runners, dbg_dodge_added, dbg_dodge_game, dbg_dodge_partner, dbg_dodge_watch;
static s8 dodge_seen[NM_SLOTS_CAP]; static u32 dodge_seen_t[NM_SLOTS_CAP];
// the game's own test: a man running (state 3) within 160 of him (from the runner's place to the CPU's copy of his), facing
// him within 0x11C -- from slot `from` on; -> the runner, -1 none
static int dodge_runner(int s, int from) {
    for (int r = from; r < tm.slots; r++) {
        if (r == s || !present(r) || RDS32(rec(r) + T_STATE) != 3) continue;
        func_8012EB34(rec(r) + T_RUN_FROM, AI_OWN_POS, (u32)dodge_out);
        if (!(dodge_out[4] < 160.0f)) continue;                     // (the ground distance)
        s32 d = func_8012E294((s32)dodge_out[7], RDS32(rec(r) + T_FACING));
        if (d < 0) d = -d;
        if (d >= 0x11C) continue;                                   // (not running at him)
        return r;
    }
    return -1;
}
// a computer waiting man on his apron, the CPU deciding him now (its AI record his) -> that record, else 0
static u32 dodge_man(s32 s) {
    if (!tm.live || tm.over || tm.per_side <= 3 || s < 0 || s >= tm.slots || tm.team[s] == 0xFF) return 0;
    if (tm.state[s] != MS_WAITING || !cpu(s) || (RD16(rec(s) + T_AREA) & 7u) != 2u) return 0;
    u32 ai = RD32(T_AI_CURRENT);
    if (!GAME_PTR(ai) || RD32(AI_WRESTLER_NOW) != rec(s)) return 0;
    return ai;
}
void teams_dodge(s32 s, int from_hook) {
    if (from_hook) { extern void teams_taunt_choice(s32 s); teams_taunt_choice(s); }   // (svfix: the waiting men's taunts, below)
    if (from_hook) dbg_dodge_hook++;
    else if (dbg_dodge_hook) return;                               // (the hook fires: never the late path)
    else dbg_dodge_late++;
    u32 ai = dodge_man(s);
    if (!ai) return;
    if ((RD8(ai + AI_FLAGS) & 3u) != 1u) return;                    // (a plan chosen this step)
    s32 plan = RDS32(ai + AI_PLAN);
    if (plan == 7) { dbg_dodge_game++; return; }                   // (the game's own dodge)
    if (plan == 0 || plan == 33 || plan == 35) return;
    s32 partner = RDS32(rec(s) + T_PARTNER);
    for (int r = dodge_runner(s, 0); r >= 0; r = dodge_runner(s, r + 1)) {
        dbg_dodge_runners++;
        if (s < NM_SLOTS_CAP) { dodge_seen[s] = (s8)r; dodge_seen_t[s] = tm.steps; }
        if (!func_8012E040(r == partner ? 333 : 1000)) continue;
        func_800FCEB4(7);
        dbg_dodge_added++; if (r == partner) dbg_dodge_partner++;
        return;
    }
}
// (svfix item 5, f3c: at the plan choices alone the extra roll came 8 times in a 23-minute 4-on-4 -- a waiting man seldom
//  chooses a plan in the second a man runs at him, and the dodges were 28 against 33 before.) So also AS a man runs at him:
//  once each run (a runner not rolled for in the last 1.5 s), a computer waiting man on his feet on the apron who is not
//  already dodging gets the stronger roll for that runner -- 1000 in 1000, 600 for his partner (the game's 800 / 400 lifted
//  as at the plan choice; f4 with the game's own 800 / 400: dodges with a runner near +44% a minute, under the +50% asked)
//  -- and the dodge the game's way (ai_set_plan(7)), as the game's chooser would give it had his plan ended then. After each
//  of his CPU steps (arcade_on_cpu_done). Never a player's man.
void teams_dodge_watch(s32 s) {
    u32 ai = dodge_man(s);
    if (!ai || s >= NM_SLOTS_CAP) return;
    s32 st = RDS32(rec(s) + T_STATE);
    if (st < 1 || st > 3 || RDS32(ai + AI_PLAN) == 7) return;      // (on his feet, not dodging already)
    s32 partner = RDS32(rec(s) + T_PARTNER);
    for (int r = dodge_runner(s, 0); r >= 0; r = dodge_runner(s, r + 1)) {
        if (dodge_seen[s] == r && tm.steps - dodge_seen_t[s] < 45u) continue;   // (rolled for this run already)
        dodge_seen[s] = (s8)r; dodge_seen_t[s] = tm.steps;
        dbg_dodge_runners++;
        if (!func_8012E040(r == partner ? 600 : 1000)) continue;
        func_800FCEB4(7);
        dbg_dodge_watch++; if (r == partner) dbg_dodge_partner++;
        return;
    }
}

// ---- who a man may target, and whom the camera frames (survivor round 6, a play test) ----------------------------
// (rc2) In a match, players can't focus on their own team members, as in tag matches.
// The target switch (C-right, the CPU's too: ai_press_c_right_when_free) is func_800EC484 -- in this build the six-man
// engine's rewrite (six-engine/work/rw/r_800EC484.c): the men in play by distance, never himself, his current target
// (+0x08) or his partner (+0x0C). That is the stock tag match's rule: a side of two, the other man his +0x0C. A team of
// up to eight has one +0x0C (the man he tags with: teams.c ONE PARTNER), so his other teammates were targetable. Here the
// same function, the rewrite's own steps, with the partner rule taken per side: in a team match nobody of his own team,
// and nobody eliminated (out of the match, +0x94 & 1, walking out); every other match exactly as before.
#endif
u32 dbg_rt_calls, dbg_pm_calls;            // (QA: the target switch's and the camera mask's calls -- the replacements reached)
#ifdef ARCADE_TEST
GAMEFN(float, func_8012EA74, 0x8012EA74u, (u32 a, u32 b));   // distance_xz between two body points
static inline s32 gp_slots(void) { s32 n; __asm__ volatile("move %0, $gp" : "=r"(n)); return n; }   // (the match's count: as the rewrite reads it)
static int rt_skip(u32 self, int i) {
    if (!tm.live) return 0;
    int me = RDS16(self + 0x9E);
    if (me < 0 || me >= tm.slots || i >= tm.slots) return 0;
    if (tm.team[i] == 0xFF || tm.team[me] == 0xFF) return 0;
    return tm.team[i] == tm.team[me] || tm.state[i] == MS_ELIMINATED;
}
s32 teams_retarget(u32 self, u32 flags) {
    dbg_rt_calls++;
    struct { s32 slot; float d; } e[NM_SLOTS_CAP], t;
    s32 n = gp_slots(), k = 0, i, j;
    if (!(flags & 1)) return 0;
    if (n > NM_SLOTS_CAP) n = NM_SLOTS_CAP;
    for (i = 0; i < n; i++) e[i].slot = -1;
    for (i = 0; i < n; i++)
        if (RDS16(rec(i) + 0xA0) != -1 && i != RDS16(self + 0x9E) && !rt_skip(self, i)) {
            e[k].slot = i; e[k].d = func_8012EA74(self + 0x120, rec(i) + 0x120); k++;
        }
    for (i = 0; i < k - 1; i++)
        for (j = i + 1; j < k; j++)
            if (e[j].d < e[i].d) { t = e[i]; e[i] = e[j]; e[j] = t; }
    if (n > 4) {
        s32 cur = RDS32(self + 0x8), at = -1;
        for (i = 0; i < k; i++) if (e[i].slot == cur) at = i;
        for (j = 1; j <= k; j++) {
            i = (at + j) % k;
            if (at < 0) i = j - 1;
            if (e[i].slot == RDS32(self + 0xC) || e[i].slot == cur) continue;
            RDS32(self + 0x8) = e[i].slot;
            return 1;
        }
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (e[i].slot == RDS32(self + 0xC)) e[i].slot = -1;
        if (e[i].slot == RDS32(self + 0x8)) e[i].slot = -1;
    }
    for (i = 0; i < n; i++)
        if (e[i].slot != -1) { RDS32(self + 0x8) = e[i].slot; return 1; }
    return 0;
}
#endif
// (auditfix 2026-12-03: slots_in_play_mask func_800EE594 moved native into exe src/main/native/native_teams.cpp;
//  eliminated mask pushed via plat_teams_elim_mask above. dbg_pm_calls stays 0.)

// ---- the Superstar Select's match panel: every member of both teams (survivor round 6) ----------------------------------
// (rc2) The select menu must show the whole team being picked: it stopped at 4, so the picks
// weren't clear; each team member's icon and the opponents' icons must show. The panel's boxes are drawn
// each frame by draw_match_mode_panel (ovl_c func_80114FBC; its mod copy has the photo numbers): box i is pick i (0x800A95A0
// + 12 i) -- a picked man's photo and short name, the pick being made now highlighted (picks_placed 0x800BD948), a pick to
// come its controller's mark -- placed by four tables of { left, top, right, bottom } in the menus' 640 x 480 space
// (frame, photo, name / mark, idle mark), "VS" by the kind, the tag "&"s at fixed places. A tag match: kind 1, 4 boxes
// (team 1 the top row, team 2 the bottom). For a Survivor Series past two a side, its one call (draw_mode_header_panel
// 0x80114C30: gen/patches.py) comes here: the same function, with a box for every man of both teams -- team 1's block over
// "VS", team 2's under it, a row of up to four a block (two rows past four) -- the picks in the select's order (the four,
// then each Select team's men past two), a Random team's men past two its last boxes, their picks empty with the
// computer's mark (drawn after the select). Kind -1 (no "VS" / "&" of the kind's: their places are a pair's); "VS" drawn
// at the kind's own place, the game's picture.
#ifdef ARCADE_TEST
GAMEFN(s32, func_80114294, 0x80114294u, (u32 dl, s32 file, s32 l, s32 t, s32 r, s32 b, s32 a));   // draw_screen_picture
#define SEL_PICKS    0x800A95A0u           // the select's picks: 12 bytes each (u16 Superstar, costume, controller at +3)
#define SEL_VS_RECTS 0x8014A4E4u           // "VS" by kind: { l, t, r, b } s32
#define SVP_X0 330
#define SVP_X1 478
#define SVP_A0 8
#define SVP_VS0 99
#define SVP_VS1 115
#define SVP_B1 200
static int sv_box_rows(int n, int h) {
    int best = 1, bw = 0;
    for (int r = 1; r <= 4 && r <= n; r++) {
        int cols = (n + r - 1) / r, cw = (SVP_X1 - SVP_X0) / cols, ch = h / r;
        int fw = cw - 4; if (fw > (ch - 14) * 3 / 2) fw = (ch - 14) * 3 / 2;
        if (fw > bw) { bw = fw; best = r; }
    }
    return best;
}
static void sv_box_rect(int team, int k, int n, int i) {
    int y0b = team == 0 ? SVP_A0 : SVP_VS1 + 3, y1b = team == 0 ? SVP_VS0 - 3 : SVP_B1, h = y1b - y0b;
    int rows = sv_box_rows(n, h), cols = (n + rows - 1) / rows;
    int r = k / cols, c = k % cols;
    int in_row = r < rows - 1 ? cols : n - cols * (rows - 1);        // (the last row centred)
    int cw = (SVP_X1 - SVP_X0) / cols, ch = h / rows;
    int fw = cw - 4; if (fw > (ch - 14) * 3 / 2) fw = (ch - 14) * 3 / 2;
    int fh = fw * 2 / 3;
    int cx = SVP_X0 + (SVP_X1 - SVP_X0 - in_row * cw) / 2 + c * cw + cw / 2;
    int cy0 = y0b + r * ch + (ch - fh - 12) / 2;                     // (the box and its name strip, centred in the cell)
    int fl = cx - fw / 2, fr = fl + fw, ft, fb;
    if (team == 0) { ft = cy0 + 12; fb = ft + fh; } else { ft = cy0; fb = ft + fh; }
    s32* f = sv_box_frame[i]; f[0] = fl; f[1] = ft; f[2] = fr; f[3] = fb;
    int ix = fw * 7 / 75, iy = fh * 5 / 50;
    s32* p = sv_box_photo[i]; p[0] = fl + ix; p[1] = ft + iy; p[2] = fr - ix; p[3] = fb - iy;
    int mx = fw / 5;
    s32* m = sv_box_mark[i];
    m[0] = fl + mx; m[2] = fr - mx;
    if (team == 0) { m[1] = ft - 12; m[3] = ft + 4; } else { m[1] = fb - 2; m[3] = fb + 14; }
    s32* d = sv_box_idle[i]; d[0] = fl + fw / 5; d[2] = fr - fw / 5; d[1] = ft + fh * 17 / 50; d[3] = ft + fh * 33 / 50;
}
void sv_panel_args(u32 area) {
    s32 kind = RDS32(area + 8), count = RDS32(area + 0xC);
    int n = eff_size();
    dbg_sv_panel_calls++;
    dbg_sv_panel_last = (u32)(kind & 0xF) | (u32)(count & 0xF) << 4 | (u32)(sv_armed & 1) << 8 | (u32)(n & 0xF) << 12;
    int mask = eff_pick(), e = n - 2, i = 0;
    if (!sv_armed || kind != 1 || count != 4 || (n <= 2 && !mask)) return;
    int wanted = 4 + e * ((mask & 1) + ((mask >> 1) & 1));
    if (sel_live() && sel_on != 2) {
        // (svfix: the select in team order -- pick j is the j-th man of the Select teams, team 1's then team 2's; then the
        //  Random teams' boxes, never picked: the computer's mark)
        wanted = sel_teams() * n;
        for (int j = 0; j < 2 * n; j++) { int k, t = sel_tk(j, &k); sv_box_rect(t, k, n, i++); }
    } else {
        for (int k = 0; k < 2; k++) sv_box_rect(0, k, n, i++);      // (the four, in the tag select's order)
        for (int k = 0; k < 2; k++) sv_box_rect(1, k, n, i++);
        for (int t = 0; t < 2; t++) if (mask >> t & 1) for (int k = 2; k < n; k++) sv_box_rect(t, k, n, i++);   // (each Select team's)
        for (int t = 0; t < 2; t++) if (!(mask >> t & 1)) for (int k = 2; k < n; k++) sv_box_rect(t, k, n, i++); // (a Random team's)
        if (sel_on == 2) wanted = 2 * n;                            // (the game's order: every man picked or drawn)
    }
    // (picks not made yet show no man: a pick past the four keeps whatever an earlier select left there until it is made --
    //  the game clears its own four; a Random team's boxes are never picked: the computer's mark)
    int placed = RDS32(0x800BD948u);                                // (picks_placed)
    if (sel_on == 2) placed = i;                                    // (svfix: the game's order -- every man is there, none to clear)
    for (int j = placed > 4 ? placed : 4; j < i && j < 16; j++) RD16(SEL_PICKS + 12u * (u32)j) = 0xFFFF;
    for (int j = wanted; j < i && j < 16; j++) RD8(SEL_PICKS + 12u * (u32)j + 3u) = 0;
    // "VS", the game's picture, between the blocks (kind -1: none of the kind's own -- its "&"s are a pair's places)
    {   // (its size the tag kind's, between the two blocks)
        s32 w = RDS32(SEL_VS_RECTS + 0x18u) - RDS32(SEL_VS_RECTS + 0x10u), cx = (SVP_X0 + SVP_X1) / 2;
        func_80114294(RD32(area + 0), 0x459E, cx - w / 2, SVP_VS0, cx - w / 2 + w, SVP_VS1, 0xFF);
    }
    RDS32(area + 8) = -1; RDS32(area + 0xC) = i;
    RD32(area + 0x10) = (u32)sv_box_frame; RD32(area + 0x14) = (u32)sv_box_photo; RD32(area + 0x18) = (u32)sv_box_mark; RD32(area + 0x1C) = (u32)sv_box_idle;
    dbg_sv_boxes = (u32)i | ((dbg_sv_boxes >> 8) + 1u) << 8;
}
#endif

// ---- whom a man's moves can reach: a team's own men (survivor round 7) ----------------------------------------------------
// (rc2 / rc8) Players can't focus on their own team members, as in tag matches. Two of
// the game's own rules point a man at another: a strike that lands turns the man struck to the striker (apply_strike_to_
// target: "unless the striker's partner, +0x0C, is the man struck"), and a grab sets both men's targets (pick_grab_outcome).
// Who a strike or a grab can reach is one list, build_action_target_list (func_80120D98, ovl_e) through the six-man engine's
// rw_tl_call: every other man present, but for a grab (kind 0) never the grabber's partner (+0x0C). In a stock tag match
// the partner is the whole side, so a man never grabs his partner and his partner's strikes never turn him. A team of up
// to eight has one +0x0C (ONE PARTNER, above), so a teammate who came into the ring could grab or strike the legal man and
// turn him to himself -- b26 / b27: the player's man pointed at a teammate at 0:11 and 0:33 without a press. Here the
// list is built the game's way (rw_tl_call's own -1s past entry 11, then func_80120D98) and then, in a team match, the
// partner rule taken per side: a grab reaches nobody of his own team; a strike nobody of it but his own partner (+0x0C:
// the stock tag match's one teammate a strike can reach, whose hits the game never turns a man to). Every other match: the
// list as the game made it.
u32 dbg_tl_calls, dbg_tl_dropped, dbg_tl_partner;   // (QA: the lists built, the teammates taken off them, strike lists holding his partner)
#ifdef ARCADE_TEST
GAMEFN(void, func_80120D98, 0x80120D98u, (u32 wrestler, s32 arg1, u32 kind, u32 list));   // build_action_target_list
void teams_target_list(u32 w, s32 arg1, u32 kind, u32 list) {
    s32 n = gp_slots();
    if (n >= 12) for (s32 i = 11; i < n && i < 64; i++) RDS32(list + 4u * (u32)i) = -1;   // (rw_tl_call's own: the list's end past 11)
    func_80120D98(w, arg1, kind, list);
    dbg_tl_calls++;
    if (kind != 0) {                                                 // (QA: a strike's list with the striker's partner in it, as built)
        s32 pt = RDS32(w + T_PARTNER), me0 = RDS16(w + 0x9E);
        if (pt >= 0 && pt != me0) for (int i = 0; i < 32; i++) { s32 s = RDS32(list + 4u * (u32)i); if (s == -1) break; if (s == pt) { dbg_tl_partner++; break; } }
    }
    if (!tm.live) return;
    int me = RDS16(w + 0x9E);
    if (me < 0 || me >= tm.slots || tm.team[me] == 0xFF) return;
    s32 partner = RDS32(w + T_PARTNER);
    int lim = n > 11 ? n : 11, o = 0, len = 0;
    for (; len < lim && len < 64; len++) {
        s32 s = RDS32(list + 4u * (u32)len);
        if (s == -1) break;
        int drop = s >= 0 && s < tm.slots && s != me && tm.team[s] == tm.team[me] && (kind == 0 || s != partner);
        if (drop) { dbg_tl_dropped++; continue; }
        RDS32(list + 4u * (u32)o) = s; o++;
    }
    for (int i = o; i < len; i++) RDS32(list + 4u * (u32)i) = -1;   // (the list closed up: its end where the kept ones stop)
}
#endif

// ==== QA (apronaudit, 2026-11-27): the men on the apron and the ropes -- in any tag match, a stock 2v2 too ===============
// The question: with up to seven waiting men a side along the apron, what do rope runs and Irish whips do to them? Only
// read here, nothing of the match written (the drivers below press a PLAYER's buttons, as the QA drivers above do). The
// game's log "apron:" lines: each rebound (state 4) and the nearest waiting man on the apron; each waiting man off the
// apron and why (his +0x00, the man whose blow or rebound reached him, and +0x74, how: knock_men_off_apron writes 0x80800);
// his way back (146, the out-of-place walk; back on the apron where, how far from where he stood); each act of a waiting
// man on the apron (a state not standing / waiting) and each blow landed by one; the tags and where; men on the apron
// standing on each other; a man 30 s in one state. A summary every 30 s. QA lj_s .. lj_x (apron_audit_qa).
#ifdef ARCADE_TEST
int qa_apron;                            // (logic.c: plat_config "qa_apron": 1 the measure; + 2 the players' legal men driven)
#define AA_N NM_SLOTS_CAP
static struct {
    int live, n; u32 steps, flash;
    s32 st[AA_N], area[AA_N], link[AA_N], plan[AA_N], st_t[AA_N]; u8 legal[AA_N], spot[AA_N], drift[AA_N], stuck[AA_N], f2[AA_N];
    float sx[AA_N], sz[AA_N]; u32 off_t[AA_N]; u16 ov[AA_N];
    s32 leg[2]; int logs;
    u32 reb, reb_near_own, reb_near_other, reb_far, whips, knock_reb_own, knock_reb_other, knock_other, to_ring, to_floor,
        back_on, back_far, walks146, told_back, tags, tags_far, acts_other, acts_own, hits_other, hits_own, ov_steps, ov_pairs,
        ov_max, drift_eps, stuck_n, wait_ring_steps, wait_floor_steps, p_whips, p_runs, touch_own, touch_other, touch_whipped, dodges, dodge_near, knock_in9,
        settle_n, settle_near, settle_sum, pflips[2];
    u32 settle_at[AA_N]; s32 last_p[2], last_l[2];
    s32 touch[AA_N];
} aa;
static int aa_team(int s) { return (s >> 1) & 1; }
static int aa_waiting(int s) {
    if (!present(s) || (RD16(rec(s) + T_RESULT) & 1u) || (RD8(rec(s) + T_ROLE) & 0x10u)) return 0;
    if (tm.live && s < tm.slots && tm.state[s] != MS_WAITING) return 0;
    return 1;
}
static float aa_d(float ax, float az, float bx, float bz) { float dx = ax - bx, dz = az - bz; return sqrt_f(dx * dx + dz * dz); }
static void aa_t(void) { removal_s("apron: t "); removal_num((s32)(aa.steps / T_SECOND)); removal_s(" "); }
static void aa_pos(int s) { removal_num((s32)wx(s)); removal_s(","); removal_num((s32)wz(s)); }
static void aa_summary(const char* why) {
    removal_s("apron: SUM "); removal_s(why); removal_s(" t "); removal_num((s32)(aa.steps / T_SECOND));
    removal_s(" | rebounds "); removal_num((s32)aa.reb); removal_s(" (within 66 of a waiting man: own "); removal_num((s32)aa.reb_near_own);
    removal_s(" other "); removal_num((s32)aa.reb_near_other); removal_s("; none near "); removal_num((s32)aa.reb_far);
    removal_s(") whips "); removal_num((s32)aa.whips); removal_say();
    removal_s("apron: SUM2 off the apron: rebound own "); removal_num((s32)aa.knock_reb_own);
    removal_s(" other "); removal_num((s32)aa.knock_reb_other); removal_s(", other causes "); removal_num((s32)aa.knock_other);
    removal_s(" (to floor "); removal_num((s32)aa.to_floor); removal_s(", into ring "); removal_num((s32)aa.to_ring);
    removal_s(") | back on "); removal_num((s32)aa.back_on); removal_s(" (40+ from his place "); removal_num((s32)aa.back_far);
    removal_s(") walks 146 "); removal_num((s32)aa.walks146); removal_s(" told back "); removal_num((s32)aa.told_back);
    removal_s(" | tags "); removal_num((s32)aa.tags); removal_s(" (60+ from the corner spot "); removal_num((s32)aa.tags_far);
    removal_s(")"); removal_say();
    removal_s("apron: SUM3 waiting men's acts at other side "); removal_num((s32)aa.acts_other); removal_s(" own "); removal_num((s32)aa.acts_own);
    removal_s(", blows landed by waiting men on other side "); removal_num((s32)aa.hits_other); removal_s(" own "); removal_num((s32)aa.hits_own);
    removal_s(" | apron overlaps: steps "); removal_num((s32)aa.ov_steps); removal_s(" pairs "); removal_num((s32)aa.ov_pairs);
    removal_s(" max at once "); removal_num((s32)aa.ov_max); removal_s(" | drifts "); removal_num((s32)aa.drift_eps);
    removal_say();
    removal_s("apron: SUM4 stuck "); removal_num((s32)aa.stuck_n); removal_s(" | waiting-man steps in ring "); removal_num((s32)aa.wait_ring_steps);
    removal_s(" on floor "); removal_num((s32)aa.wait_floor_steps); removal_s(" | driven whips "); removal_num((s32)aa.p_whips);
    removal_s(" runs "); removal_num((s32)aa.p_runs); removal_s(" | runner touched a waiting man on the apron: own "); removal_num((s32)aa.touch_own);
    removal_s(" other "); removal_num((s32)aa.touch_other); removal_s(" (whipped "); removal_num((s32)aa.touch_whipped); removal_s(") | dodges (st 9) "); removal_num((s32)aa.dodges);
    removal_s(" with a runner within 160 "); removal_num((s32)aa.dodge_near); removal_s(", off the apron from st 9 "); removal_num((s32)aa.knock_in9); removal_say();
    removal_s("apron: SUM5 settled 15 s after back on: "); removal_num((s32)aa.settle_n); removal_s(" (within 25 of his place "); removal_num((s32)aa.settle_near);
    removal_s(", mean d "); removal_num(aa.settle_n ? (s32)(aa.settle_sum / aa.settle_n) : -1); removal_s(") | partner changes, legal man the same: team 0 "); removal_num((s32)aa.pflips[0]);
    removal_s(" team 1 "); removal_num((s32)aa.pflips[1]); { extern u32 dbg_rb_calls, dbg_rb_spared, dbg_home_legs, dbg_home_done, dbg_home_gaveup, dbg_home_swaps;
    removal_s(" | fix hooks: rebound steps "); removal_num((s32)dbg_rb_calls); removal_s(" teammates spared "); removal_num((s32)dbg_rb_spared);
    removal_say(); removal_s("apron: SUM6");
    { extern u32 dbg_ho_steps, dbg_ho_kept; removal_s(" hand-over steps "); removal_num((s32)dbg_ho_steps); removal_s(" pairs kept "); removal_num((s32)dbg_ho_kept); }
    removal_s(" | home legs "); removal_num((s32)dbg_home_legs); removal_s(" swaps "); removal_num((s32)dbg_home_swaps); removal_s(" there "); removal_num((s32)dbg_home_done); removal_s(" gave up "); removal_num((s32)dbg_home_gaveup); }
    removal_say();
}
static int aa_quiet(s32 st) {   // (a waiting man's own states on the apron that are not an act at anyone)
    return st == 1 || st == 2 || st == 9 || st == 27 || st == 48 || st == 149 || st == 147 || st == 148 || st == 10 || st == 146 ||
           st == 110 || st == 111 || st == 112 || st == 45 || st == 53 || st == 49 || st == 50 || st == 57 || st == 5 || st == 23 || st == 150 || st == 164;
}
void apron_audit_cpu(s32 s) {   // (hooks_recomp.c arcade_on_cpu_done: the plan the computer player gave slot s, for the log)
    if (!qa_apron || s < 0 || s >= AA_N) return;
    u32 ai = RD32(T_AI_CURRENT);
    if (ai >= 0x80000000u && ai < 0x80800000u) aa.plan[s] = RDS32(ai + AI_PLAN);
}
static void aa_start(int n) {
    aa.live = 1; aa.steps = 0; aa.flash = 0; aa.logs = 0;
    aa.reb = aa.reb_near_own = aa.reb_near_other = aa.reb_far = aa.whips = aa.knock_reb_own = aa.knock_reb_other = aa.knock_other = 0;
    aa.to_ring = aa.to_floor = aa.back_on = aa.back_far = aa.walks146 = aa.told_back = aa.tags = aa.tags_far = 0;
    aa.acts_other = aa.acts_own = aa.hits_other = aa.hits_own = aa.ov_steps = aa.ov_pairs = aa.ov_max = aa.drift_eps = 0;
    aa.stuck_n = aa.wait_ring_steps = aa.wait_floor_steps = aa.p_whips = aa.p_runs = aa.touch_own = aa.touch_other = aa.touch_whipped = aa.dodges = aa.dodge_near = aa.knock_in9 = 0;
    aa.settle_n = aa.settle_near = aa.settle_sum = aa.pflips[0] = aa.pflips[1] = 0; aa.last_p[0] = aa.last_p[1] = aa.last_l[0] = aa.last_l[1] = -1;
    for (int s = 0; s < AA_N; s++) {
        int p = s < n && present(s);
        aa.plan[s] = -1;
        aa.st[s] = p ? RDS32(rec(s) + T_STATE) : -1; aa.area[s] = p ? (RD16(rec(s) + T_AREA) & 7) : 0;
        aa.link[s] = p ? RDS32(rec(s) + T_STRUCK_BY) : -1; aa.legal[s] = p ? (RD8(rec(s) + T_ROLE) & 0x10u) != 0 : 0;
        aa.spot[s] = 0; aa.drift[s] = 0; aa.stuck[s] = 0; aa.st_t[s] = 0; aa.off_t[s] = 0; aa.ov[s] = 0; aa.f2[s] = 0; aa.touch[s] = -1; aa.settle_at[s] = 0;
    }
    aa.leg[0] = aa.leg[1] = -1;
    for (int s = 0; s < n; s++) if (present(s) && aa.legal[s]) aa.leg[aa_team(s)] = s;
    removal_s("apron: the measure is on: "); removal_num(n); removal_s(" slots, tag spots ");
    for (int i = 0; i < 4; i++) { removal_num(RDS16(T_TAG_SPOTS + 4u * (u32)i)); removal_s(","); removal_num(RDS16(T_TAG_SPOTS + 4u * (u32)i + 2u)); removal_s(" "); }
    removal_say();
}
static void aa_man(int s, int n) {
    u32 r = rec(s);
    s32 st = RDS32(r + T_STATE), area = RD16(r + T_AREA) & 7, link = RDS32(r + T_STRUCK_BY);
    int wait = aa_waiting(s), t = aa_team(s);
    u8 f2 = RD8(r + T_TAG_FLAGS);
    // 15 s after he came back on the apron: how far from his place (his place in the line, home_k; else where he first stood)
    if (aa.settle_at[s] && aa.steps >= aa.settle_at[s]) {
        aa.settle_at[s] = 0;
        if (wait && area == 2) {
            float hx = aa.sx[s], hz = aa.sz[s];
            if (tm.live && home_k[s] >= 0) teams_home_target(tm.team[s], home_k[s], &hx, &hz);
            float d = aa_d(wx(s), wz(s), hx, hz);
            aa.settle_n++; aa.settle_sum += (u32)d; if (d < 25.0f) aa.settle_near++;
            if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("settled slot "); removal_num(s); removal_s(" at "); aa_pos(s); removal_s(" his place "); removal_num((s32)hx); removal_s(","); removal_num((s32)hz);
                removal_s(" d "); removal_num((s32)d); removal_say(); }
        }
    }
    // the waiting man's place on the apron: where he first stands there waiting
    if (wait && area == 2 && st == 1 && !aa.spot[s]) { aa.spot[s] = 1; aa.sx[s] = wx(s); aa.sz[s] = wz(s); }
    if (!wait && aa.legal[s]) aa.spot[s] = 0;
    // a rebound off the ropes (state 4): the nearest waiting man on the apron
    if (st == 4 && aa.st[s] != 4) {
        aa.reb++;
        int best = -1; float bd = 1e9f;
        for (int w = 0; w < n; w++) {
            if (w == s || !aa_waiting(w) || (RD16(rec(w) + T_AREA) & 7) != 2) continue;
            float d = dist2(s, w); if (d < bd) { bd = d; best = w; }
        }
        if (best >= 0 && bd <= 66.0f) { if (aa_team(best) == t) aa.reb_near_own++; else aa.reb_near_other++; } else aa.reb_far++;
        if (aa.logs < 2000) { aa.logs++; aa_t(); removal_s("rebound slot "); removal_num(s); removal_s(" team "); removal_num(t); removal_s(" at "); aa_pos(s);
            removal_s(" side "); removal_num(RDS16(r + 0xCC)); removal_s(" prev st "); removal_num(aa.st[s]);
            if (best >= 0) { removal_s(" nearest waiting slot "); removal_num(best); removal_s(aa_team(best) == t ? " (own)" : " (other)"); removal_s(" d "); removal_num((s32)bd); }
            removal_say(); }
    }
    if (st == 11 && aa.st[s] != 11) aa.whips++;
    // a waiting man's apron back-away (R on the apron: state 9, file 0x2E64 -- the CPU's plan 7 holds R): how often, and
    // whether a runner was coming (a man running, state 3 or 4, within 160)
    if (wait && area == 2 && st == 9 && aa.st[s] != 9) {
        aa.dodges++;
        int near = -1; float nd = 1e9f;
        for (int o = 0; o < n; o++) { if (o == s || !present(o)) continue; s32 os = RDS32(rec(o) + T_STATE); if (os != 3 && os != 4) continue; float d = dist2(s, o); if (d < nd) { nd = d; near = o; } }
        if (near >= 0 && nd < 160.0f) aa.dodge_near++;
        if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("DODGE slot "); removal_num(s); removal_s(" team "); removal_num(t); removal_s(" at "); aa_pos(s); removal_s(" plan "); removal_num(aa.plan[s]);
            if (near >= 0) { removal_s(" runner "); removal_num(near); removal_s(aa_team(near) == t ? " (own" : " (other"); removal_s(", st "); removal_num(RDS32(rec(near) + T_STATE)); removal_s(") d "); removal_num((s32)nd); }
            removal_say(); }
    }
    // a runner touching a waiting man on the apron (resolve_running_contact keeps what the run touched at +0x68)
    {
        s32 tc = (st == 3 || st == 4 || st == 5) ? RDS32(r + 0x68) : -1;
        if (tc != aa.touch[s] && tc >= 0 && tc < n && tc != s && present(tc) && aa_waiting(tc) && (RD16(rec(tc) + T_AREA) & 7) == 2) {
            int whipped = (RD16(r + 0x86) & 0x20) != 0;
            if (aa_team(tc) == t) aa.touch_own++; else aa.touch_other++;
            if (whipped) aa.touch_whipped++;
            aa.flash = 30;
            if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("TOUCH runner slot "); removal_num(s); removal_s(whipped ? " (whipped)" : ""); removal_s(" st "); removal_num(st);
                removal_s(" at "); aa_pos(s); removal_s(" touched waiting slot "); removal_num(tc); removal_s(aa_team(tc) == t ? " (own)" : " (other)"); removal_s(" at "); aa_pos(tc);
                removal_s(" st "); removal_num(RDS32(rec(tc) + T_STATE)); removal_say(); }
        }
        aa.touch[s] = tc;
    }
    // a waiting man off the apron, and why
    if (wait && aa.area[s] == 2 && area != 2) {
        s32 hf = RDS32(r + 0x74); int by = link;
        int byok = by >= 0 && by < n && present(by);
        if (area & 1) aa.to_ring++; else aa.to_floor++;
        int reb = (st == 112 || aa.st[s] == 112) && (hf & 0x800) && byok;
        if (reb) { if (aa_team(by) == t) aa.knock_reb_own++; else aa.knock_reb_other++; } else aa.knock_other++;
        if (aa.st[s] == 9) aa.knock_in9++;
        aa.off_t[s] = aa.steps; aa.flash = 30;
        if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("OFF apron slot "); removal_num(s); removal_s(" team "); removal_num(t); removal_s(" from "); aa_pos(s);
            removal_s(" area "); removal_num(area); removal_s(" st "); removal_num(st); removal_s(" was "); removal_num(aa.st[s]); removal_s(" hit "); removal_num(hf);
            removal_s(" by "); removal_num(by); if (byok) { removal_s(aa_team(by) == t ? " (own, st " : " (other, st "); removal_num(RDS32(rec(by) + T_STATE)); removal_s(")"); }
            if (reb) removal_s(" REBOUND KNOCK-OFF");
            removal_say(); }
    }
    // ... and back on it
    if (wait && aa.area[s] != 2 && area == 2) {
        aa.back_on++;
        float d = aa.spot[s] ? aa_d(wx(s), wz(s), aa.sx[s], aa.sz[s]) : 0.0f;
        if (d >= 40.0f) aa.back_far++;
        aa.settle_at[s] = aa.steps + 15u * T_SECOND;
        if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("back on apron slot "); removal_num(s); removal_s(" at "); aa_pos(s); removal_s(" st "); removal_num(st);
            removal_s(" his place "); removal_num((s32)aa.sx[s]); removal_s(","); removal_num((s32)aa.sz[s]); removal_s(" d "); removal_num((s32)d);
            removal_s(" after "); removal_num((s32)((aa.steps - aa.off_t[s]) / T_SECOND)); removal_s(" s"); removal_say(); }
    }
    if (wait && (area & 1)) aa.wait_ring_steps++;
    if (wait && (area & 4)) aa.wait_floor_steps++;
    // the out-of-place walk (146) and the tag rule's "go back" (+0xF2 bit 1)
    if (st == 146 && aa.st[s] != 146) {
        aa.walks146++;
        if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("146 slot "); removal_num(s); removal_s(" from "); aa_pos(s); removal_s(" area "); removal_num(area); removal_say(); }
    }
    if ((f2 & 2) && !(aa.f2[s] & 2)) aa.told_back++;
    aa.f2[s] = f2;
    // a waiting man acting on the apron (a state not his standing / waiting / being hit)
    if (wait && area == 2 && st != aa.st[s] && !aa_quiet(st)) {
        s32 tg = RDS32(r + T_TARGET); int tok = tg >= 0 && tg < n && present(tg);
        if (tok && aa_team(tg) != t) aa.acts_other++; else aa.acts_own++;
        aa.flash = 30;
        if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("ACT waiting slot "); removal_num(s); removal_s(" team "); removal_num(t); removal_s(" at "); aa_pos(s);
            removal_s(" st "); removal_num(st); removal_s(" plan "); removal_num(aa.plan[s]); removal_s(" target "); removal_num(tg);
            if (tok) { removal_s(aa_team(tg) == t ? " (own" : " (other"); removal_s(", st "); removal_num(RDS32(rec(tg) + T_STATE)); removal_s(", area "); removal_num(RD16(rec(tg) + T_AREA) & 7); removal_s(")"); }
            removal_say(); }
    }
    // a blow landed by a waiting man (his +0x00: the man whose blow last landed on him)
    if (link != aa.link[s] && link >= 0 && link < n && link != s && aa_waiting(link)) {
        if (aa_team(link) != t) aa.hits_other++; else aa.hits_own++;
        aa.flash = 30;
        if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("HIT by waiting slot "); removal_num(link); removal_s(" (area "); removal_num(RD16(rec(link) + T_AREA) & 7);
            removal_s(", st "); removal_num(RDS32(rec(link) + T_STATE)); removal_s(") on slot "); removal_num(s); removal_s(aa_team(link) == t ? " (own team)" : " (other team)");
            removal_s(" st "); removal_num(st); removal_s(" at "); aa_pos(s); removal_s(" hit "); removal_num(RDS32(r + 0x74)); removal_say(); }
    }
    // a waiting man pushed or walked away from his place on the apron
    if (wait && area == 2 && aa.spot[s]) {
        float d = aa_d(wx(s), wz(s), aa.sx[s], aa.sz[s]);
        if (d > 40.0f && !aa.drift[s]) {
            aa.drift[s] = 1; aa.drift_eps++;
            if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("drift slot "); removal_num(s); removal_s(" from "); removal_num((s32)aa.sx[s]); removal_s(","); removal_num((s32)aa.sz[s]);
                removal_s(" to "); aa_pos(s); removal_s(" st "); removal_num(st); removal_s(" plan "); removal_num(aa.plan[s]); removal_say(); }
        } else if (d < 15.0f) aa.drift[s] = 0;
    }
    // a man in one state 30 s (not standing or running)
    if (st != aa.st[s]) { aa.st_t[s] = 0; aa.stuck[s] = 0; }
    else if (st > 3 && !aa.stuck[s] && ++aa.st_t[s] >= 30 * T_SECOND) {
        aa.stuck[s] = 1; aa.stuck_n++;
        aa_t(); removal_s("STUCK slot "); removal_num(s); removal_s(" in state "); removal_num(st); removal_s(" 30 s at "); aa_pos(s); removal_s(" area "); removal_num(area);
        removal_s(wait ? " (waiting)" : " (legal)"); removal_say();
    }
    aa.st[s] = st; aa.area[s] = area; aa.link[s] = link;
}
void apron_audit_step(void) {   // (logic.c arcade_match_step: after every step of the match)
    if (!qa_apron) return;
    u16 mf = RD16(T_MATCH_FRAMES);
    if (mf == 0xFFFF || !(RD32(NM_MATCH_FLAGS) & 0x2000u)) { if (aa.live) { aa_summary("END"); aa.live = 0; } return; }
    int n = tm.live ? tm.slots : 4;
    if (!aa.live) aa_start(n);
    aa.n = n; aa.steps++;
    if (aa.flash) aa.flash--;
    for (int s = 0; s < n; s++) if (present(s)) aa_man(s, n);
    // the tags: the legal bit moved within a team
    for (int t = 0; t < 2; t++) {
        int L = -1, k = 0;
        for (int s = 0; s < n; s++) if (present(s) && aa_team(s) == t && (RD8(rec(s) + T_ROLE) & 0x10u) && !(RD16(rec(s) + T_RESULT) & 1u)) { L = s; k++; }
        if (k == 1 && L != aa.leg[t] && aa.leg[t] >= 0) {
            int old = aa.leg[t];
            float cx = (float)RDS16(T_TAG_SPOTS + 4u * (u32)(t * 2 + 1)), cz = (float)RDS16(T_TAG_SPOTS + 4u * (u32)(t * 2 + 1) + 2u);
            float d = aa.spot[L] ? aa_d(aa.sx[L], aa.sz[L], cx, cz) : aa_d(wx(L), wz(L), cx, cz);
            aa.tags++; if (d >= 60.0f) aa.tags_far++;
            aa_t(); removal_s("TAG team "); removal_num(t); removal_s(": slot "); removal_num(old); removal_s(" at "); aa_pos(old); removal_s(" -> slot "); removal_num(L);
            removal_s(" at "); aa_pos(L); removal_s(" (his place "); removal_num((s32)aa.sx[L]); removal_s(","); removal_num((s32)aa.sz[L]); removal_s(", "); removal_num((s32)d);
            removal_s(" from the tag spot) st "); removal_num(RDS32(rec(L) + T_STATE)); removal_say();
        }
        if (k == 1) aa.leg[t] = L;
    }
    for (int s = 0; s < n; s++) if (present(s)) aa.legal[s] = (RD8(rec(s) + T_ROLE) & 0x10u) != 0;
    // waiting men on the apron standing on each other (bodies 28 apart or less)
    u32 pairs = 0;
    for (int i = 0; i < n; i++) {
        if (!aa_waiting(i) || (RD16(rec(i) + T_AREA) & 7) != 2) { aa.ov[i] = 0; continue; }
        for (int j = i + 1; j < n; j++) {
            u16 bit = (u16)(1u << j);
            int on = aa_waiting(j) && (RD16(rec(j) + T_AREA) & 7) == 2 && dist2(i, j) <= 28.0f;
            if (on) {
                pairs++;
                if (!(aa.ov[i] & bit)) {
                    aa.ov_pairs++; aa.flash = 30;
                    if (aa.logs < 6000) { aa.logs++; aa_t(); removal_s("OVERLAP slots "); removal_num(i); removal_s(" & "); removal_num(j); removal_s(" at "); aa_pos(i); removal_s(" / "); aa_pos(j);
                        removal_s(" st "); removal_num(RDS32(rec(i) + T_STATE)); removal_s(" / "); removal_num(RDS32(rec(j) + T_STATE)); removal_say(); }
                }
                aa.ov[i] |= bit;
            } else aa.ov[i] &= (u16)~bit;
        }
    }
    if (pairs) { aa.ov_steps++; if (pairs > aa.ov_max) aa.ov_max = pairs; }
    // the legal men's tag partners: how often each changes while the legal man stays (a player's: the nearest each second, stock)
    for (int t = 0; t < 2; t++) {
        int L = aa.leg[t]; if (L < 0 || !present(L)) continue;
        s32 p = RDS32(rec(L) + T_PARTNER);
        if (L == aa.last_l[t] && p != aa.last_p[t] && p != L && aa.last_p[t] != L) aa.pflips[t]++;
        aa.last_l[t] = L; aa.last_p[t] = p;
    }
    if (aa.steps % (30 * T_SECOND) == 0) aa_summary("30s");
}
void apron_audit_qa(u32 q) {   // (logic.c qa state, QA_STATE: lj_s .. lj_x)
    if (!qa_apron) return;
    RD32(q + 0x28C) = (aa.reb & 0xFFFFu) | ((aa.knock_reb_own + aa.knock_reb_other + aa.knock_other) & 0xFFFFu) << 16;
    RD32(q + 0x290) = (aa.tags & 0xFFu) | (aa.tags_far & 0xFFu) << 8 | (aa.walks146 & 0xFFu) << 16 | (aa.drift_eps & 0xFFu) << 24;
    RD32(q + 0x294) = (aa.acts_other & 0xFFFFu) | (aa.hits_other & 0xFFFFu) << 16;
    RD32(q + 0x298) = (aa.ov_steps & 0xFFFFu) | (aa.stuck_n & 0xFFFFu) << 16;
    RD32(q + 0x29C) = aa.flash;
    RD32(q + 0x2A0) = (aa.steps & 0xFFFFFFu) | (aa.p_whips & 0xFFu) << 24;
}
// the drivers (qa_apron & 2): a PLAYER's legal man (no computer bit) of team q, pressing as a player would: up to his man
// and a grab (A), then the whip from the grab (the stick toward a side or a corner, C-down); between grabs a rope run (the
// stick toward a side, C-down). The way turns round the four sides and the two tag corners every 8 s. Team q's legal man only.
void apron_audit_pad(u32 pad, int q) {
    if (!(qa_apron & 2) || !aa.live) return;
    u16 mf = RD16(T_MATCH_FRAMES);
    if (mf == 0xFFFF || mf < 120) return;
    int n = aa.n, L = -1, O = -1;
    for (int s = 0; s < n; s++) if (present(s) && (RD8(rec(s) + T_ROLE) & 0x10u) && !(RD16(rec(s) + T_RESULT) & 1u)) { if (aa_team(s) == q) L = s; else O = s; }
    if (L < 0 || cpu(L)) return;
    u32 r = rec(L);
    s32 st = RDS32(r + T_STATE); u16 area = RD16(r + T_AREA);
    static const u16 way[6] = { BTN_DU, BTN_DR, BTN_DD, BTN_DL, BTN_DD | BTN_DL, BTN_DU | BTN_DR };
    u16 dir = way[(mf / 480u) % 6u], b = 0;
    u32 ph = mf % 480u;
    if (st == 81) {                                                   // (his front grab: the whip -- the stick and C-down)
        b = dir; if ((mf % 30u) < 4u) { b |= BTN_CD; if ((mf % 30u) == 0u) aa.p_whips++; }
    } else if (st > 3) {
        b = 0;                                                        // (in a move or down: as the game takes it)
    } else if (!(area & 1u)) {                                        // (outside: back to the ring, C-up at the ropes)
        b = dpad_to(-wx(L), -wz(L)); if ((mf & 15u) < 3u) b |= BTN_CU;
    } else if (ph >= 300u && ph < 312u) {                             // (a rope run toward the side)
        b = dir | BTN_CD; if (ph == 300u) aa.p_runs++;
    } else if (ph >= 312u && ph < 420u) {
        b = 0;                                                        // (let him run)
    } else if (O >= 0 && present(O)) {
        float dx = wx(O) - wx(L), dz = wz(O) - wz(L), d = sqrt_f(dx * dx + dz * dz);
        if (d > 70.0f) b = dpad_to(dx, dz);
        else if ((mf % 40u) < 3u) b = BTN_A;                          // (the grab)
    }
    RD16(pad) |= b;
}

// ==== svfix (2026-11-28, the play test of f374ed3): the player's tag and the waiting men's taunts =====================
// (1) "it seems very hard to tag in a teammate on your Survivor Series team. The default button also controls getting out of
// the ring, and I get out of the ring instead of tagging, even if I'm in front of a partner ... It should work based on who
// you're closest to." The game's tag at the ropes (C-up toward the ropes: try_c_up_at_ropes -> try_corner_tag, else out
// through them, state 110) tags only the man's partner (+0x0C), the one man the team layer pairs him with (ONE PARTNER;
// above three a side kept steady for a player). So C-up beside any other teammate fell through to the way out. Here, after
// each step, a player's legal man in the ring on his feet gets as his partner the NEAREST waiting teammate the game's own
// tag would reach -- on his apron at his team's corner (at_own_tag_corner) and within the tag's reach (bodies_within_range)
// -- that man's partner set to him and the old partner's to himself (ONE PARTNER), so the game's own tag (try_corner_tag,
// set_corner_tag_states, hand_over_legal_man) tags exactly that man. Nobody in reach: the partner as it was. The computer's
// tags are unchanged.
GAMEFN(s32, func_801381E0, 0x801381E0u, (u32 w));          // at_own_tag_corner
GAMEFN(s32, func_801384A0, 0x801384A0u, (u32 a, u32 b));   // bodies_within_range
GAMEFN(void, func_80137FD0, 0x80137FD0u, (u32 w));         // mark_tag_man_apron_bits
// (a man the game's tag can take: the states in which the game marks a waiting man ready at his place -- mark_tag_man_apron_
//  bits, +0xF2 8: standing (1), the apron back-away (9), running on the apron before phase 4 (3), the taunt's phase 1 (27),
//  149 before phase 2; f7: a teammate being hit or held (19, 127) can't be tagged, and the press beside him went out)
#define T_PHASE 0x18u
static int tag_ready(int s) {
    s32 st = RDS32(rec(s) + T_STATE), ph = RDS32(rec(s) + T_PHASE);
    return st == 1 || st == 9 || (st == 3 && ph < 4) || (st == 27 && ph == 1) || (st == 149 && ph < 2);
}
u32 dbg_reach_set, dbg_reach_steps;                         // (QA: partners set by reach | steps a player's legal man had one in reach)
void teams_player_reach(void) {
    if (!tm.live || tm.over) return;
    for (int t = 0; t < 2; t++) {
        int L = tm.legal[t];
        if (L < 0 || !present(L) || cpu(L)) continue;
        if (!(RD16(rec(L) + T_AREA) & 1u) || RDS32(rec(L) + T_STATE) > 3) continue;   // (in the ring, on his feet)
        int best = -1; float bd = 1e9f;
        for (int s = 0; s < tm.slots; s++) {
            if (s == L || tm.team[s] != t || tm.state[s] != MS_WAITING || !present(s)) continue;
            if ((RD16(rec(s) + T_AREA) & 7u) != 2u || !tag_ready(s)) continue;           // (on his apron, waiting at his place)
            if (!func_801381E0(rec(s)) || !func_801384A0(rec(L), rec(s))) continue;      // (the tag's own reach)
            float d = dist2(L, s);
            if (d < bd) { bd = d; best = s; }
        }
        if (best < 0) continue;
        dbg_reach_steps++;
        int old = RDS32(rec(L) + T_PARTNER);
        if (old == best) continue;
        set_partner(L, best); set_partner(best, L);
        if (old >= 0 && old < tm.slots && old != L && tm.state[old] == MS_WAITING) set_partner(old, old);
        // (his ready bits now, as his own state step would set them on the next step: mark_tag_man_apron_bits -- f12's 8-on-8:
        //  a C-up in the step the nearest man changed found the new partner unmarked and went out through the ropes)
        func_80137FD0(rec(best));
        dbg_reach_set++;
        removal_s("teams: the player's tag partner by reach: slot "); removal_num(L); removal_s(" -> slot "); removal_num(best);
        removal_s(" (was "); removal_num(old); removal_s(") at "); removal_num((s32)(tm.steps / T_SECOND)); removal_s(" s"); removal_say();
    }
}

// (2) "in SS matches, the wrestlers on the apron taunt way too much ... with more teammates, it is, because the crowd cheers
// every time they do it. Please minimize taunting in survivor series matches (or any match with wrestlers on the apron more
// than 2 per team)." A computer man on the apron picks his taunt (plan 49, ai_plan_49_50_taunt) on a personality roll each
// time he chooses a plan with his man lying, rising or far (ai_choose_on_apron_in_tag_match: 10 / 5 / 0 in 1000 by the
// personality); a stock tag team has one man there, a Survivor Series team up to seven, so the team taunts up to seven
// times as often. With W waiting men a team (more than two), a waiting man's taunt chosen at his plan choice (the plan-0
// return hook) stands on a 1-in-W roll; otherwise his plan is the one the game's chooser gives when its taunt roll fails --
// its plan table 0x80145484 (ai_pick_plan_from_table). The team's taunts come back to about one man's rate.
GAMEFN(void, func_800FCFA4, 0x800FCFA4u, (u32 table));    // ai_pick_plan_from_table
#define AI_TAG_APRON_TABLE 0x80145484u
#define TAUNT_TEAM_GAP (24 * T_SECOND)                    // (a stock tag match's waiting man: about one taunt in 24 s -- taunt_stock_tag)
static u32 tt_team_last[2];
int qa_sv_taunt_stock;                                      // (QA: 1 leaves the taunts as the game chooses them -- the "before")
u32 dbg_taunt_kept, dbg_taunt_dropped;
static int waiting_count(int t) { int w = 0; for (int s = 0; s < tm.slots; s++) if (tm.team[s] == t && tm.state[s] == MS_WAITING && present(s)) w++; return w; }
void teams_taunt_choice(s32 s) {
    if (!tm.live || tm.over || s < 0 || s >= tm.slots || tm.team[s] == 0xFF || tm.state[s] != MS_WAITING || !cpu(s)) return;
    u32 ai = RD32(T_AI_CURRENT);
    if (!GAME_PTR(ai) || RD32(AI_WRESTLER_NOW) != rec(s) || (RD8(ai + AI_FLAGS) & 3u) != 1u) return;
    s32 plan = RDS32(ai + AI_PLAN);
    if (plan != 49 && plan != 50) return;
    int w = waiting_count(tm.team[s]), tt = tm.team[s];
    if (w <= 2 || qa_sv_taunt_stock) { dbg_taunt_kept++; return; }
    // (f10: a 1-in-W roll took a 4-on-4's taunts from 14.9 to 8.0 a minute only -- a plan given in its place is short and the
    //  next choice rolls again. So the team's own clock: a taunt stands when the team's last one began TAUNT_TEAM_GAP or more
    //  ago -- about the rate of the one waiting man of a stock tag team -- else the chooser's own other plan)
    if (tm.steps < tt_team_last[tt] || tm.steps - tt_team_last[tt] >= TAUNT_TEAM_GAP || !tt_team_last[tt]) {
        tt_team_last[tt] = tm.steps ? tm.steps : 1; dbg_taunt_kept++; return;
    }
    func_800FCFA4(AI_TAG_APRON_TABLE);
    dbg_taunt_dropped++;
}

// (QA, any tag match) the men outside the legal pair who start a taunt (states 27 / 28) and the CPU's plan then: a count a
// team, a summary in the game's log each minute ("taunts:") -- stock 2v2 and Survivor Series alike
static u8 tt_prev[NM_SLOTS_CAP]; static s16 tt_plan[NM_SLOTS_CAP];
static u32 tt_count[2], tt_steps, tt_by_plan[4];   // (plan 49 / 50 / other)
void teams_taunt_note(s32 s) {                  // (arcade_on_cpu_done: his plan this step)
    u32 ai = RD32(T_AI_CURRENT);
    if (s >= 0 && s < NM_SLOTS_CAP && GAME_PTR(ai)) tt_plan[s] = (s16)RDS32(ai + AI_PLAN);
}
static void tt_say(const char* head) {
    removal_s("taunts: "); removal_s(head); removal_num((s32)(tt_steps / T_SECOND)); removal_s(" s: team 0 "); removal_num((s32)tt_count[0]);
    removal_s(" team 1 "); removal_num((s32)tt_count[1]); removal_s("; plans 49 "); removal_num((s32)tt_by_plan[0]);
    removal_s(" 50 "); removal_num((s32)tt_by_plan[1]); removal_s(" other "); removal_num((s32)tt_by_plan[2]);
    removal_s("; kept "); removal_num((s32)dbg_taunt_kept); removal_s(" dropped "); removal_num((s32)dbg_taunt_dropped);
    removal_s("; reach partners "); removal_num((s32)dbg_reach_set); removal_say();
}
void teams_taunt_measure(void) {
    u16 mf = RD16(T_MATCH_FRAMES);
    if (mf == 0xFFFF || !(RD32(NM_MATCH_FLAGS) & 0x2000u)) {
        if (tt_steps) tt_say("END at ");
        tt_steps = 0; tt_count[0] = tt_count[1] = 0; for (int i = 0; i < 4; i++) tt_by_plan[i] = 0;
        dbg_taunt_kept = dbg_taunt_dropped = 0;
        for (int s = 0; s < NM_SLOTS_CAP; s++) { tt_prev[s] = 0; tt_plan[s] = -1; }
        return;
    }
    tt_steps++;
    int n = tm.live ? tm.slots : 4;
    for (int s = 0; s < n && s < NM_SLOTS_CAP; s++) {
        if (!present(s)) continue;
        s32 st = RDS32(rec(s) + T_STATE);
        u8 in = (u8)(st == 27 || st == 28);
        int waiting = !(RD8(rec(s) + T_ROLE) & 0x10u) && !(RD16(rec(s) + T_RESULT) & 1u);
        if (in && !tt_prev[s] && waiting) {
            tt_count[(s >> 1) & 1]++;
            int p = tt_plan[s];
            tt_by_plan[p == 49 ? 0 : p == 50 ? 1 : 2]++;
        }
        tt_prev[s] = in;
    }
    if (tt_steps % (60 * T_SECOND) == 0) tt_say("t ");
}
#endif
