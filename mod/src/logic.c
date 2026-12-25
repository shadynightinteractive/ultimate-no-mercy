// WWF No Mercy Arcade (v0.4): the real game, run as a coin-op.
//
//   ATTRACT   title, intro movie and CPU demo matches; INSERT COIN / PRESS START.
//   PLAY      coin + Start, one player: Story Mode's superstar select (a man gets the World
//             Heavyweight Championship story, a woman the Women's). Two players in: Versus, the
//             game's Exhibition menu. Player 2 joins any time ("HERE COMES A NEW CHALLENGER!");
//             a Versus player who drops out leaves the other one in Story Mode. Losing a match:
//             CONTINUE? 10..0; coin + Start carries on where the game is.
//   GAMEOVER  nobody continued: the match ends and the game goes back to its title.
//
// Nothing here presses buttons for the game or covers the screen. Getting somewhere is done
// with the game's own code, the way its menus do it:
//   - a menu choice runs through the menus' action interpreter (func_8010F0A8) and the screen
//     change runs that screen's own set-up (a copy of func_80111158's switch, menu_change);
//   - a match is left through the match loop's own exit (what QUIT MATCH does), and the menus
//     are told which screen to open on afterwards (0x800457A6);
//   - a demo match is ended with its own fade-out (what Start does in a demo).
//
// Also: the entrances can skip the full-screen Titantron video (option; the music keeps
// playing), and wrestlers get up sooner.
#if __has_include("modding.h")
#include "modding.h"     // (RECOMP_HOOK: the QA rules hook below)
#define LOGIC_HOOKS 1
#endif
#include "arcade.h"
#include "roster.h"
#ifdef ARCADE_TEST
#define entrance_video(id, c) (((u32 (*)(u32, u32))0x8000BBD0u)((id), (c)))
#else
extern u32 func_8000BBD0(u32 id, u32 costume);
#define entrance_video(id, c) func_8000BBD0((id), (c))
#endif

#define SIG_INTRO_ADDR 0x80106AB0u
#define SIG_INTRO      0x3C028016u
#define SIG_TITLE_ADDR 0x80111158u   // the menus' main loop (ovl_c)
#define SIG_TITLE      0x27BDFFB8u

// menu screens (0x800457A4)
#define SCR_TITLE 0
#define SCR_TRANS_A 1
#define SCR_MULTIPLAY 2      // main menu pages
#define SCR_SINGLEPLAY 3
#define SCR_COMMISSIONER 4
#define SCR_ARENA 5          // Exhibition: ARENA
#define SCR_PLAYERS 6        // Exhibition: PLAYER (1P vs 2P, ...)
#define SCR_EXHIBITION 7     // Exhibition: MATCH (match type)
#define SCR_RULES 21
#define SCR_CHAMPIONSHIP 22  // the title list
#define SCR_STORY_CARD 23    // chapter card / story pages
#define SCR_VS 25
#define SCR_SELECT 26        // superstar select (two halves)
#define SCR_SELECT2 27
#define SCR_RESULTS 29
#define SCR_MATCH_RESULTS 28  // a Multi Play match's results table (Next / Rematch)
#define ACT_RESULTS_NEXT 0x464
#define SCR_TRANS_B 41
#define SCR_MATCH 42

// menu actions (the item tables' action words)
#define ACT_EXHIBITION   0x0402   // Multi Play page, item 0
#define ACT_CHAMPIONSHIP 0x040C   // Single Play page, item 0
#define ACT_TITLE_FIRST  0x0427   // championship list: the first title (World Heavyweight)

#define SFX_BELL    0x0001        // the ring bell (in a match's sound bank; func_800173C0)
#define SFX_IMPACT  0x0413        // a deep hit (the menus' and story's sound bank)

#define NM_SELECT_HOVER SIXA_80076264 // u16: wrestler shown at the superstar select (under the cursor)
#define NM_CHAMP_CONTEXT 0x800A9578u // u8: 8 = Championship (Story Mode) set up
#define CONTEXT_CHAMPIONSHIP 8
#define NM_STORY_BELT   0x800A9579u // u8: the championship played for (0 World Heavyweight, 6 Women's)
#define BELT_HEAVYWEIGHT 0
#define BELT_WOMENS 6

#define COL_PROMPT 0xFFE040FFu   // INSERT COIN / PRESS START / CONTINUE?

enum { ATTRACT, PLAY, GAMEOVER };
enum { GM_NONE, GM_STORY, GM_VERSUS };
enum { G_NONE, G_STORY, G_VERSUS, G_TITLE };   // where the arcade is taking the game

static int phase = ATTRACT;
static int phase_frames;
static u32 frame_no;
// INSERT COIN flashes, hard on / off like a coin-op's: 0.6 s lit, 0.4 s dark
#ifdef ARCADE_TEST
static int coin_lit(void) { return (frame_no % 60u) < 36u; }
#endif
static int credits;
static int booted;
static u32 last_vi;
static int credit_flash;     // frames left showing CREDITS after a coin

// players: 0 = P1 (controller 1), 1 = P2 (controller 2)
static int active[2];
static int port_player[2] = { 0, 1 }; // which player is the game's controller 1 / 2
static int game_mode;           // what they're playing: GM_STORY / GM_VERSUS
static int challenger_frames;   // frames left of "HERE COMES A NEW CHALLENGER!"
static int cont_player = -1;    // player on the CONTINUE? countdown
static int cont_frames;
static int lost_pending[2];     // lost and waiting for their turn on the countdown
s8 slot_owner[4];        // the player driving each match slot (-1: CPU)
static int match_armed;         // all slots were in: a new match is running
#ifdef ARCADE_TEST
static int power_start_ok(int pl);
#endif
static int match_lost[2];       // this match's loss was already counted

// routing
int goal;                       // G_*
static int goal_frames;
static int goal_wait;           // frames before a running match is left (the challenger banner)
static int leave_asked;         // the match was asked to end
static int leave_asked_at;      // (goal_frames then: asked again if the match is still on a second later)
static int banner_paused;       // the challenger's banner holds the match still (the game's pause flag, ours to let go)
static int leave_fast;          // a challenger: no wait, no fade-in left to finish
static int sfx_pending = -1;    // a sound to play from the controller hook (the game's main loop)
static s16 scr_prev;
static int scr_stable;          // frames the menu screen hasn't changed
static int card_confirmed;
static int card_tally;
int dbg_no_card_skip;
int dbg_no_rules_skip;
int dbg_card_next = -99;
int dbg_rules_wait = 2;

// operator settings (F2)
static int op_open;
static int free_play, continue_secs, attract_demos, fast_getup, titantron, full_entrances = 1, selftest, selftest_done;
// QA scenarios (the hidden qa_* options, set only by Development\qa.ps1 in its own copy of the game; see
// "QA scenarios" below): 0 everywhere else
static int qa_cam_from;
int dbg_list_label;               // (QA: the stories' page shows a picture of the game's on its rows)
static int qa_op, qa_op_at;      // QA: an operator-menu action (qa_op: ACT_ id + 1) that many match seconds in
static int qa_pic_walk;          // QA (qa_op 20): along the PICTURE page, a value at a time, as the menu's left and right set them: the shape, CRT, all of the screen and back, then SAVE AND EXIT
static int qa_bind_row;          // QA (qa_op 22 / 23): 1.. a row of the CONTROLLER / KEYBOARD BUTTONS page whose binding is asked for (a capture started)
static int qa_on, qa_w[4], qa_c[4], qa_arena, qa_ctl[4], qa_special, qa_matches;
static int qa_demo_set = 1;      // QA: the attract demo set a match is made from -- its format (see qa_set_men)
static int qa_rules;             // QA: the game's rule preset for it (0x800F5E78 + 12 e; 0: the demo's own)
static u32 qa_setup_flags;       // QA: its set-up flags outright (0x800A957C; 0: the demo set's)
static int qa_camprobe;           // QA (guestref): the match camera in state.csv's lj_a .. lj_e (qa_camera_probe)
static int qa_arena2, qa_walls, qa_ringstage;
static int qa_fslot, qa_ffrom, qa_fto, qa_fas, qa_fcycle, qa_fsub;   // a move forced: slot qa_fslot - 1's entries qa_ffrom..qa_fto -> qa_fas
static int qa_animcols;                                              // (revreview: the animation files' columns with a plain force too)
static int qa_over_wait = 2;   // (QA: seconds after a match ends before the A presses -- the winner's taunt played out first)
static u32 qa_forced;                             // (how many times)
static int qa_bs;                                  // qa_bsuplex: Bret's back suplex from a back grapple, scripted (below)
static int qa_story;            // QA: a story of ours (bits: 1 the CPU plays the player's matches in it, 2 the arcade drives to it)
static int qa_versus;           // QA: one player's Versus, driven (qa_versus_frame): the CPU plays his Superstar too after that many s
static int qa_versus_p2;        // (... 1: player 2 comes in 10 s into its match: the challenge, played, then single player's again)
static int qa_variant;          // QA: costume variants (variants.c; bits: 1 a tour of the Type arrows before player 1's first pick,
                                //  2 the challenge's picks qa_w1 / qa_w2 on each player's own controller, 4 the Rumble's list in
                                //  state.csv) -- state.csv bs_tries / bs_grabs / bs_step: see qa_state
static int qv_tour;             // (QA qa_variant & 1: presses of the Type arrows' tour still to make: auto_pick_c --
                                //  qa_variant_tour C-rights (8 unset: a family of 8), then C-left, C-right; 2026-11-14)
static int qv_random;           // (QA qa_variant & 8: Random's presses (C-up) still to make before player 1's pick; Random
                                //  draws the Undertaker every time -- variants.c variant_qa_random -- and one of his family)
// costume variants (variants.c): one Superstar in another's box, reached with the Type arrows
u32 variant_base_of(u16 id);     // (a u32 since 2026-11-14: see variants.c)
int variant_same_man(u16 a, u16 b);
int variant_family_n(u16 id);           // (2026-11-14, families: a family's wrestlers in play, any number -- 0: none)
u16 variant_family_at(u16 id, int j);
int variant_shown_look(u16 id, int look);   // (2026-11-14, families: look, or his first not hidden if it is)
u16 variant_box_for(u16 id, int look);       // (... the box holding his variant look; -1: any)
u16 variant_cursor_box(void);                // (... the select's cursor box's own Superstar, 0 not known)
u16 variant_pick_member(u16 id, u32 r);
void variant_select_frame(u32 rec);
#ifdef ARCADE_TEST
static u16 qa_pad_bits[2];      // (QA: the game's controller 1's / 2's player's buttons held this way qa_pad_frames more reads)
static int qa_pad_frames[2];
static void qa_pad(u16 bits) { qa_pad_bits[0] = bits; qa_pad_frames[0] = 5; }
static s8 qa_stick_x;            // (QA: controller 1's stick x held this way qa_stick_frames more reads -- arcade_pad_hook)
static int qa_stick_frames;
static void qa_pad2(u16 bits) { qa_pad_bits[1] = bits; qa_pad_frames[1] = 5; }
enum { QV_TITLE, QV_LIST, QV_DOWN, QV_ROW, QV_MATCH, QV_ARENA, QV_RULES, QV_PICK1, QV_PICK2, QV_FIGHT, QV_AFTER, QV_BACK, QV_LIST2, QV_DONE };
static int qv_step, qv_wait, qv_cursor_down = -1;   // (qa_versus_frame: its step; where DOWN from Survival took the cursor)
static int qv_round, qv_p2_start;                    // (... 1: the challenge's match; player 2's Start asked for)
#endif
static int qa_table;                                 // QA: the CPU run at the announce table (qa_table_input)
static int qa_headgrab;                              // QA: the CPU grapples the downed man (qa_headgrab_input)
static int qa_pspecial;                              // QA: slot 0's player does his front special (qa_pspecial_pad)
#ifdef ARCADE_TEST
static void qa_pspecial_pad(void);
static void qa_ringstage_pad(void);
#endif
static int qa_rr_ports, qa_rr_out, qa_p2, qa_p2_after_op;
static int qa_rr_folders;        // QA (2026-11-13, handlers1; seatsroot the same): the Rumble's entrants all wrestlers from folders
static int qa_rr_first;          // QA (rumblecrash, 2026-11-22): the first CPU entrant named outright, unchecked -- a Superstar this
                                 //  install hasn't, to prove slots.c's empty-record guard for the Royal Rumble
static int qa_rr_out_after;      // QA: qa_rr_out's eliminations from this many game seconds into the match on
static int qa_rr_ring;           // QA: a Royal Rumble's ring size (rw_rumble_ring; 0: the engine's own)
// Changed for new features (Ultimate No Mercy) -- any32, 2026-11-18: a QA match with extra wrestlers present (slots.c)
static int qa_extras, qa_extras_rule, qa_extras_wait;   // QA: how many extra slots, their rule (0 ringside, 1 elimination), seconds they stand first
// (New feature (Ultimate No Mercy) -- lumberjack, 2026-11-21: the Lumberjack match, lumberjack.c -- F2's count, the MATCH page's row, QA)
extern int lj_count, lj_live, qa_lj_out;
void lumberjack_arm(int on); void lumberjack_arm_qa(int n); int lumberjack_armed(void); int lumberjack_on_records(void);
void lumberjack_qa(u32 q); u32 lumberjack_qa_word(void);
// (lumberjack2, 2026-11-21: F2's PICKED (random / the player's picks) and MATCH (one on one, triple threat, tornado tag);
//  the Superstar Select's picks, the RULES page's tornado round the match flags, the walk-out's and the rest's QA words)
extern int lj_pick, lj_variant, qa_lj_esc, qa_lj_brawl, qa_lj_p1, qa_lj_trace;
extern int qa_gr_p1; extern u32 qa_gr_words[4]; void guestref_qa_pad(u32 pad);   // (guestref.c: player 1 in a Guest Referee match, QA)
void lumberjack_qa_pad(u32 pad);
int lumberjack_select_picks(void); int lumberjack_competitors(void); int lumberjack_variant(void);
void lumberjack_finalize_pre(void); void lumberjack_finalize_post(void); void lumberjack_qa2(u32 q);
// (survivor, 2026-11-27: the Survivor Series request from the menus, teams.c)
void survivor_arm(int on); void survivor_menu_set(int size, int pick); int survivor_armed(void);
static int qa_lj_w[4];           // QA: the lumberjacks the Regular driver picks first on the select (0: any box free)
static int qa_lumberjacks;       // QA: a Lumberjack match with this many lumberjacks (the QA match is the one-on-one)
static int qa_sameperson;              // QA (sameperson): lj_y / lj_z carry the draws' same-person measure; the value - 1 = the picks
static int qa_tl_state;               // QA (survivor round 7): lj_q / lj_r carry the strikes' and grabs' target lists' measure in any match
static int qa_survivor, qa_sv_elim;   // QA (survivor): the QA tag match is this many a side (teams.c); with the elimination rule
extern int qa_sv_p1;
static int qa_sv_menu;                // QA (survivor round 3): 1 Regular's Survivor Series row and page driven, 2 Arcade's Versus row
static int qa_sv_rules_co;          // QA (svfix): on the RULES page, COUNT OUT set to this choice - 1 by the pad (0: as it is)
static int qa_sv_size, qa_sv_mask;    // QA (survivor round 6): the Regular page set to this many a side (0: as it is) and these
                                      //  teams Select (bit 0 team 1, bit 1 team 2; 4 + the mask: set)
static u32 dbg_sv_nav;                // (QA: where the drivers' presses left the cursor and the settings -- see qa_state)
// (QA, svladder 2026-11-28 -- a player's report: picking Survivor Series played a Ladder Match: a MATCH page as a player
//  works it, every move a press -- qa_m7_walk 1: the Regular Survivor Series / Lumberjack page walked with UP / DOWN /
//  RIGHT only, no cursor written; qa_m7_key the press that leaves a MATCH page (0 A, 1 R, 2 L, 3 Start) on the row qa_m7_row
//  (the Regular page's row; Arcade: 3 the Ladder row, else the drivers' own row). dbg_m7_walk: the cursor at the page's
//  start | after the first DOWN << 4 | where the leaving press was made << 8 | presses << 16 | the page still up after it
//  << 24; mt_conf: what the MATCH page gave, qa_state)
static int qa_m7_walk, qa_m7_key, qa_m7_row;
#ifdef ARCADE_TEST
static int qa_m7_wk, qa_m7_n;         // (the walk's step and presses)
static u32 dbg_m7_walk;
static u16 qa_m7_btn(void) { static const u16 b[4] = { BTN_A, BTN_R, BTN_L, BTN_START }; return b[qa_m7_key & 3]; }
#endif
static int qa_lj_menu;           // QA (ljround8): the Regular driver's type on the Lumberjack MATCH page (0 single, 1 tag, 2 triple;
static int qa_lj_walk;           //  ljmenu10: + 16, the page walked first -- every row, Exhibition's page and back: qa_lj_walk its step)
static int qa_outfight, qa_of_a, qa_of_b = 1, qa_of_stage, qa_of_wx;   // QA (ljround9): the same fight outside, any match (qa_outfight_step)
static int qa_area_trace;          // QA (ljround9): the place bits traced in the game's log (qa_area_trace_step)
static int qa_void_off;          // QA: ring_void_guard off (2026-11-15: to see a move leave men in the void at all)
static int qa_rr_ring_first;     // QA: ... the first match's, when it differs (2026-11-15, gameplayfix: a small Rumble, then a
                                 //  big one -- what crashed the hands, crash reports 2026-11-15; 0: qa_rr_ring for every match)
#ifdef ARCADE_TEST
static int qa_ring(void);        // (the ring size the QA scenario asks for this match; 0: none)
#endif
static u32 qa_watch[2];           // QA: words for the exe's write-watch, chosen by the scenario (0: none)
static int qa_modes;             // QA: state.csv's bs_tries / bs_grabs / bs_step carry the two modes' state (qa_state)
static int qa_ctlmode;           // QA (ctrlsave): state.csv's bs_tries / bs_grabs / bs_step carry CONTROL MODE as read, set and saved (qa_state)
static int qa_ctlmap;            // QA (ctrlmap): state.csv's bs_tries / bs_grabs / bs_step carry the controls' captures and setups (qa_state)
static u32 dbg_ctl_loaded;       // (QA: "controls" as the last settings load read it, + 1; 0 not read yet)
static u32 dbg_ctl_saved;        // (QA: "controls" read back from the settings after the last save, + 1; 0 none yet)
static u32 dbg_ctl_saves;        // (QA: the settings' saves)
static int ctl_migrated;         // (QA: the start-up's migration put CONTROL MODE back to N64, settings_migrate)
static int qa_reg;               // QA: Regular's own menus driven (qa_regular_frame; bits: 1 the title's Start to the main
                                 //  menu, 2 F2 opened there a while, 4 an Exhibition match through the game's own pages)
enum { QR_BOOT, QR_TITLE, QR_MAIN, QR_F2, QR_MULTI, QR_MATCHPAGE, QR_PLAYERS, QR_ARENA, QR_RULES, QR_PICK1, QR_PICK2, QR_FIGHT, QR_AFTER, QR_DONE,
       QR_SP_PAGE, QR_SP_LIST, QR_SP_OPEN, QR_SP_PICK, QR_SP_SELECT, QR_SP_PAGES, QR_RESET, QR_RR_PAGES, QR_OPT_PAGE, QR_OPT_WAIT };
#ifdef ARCADE_TEST
static int qr_step, qr_wait;     // (qa_regular_frame's step, and frames to wait before the next)
#endif
static int qa_reg_right;         // (QA, qa_reg 256: RIGHT presses on the Rumble's NUMBER page -- qa_regular_rumble)
static int qa_reg_player;        // (QA, qa_reg 256: the PLAYER page's row -- 1 the computer's only (a Rumble to watch), 2 players 1 and 2, 3 player 1)
static int qa_out_p[2];          // (QA: seconds into a Royal Rumble when controller 1's / 2's man is put outside: qa_players_out_step)
static int qa_rr_credits;        // (QA, qa_mode 2: the Rumble played on that many credits, not free play: its CONTINUE? with Start)
static int qa_reg_order;         // (QA, qa_reg 256: the ORDER page's row to take, 1 the first shown; 0: Random -- 2026-11-15)
#ifdef ARCADE_TEST
static int qa_number_way;        // (QA: the NUMBER page's ways tried so far -- qa_state)
#endif
static int qa_st_own;            // (QA, qa_reg 16: the game's own World Heavyweight story instead of a story of ours -- champloss)
static int qa_st_result;         // (QA: the game's own story's matches ended for the player -- bit 0 on, bit 1 + k: match k lost)
#ifdef ARCADE_TEST
static int qa_st_matches;        // (QA: the matches qa_st_result has ended so far)
#endif
static int qa_st_no;             // (QA, storyloop: the game's own Retry? answered No -- DOWN on the card at phase 6, then the driver's A)
static int qa_st_p1;             // (QA, storyloop: the game's own story's matches played by player 1 at his controller, not the CPU)
static int qa_st_row;            // (QA, storyloop: qa_story 4's championship row -- 0 World Heavyweight, 4 Hardcore ...)
#ifdef ARCADE_TEST
static u32 qa_st_end;            // (QA, storyloop: the card's entries at phase 11 | 0x10 sequence 0x6D seen | 0x20 No answered)
#endif
static int unlock_all = 1;     // everything the SmackDown Mall sells and the championships unlock
static int rumble_ai = 1;       // the CPU goes for eliminations in a Royal Rumble (gameplay.c)
// The coin's sound: one of the game's own (func_800173C0's sound numbers, the same in the menus and
// in a match). 1 (the default) is the scatter of metallic pings, like coins dropping.
static int coin_sound = 1;
int ann_on = 1;                                     // JR and King at the announce table (the exe's: it reads the option)
int pic_window = 0, pic_shape = 0, pic_smooth = 1, pic_limit = 0, pic_crt = 0, pic_hdr = 0;   // the PICTURE page: the renderer's
#ifdef ARCADE_TEST
static void picture_send(void) {   // (to the renderer, when one's changed: at once, as the operator goes along the page)
    static u32 sent = 0xFFFFFFFFu;
    u32 v = (u32)pic_window | (u32)pic_shape << 1 | (u32)pic_smooth << 4 | (u32)pic_limit << 5 | (u32)pic_crt << 6 | (u32)pic_hdr << 8;
    if (v != sent) { sent = v; plat_picture(v); }
}
#endif
int host_volume = 100, host_rumble = 25, host_deadzone = 5;     // the SOUND & FEEL page: the exe's
#ifdef ARCADE_TEST
static void host_send(void) { static s32 a = -1, b = -1, c = -1; if (a != host_volume || b != host_rumble || c != host_deadzone) { a = host_volume; b = host_rumble; c = host_deadzone; plat_host(a, b, c); } }
#endif
int comm_on = 1, comm_volume = 80, comm_talk = 2;   // match commentary (commentary.c): on, 0-100, how much they talk 0-3
int comm_lines = 0;                                // ... whose lines: 0 WWE '13's, 1 both games', 2 Legends of WrestleMania's
int comm_splice = 1;                               // the new spliced calls (JR's lead-in + a name: "What a move by" ... "Kurt Angle"), 0 off
// (2026-11-19, roster -- decision: JR's trained AI voice was dropped, so there are no AI lines: the AI VOICE LINES option is gone.
//  A value an older version saved, "commentary_ai", is not in mod.toml any more and is not read.)
#ifdef ARCADE_TEST
static const s16 coin_sfx[] = { -1, 149, 132, 156, 142 };
#endif
#define COIN_SOUNDS 4
static int rumble_no_women = 1;  // the Royal Rumble's field: no women, no announcer or referee
static int rumble_entrant_cam;   // (rrcam) F2 ENTRANT CAMERA: 0 ZOOM (the game's), 1 MATCH VIEW -- the exe's native_rrcam.cpp reads the key
static int rumble_ring_cam;      // (rrcam) F2 RING CAMERA: 0 ALL MEN (the game's), 1 FOLLOW PLAYERS -- the same
static int rumble_one_each = 1;  // ... and one of each man: of two versions of a Superstar (the Undertaker, his 1999 look), one
static int pad_swap;             // players 1 and 2 trade controllers
static int custom_story = 1;     // the championship list's Custom Story row (0: none): the game folder's stories\*.json
// New feature (Ultimate No Mercy) -- automerge, 2026-11-23 (requirement: an option in F2 settings to merge wrestlers into
// the same select spot as variants): F2 > GAME SETTINGS > MERGE SAME WRESTLERS, option "auto_merge" (OFF to start with). The
// exe reads it once, at the start-up, and makes the roster editor's automatic families then (exe arcade_wrestlers.cpp
// "MERGE SAME WRESTLERS"): so, as GAME MODE, a change counts from the next start-up. merge_next is the row (the option as
// it will be); merge_running the option as this run read it (latched at the first load), for the note under the page.
static int merge_next;
static int merge_running = -1;
static int rumble_size = 15;     // single-player Royal Rumble: Superstars in it (2..40)
static int rumble_interval = 30; // ... seconds between entrants (10..120)
static int rumble_ring = 6;      // ... in the ring at once (4..NM_SLOTS_CAP; 6, the engine's own)
static int rumble_start4;        // ... a game-menu Rumble starts with four in the ring (two, as the real one, by default: W10)
static int menu_idle_secs = 90;  // Arcade: seconds left alone at a menu before the cabinet goes back to its attract (0 never: W11)
static int menu_idle_frames;     // (... how long nobody has touched anything, in the menus)
static int reg_pressed;          // (anything newly pressed on a controller since regular_route last looked -- W8)
static int arcade_speed = 1;     // matches at the arcade's pace (arcade_match_step) ...
static int speed_boost = 15;     // ... this much faster than the game's own, in percent (5..30)
static int settings_loaded;
// The per-mode toggles (W9, 2026-11-07; the spec: each mode has its own value, F2 shows and changes the running
// mode's). Default ON in Arcade / OFF in Regular: GAME SPEED (arcade_speed above), FAST GET UP (fast_getup), the
// Rumble's continue, abbreviated menus, the RULES page's over-the-top preset for a Rumble.
// Default ON in both: splash screens, attract. (mode_key: which option holds the running mode's value.)
static int rr_cont_on = 1;       // RUMBLE CONTINUE: an eliminated player is held and can come back in (Arcade: a credit)
static int short_menus = 1;      // ABBREVIATED MENUS: the Story shortcuts (chapter card, RULES, VS card, results' Next, pages)
static int splash_on = 1;        // SPLASH SCREENS: the boot's logos and intro movie (off: straight to the title, at boot)
static int attract_on = 1;       // ATTRACT: the title's movie / demo loop (off: the title waits)
static int rules_preset_on = 1;  // RUMBLE RULES PRESET: a Royal Rumble's RULES page opens over the top only
static int title_seen;           // (the title has come up once since power-on: SPLASH SCREENS only acts before)
// The roster's options (Big Show, the new Superstars, No Mercy Plus's themes and videos): the operator's, and the
// ones the game has (they change between games, never during one: arcade_roster_opt).
#ifdef ARCADE_TEST
static const char* const roster_opt_key[ROSTER_OPTS] = { "big_show", "nmplus_media", "funaki", "gangrel", "mosh", "thrasher", "benoit", "jarrett",
                                                          "droz", "mideon", "meanie", "petegas", "rodney", "joeyabs", "taker99",
                                                          "raven", "regal", "tiger", "brethart", "neidhart", "hogan", "nash", "hall", "savage", "hennig", "giant", "sting", "luger", "goldberg", "ricksteiner", "scottsteiner", "booker", "stevieray", "rey", "piper", "bischoff",
                                                          "brethart", "savage", "scottsteiner", "booker", "stevieray", "rey" };   // (the second IDs: their base's key, RO_BANK0)
static const u8 roster_opt_def[ROSTER_OPTS] = { 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 };
#endif
static int roster_opt[ROSTER_OPTS], roster_live[ROSTER_OPTS], roster_opt_loaded;

// input
static u16 pad_prev[4], pad_latch[4];
static s8 pad_stick[2][2];      // the controllers' sticks as read (the operator menu's directions)
static int op_paused;           // the operator menu paused the match
#ifdef ARCADE_TEST
static u16 held_back[2];        // buttons the arcade took (a row it answers): kept from the game until let go
static u8 key_prev[256 / 8];
#endif
static u8 key_latch[256 / 8];
#ifdef ARCADE_TEST
static u8 pad_coin_prev[2], pad_coin_latch[2];
#endif
static int wiz_player, bind_on;  // (F2's controller setup / a binding's capture on -- declared again with the menu's, below)
#ifdef ARCADE_TEST
static const u8 watched_keys[] = { SC_1, SC_2, SC_5, SC_6, SC_F2, SC_UP, SC_DOWN, SC_LEFT, SC_RIGHT, SC_RETURN };
#endif

static u32 rng_state = 0x1234567u;
// Each draw also takes in the retrace count and the game's own random number (0x80053780, which
// everything the game does random -- the CPU's every move in the demos and matches -- moves on):
// the moment of every draw counts, so nothing repeats from one power-on to the next.
#ifndef ARCADE_TEST
extern void plat_logic_rumble_share(u32 ptrs);
extern u32 plat_logic_rng(void);
extern void plat_logic_flight_event(u32 code, u32 a, u32 b);
extern s32 plat_logic_label_text_draw(u32 dst, u32 r);
extern void plat_logic_rr_open(s32 rebuild);
extern void plat_logic_number_page_defs(void);
extern void plat_logic_number_page_frame(s32 hold_limits);
extern void plat_logic_full_power(s32 s);
extern void plat_logic_rumble_capture(void);
extern void plat_logic_rr_offer(u32 box);
extern s32 plat_logic_draw_lumberjacks(u32 ids, u32 looks, s32 n, u32 not_these, s32 n_not);
extern s32 plat_logic_picked_lumberjacks(u32 ids, u32 looks, s32 from, s32 n);
extern s32 plat_logic_not_a_wrestler(u32 id);
extern s32 plat_logic_rr_co_call(u32 how, s32 forced);
extern void plat_logic_rr_frame(void);
extern void plat_logic_rr_match_setup(void);
extern void plat_logic_rr_finalize_pre(void);
extern void plat_logic_rr_finalize_post(void);
extern void plat_logic_settings_share(u32 ptrs);
extern s32 plat_logic_nm_mode(void);
extern void plat_logic_roster_opts_load(void);
extern void plat_logic_load_settings(void);
extern void plat_logic_save_settings(void);
extern void plat_logic_factory_settings(void);
extern s32 plat_logic_roster_opt(s32 i);
extern void plat_logic_roster_service(s32 on);
extern void plat_logic_menu_open(void);
extern void plat_logic_menu_close(void);
extern void plat_logic_menu_action(s32 act);
extern void plat_logic_bind_begin(s32 dev, s32 row);
extern s32 plat_logic_bind_pos(s32 row);
extern s32 plat_logic_op_menu_frame(u32 task);
extern void plat_logic_menus_share(u32 ptrs);
extern void plat_logic_menu_change(s32 next);
extern s32 plat_logic_menu_choose(s32 screen, s32 item_index, s32 action);
extern s32 plat_logic_menu_confirm(s32 screen, s32 index);
extern s32 plat_logic_menu_choose_action(s32 screen, s32 action);
extern void plat_logic_tabs_without_belt(void);
extern void plat_logic_champ_rumble_slot(void);
extern void plat_logic_champ_survival_defs(void);
extern void plat_logic_champ_custom_defs(void);
extern void plat_logic_custom_label_lend(void);
extern s32 plat_logic_custom_row_on(void);
extern void plat_logic_list_rows(void);
extern void plat_logic_list_fade_in(void);
extern void plat_logic_list_close(void);
extern void plat_logic_list_open(void);
extern void plat_logic_list_back(void);
extern void plat_logic_custom_open(s32 i);
extern void plat_logic_custom_frame(void);
extern void plat_logic_champ_versus_defs(void);
extern s32 plat_logic_champ_versus_on(void);
extern void plat_logic_versus_links(void);
extern void plat_logic_overlay_loaded(void);
extern void plat_logic_exh_rows_fix(void);
extern void plat_logic_menus_block_share(s32 tell);
extern void plat_logic_menus_frame(void);
extern void plat_logic_demo_label_off(void);
extern void plat_logic_unlock_everything(void);
extern s32 plat_logic_story_card_waits(void);
extern void plat_logic_story_card_skip(s32 scr, s32 step);
extern void plat_logic_qa_press_start_second(void);
extern void plat_logic_core_share(u32 ptrs);
extern void plat_logic_frame(u32 task);
extern void plat_logic_demo_setup_done(void);
extern void plat_logic_qa_demo_flags(void);
extern s32 plat_logic_entrant_video(void);
void logic_rumble_share(void);
void logic_settings_share(void);
void logic_menus_share(void);
void logic_core_share(void);
#define FLIGHT        0x807F2000u
#define FLIGHT_EVENTS 64
static u32 flight_n;
void flight_event(u32 code, u32 a, u32 b) { logic_rumble_share(); plat_logic_flight_event(code, a, b); }
#else
#define NM_GAME_RAND 0x80053780u
static u32 rng(void) {
    rng_state = rng_state * 1103515245u + 12345u + frame_no + RD32(NM_VI_COUNT) * 2654435761u + RD32(NM_GAME_RAND);
    return rng_state >> 8;
}

// ---- the arcade's log, for crash / freeze reports ---------------------------------------------------
// The exe writes the game's RAM into a report when the game crashes or stops making frames
// (crash_reports\); this is what the arcade was doing: its state each frame, and its last 64 events.
#define FLIGHT        0x807F2000u   // 'ARCL', then the state (u32s), then the events from +0x80
#define FLIGHT_EVENTS 64
static u32 flight_n;
void flight_event(u32 code, u32 a, u32 b) {
    u32 e = FLIGHT + 0x80u + (flight_n % FLIGHT_EVENTS) * 16u;
    RD32(e) = frame_no; RD32(e + 4) = code; RD32(e + 8) = a; RD32(e + 12) = b;
    flight_n++;
    RD32(FLIGHT + 0x7C) = flight_n;
}
static void set_phase(int p) { flight_event(FL_PHASE, (u32)p, (u32)phase); phase = p; phase_frames = 0; }
#endif
// Adds room to the game's heap. Runs once the game has set the heap up, then logs how it's going about every 30 seconds.
//
// The game's allocator is func_800007D4 and its free is func_8000093C. It keeps a list of free blocks in address order
// and hands out the smallest block that fits. Each block has a 16-byte header (next, size in 16-byte units, 0, a magic
// number). Its only region was 0x80176000-0x80500000: 3.5 MB, all the room there has ever been for models and a match's
// data. To add a region we make it look like one big block the game allocated, and pass it to the game's own free, which
// puts it in the list. Because the smallest fit wins, things keep going where they always went, and a higher region
// only gets a block when nothing lower can hold it. Nothing about the game's use of the heap changes until it's needed.
//
// WCW_HEAP_TEST (QA) pushes allocations into the new regions by using up the room below them at the start:
//   1: everything above 16 MB (harsher than real use: code that packs addresses into 24 bits breaks)
//   2: only blocks of 32 KB or more go above 16 MB (what large models would do in real use)
//   3: everything into the middle region
// Known not to survive 1 as of 2026-11-05: the select screen's driver and a story's entrance (func_80010314). Modes 2
// and 3 are what real use can reach. logic.c header_versus also searches 0x80180000-0x80200000 for the menu's title.
extern int plat_heap_test(void);
extern void plat_heap_note(u32 low_free, u32 high_free, u32 largest_low);
extern u32 func_800007D4(u32 size);
extern void func_8000093C(u32 p);

#ifndef ARCADE_TEST
extern void plat_logic_rt_share(u32 ptrs);
extern void plat_logic_heap_service(void);
extern void plat_logic_ring_void_guard(void);
extern void plat_logic_rr_hud(void);
extern s32 plat_logic_qa_move_entry(u32 w, s32 owner, s32 entry);
extern int plat_logic_qa_table_input(s32 slot, u16* held, u16* pressed);
extern void plat_logic_qa_bs_frame(int s);
extern void plat_logic_qa_pspecial_pad(void);
extern void plat_logic_qa_pspecial_state(void);
extern void plat_logic_qa_ringstage_pad(void);
extern void plat_logic_qa_move_log(void);
extern void plat_logic_qa_camera_probe(u32 q);
void logic_rt_share(void);
void arcade_heap_service(void) { logic_rt_share(); plat_logic_heap_service(); }
#else
// Hands [at, at + units x 16) to the game's heap, by way of its own free.
static void heap_add_region(u32 at, u32 units) {
    RD32(at) = 0; RD32(at + 4) = units; RD32(at + 8) = 0; RD32(at + 12) = 0xCAFE4ABEu;
    RD32(0x800A945Cu)++;         // The allocator's count of blocks given out: free takes one off.
    func_8000093C(at + 16);
}

// The largest free block below `top`, in units.
static u32 heap_largest_below(u32 top) {
    u32 largest = 0, first = RD32(0x800435F0u), p = first, n = 0;
    do { if (p < top && RD32(p + 4) > largest) largest = RD32(p + 4); p = RD32(p); } while (p != first && ++n < 4000);
    return largest;
}

// Allocates from the free blocks below `top`, and never frees it, until the largest one left is under `keep` units.
static void heap_use_up(u32 top, u32 keep) {
    for (int i = 0; i < 1024; i++) {
        const u32 largest = heap_largest_below(top);
        if (largest <= keep + 1u) break;
        func_800007D4((largest - keep - 1u) * 16u);
    }
}

static int heap_regions_in;
void arcade_heap_service(void) {
    static u32 tick;
    const u32 freep_at = 0x800435F0u;
    if (!RD32(freep_at)) return;     // The game hasn't made its first allocation yet.
    if (!heap_regions_in) {
        heap_regions_in = 1;
        const int test = plat_heap_test();
        if (test == 3) heap_use_up(HEAP_MID, 1u);
        heap_add_region(HEAP_MID, HEAP_MID_UNITS);
        heap_add_region(HEAP_HIGH, HEAP_HIGH_UNITS);
        if (test == 1) heap_use_up(HEAP_HIGH, 1u);
        if (test == 2) heap_use_up(HEAP_HIGH, 0x800u);   // (0x800 units: 32 KB)
    }
    if (++tick % 900u == 1u) {
        u32 low = 0, high = 0, big = 0, p = RD32(freep_at), first = p, n = 0;
        do { const u32 u = RD32(p + 4); if (p >= HEAP_HIGH) high += u; else { low += u; if (u > big) big = u; } p = RD32(p); } while (p != first && ++n < 4000);
        plat_heap_note(low, high, big);
    }
}
#endif

// More of the game's state each frame (for freeze reports): the draw list, the heap, the match's six
// slots (+0x44..+0x6C), and the last 128 frames' (+0x480: match frames, draw count | pool, heap's
// largest free block | free blocks, the slots' states) -- what led up to it.
#ifdef ARCADE_TEST
#define FLIGHT_HIST 0x480u
#define FLIGHT_HIST_N 128
static u32 flight_hist_n;
static void flight_more(void) {
    u32 draws = RD16(0x800619B2u), pool = RD16(0x800619B0u);
    u32 largest = 0, blocks = 0;
    u32 freep = RD32(0x800435F0u), p = freep;
    if (GAME_PTR(p)) {
        do {
            u32 sz = RD32(p + 4) * 16u;
            if (sz > largest) largest = sz;
            blocks++;
            p = RD32(p);
        } while (p != freep && blocks < 400 && GAME_PTR(p));
    }
    RD32(FLIGHT + 0x44) = draws << 16 | pool;
    RD32(FLIGHT + 0x48) = (largest >> 10) << 16 | blocks;
    RD32(FLIGHT + 0x4C) = RD16(NM_MATCH_FRAMES);
    u32 st = 0;
    for (u32 s = 0; s < 6; s++) {
        u32 w = NM_WRESTLERS - 8u + s * NM_WRESTLER_SIZE;
        RD32(FLIGHT + 0x50 + 4 * s) = (u32)RD16(w + 0xA0) << 16 | (RD32(w + 0x14) & 0xFFFFu);
        st |= (RD32(w + 0x14) & 0xFFu) << (4 * s);       // (low nibbles only, for the history)
    }
    u32 h = FLIGHT + FLIGHT_HIST + (flight_hist_n % FLIGHT_HIST_N) * 16u;
    RD32(h) = frame_no << 16 | (RD16(NM_MATCH_FRAMES) & 0xFFFFu);
    RD32(h + 4) = draws << 16 | pool;
    RD32(h + 8) = (largest >> 10) << 16 | blocks;
    RD32(h + 12) = st;
    flight_hist_n++;
    RD32(FLIGHT + 0x68) = flight_hist_n;
}
#endif

// Settings that changed their factory value: applied once to a machine set up before (settings_version).
#define SETTINGS_VERSION 6   // 2: Titantron videos off; the new Superstars one by one, Chris Benoit; 3: Jeff Jarrett
                             // and The Blue Meanie off; 4: Jeff Jarrett and The Blue Meanie on (WrestleMania 2000's
                             // whole models); 5: the two modes -- game_mode from the old "enabled" (settings_migrate);
                             // 6: CONTROL MODE back to N64 once (ctrlsave: what versions 1..5 stored was never the player's)

// ---- the game's two modes: Regular / Arcade (2026-11-07) ----------------------------------------------------------
// The spec (Development\scratch\modes_plan.md): Regular is No Mercy's own title, menus and attract with all
// of the mod's enhancements; Arcade is today's coin-op. The mode is chosen in F2 and takes effect at the next
// start-up, so it is read once and kept for the whole run (nm_mode) -- every reader asks nm_mode(), whichever thread
// or hook comes first: the frame task (gfx thread), the controller read (main loop) and an overlay's loading can each
// be the first, and each goes through the same guarded function, which runs the settings' migration before reading the
// mode. EXIT WITHOUT SAVING re-reads the settings (load_settings) but never the running mode.
static volatile int mode_latched;   // nm_mode has read the mode (set last: the mode is in place before it says so)
static volatile int mode_running = MODE_REGULAR;   // the mode this run plays in
static int mode_next = MODE_REGULAR;   // F2's GAME MODE: the option as it will be at the next start-up
static int mode_sv_seen = -1;       // (QA: settings_version as the migration found it)
static int mode_migrated;           // (QA: what the migration did to game_mode: 0 nothing, 1 set Regular, 2 set Arcade)

// The settings' one-time changes, each applied once to a machine that has run an older version (settings_version):
// the factory values that changed (2..4, as load_settings did them until 0.62), then the modes (5). For the modes:
//   - settings_version 0: a new install, or one that only ever ran with the arcade off (with "enabled" off the mod
//     never loaded its settings, so it never wrote a version): game_mode is left as it is (mod.toml's default,
//     Regular, unless the operator set it).
//   - 1..4: an install that ran the arcade's settings: it keeps playing as it did -- "enabled" on means Arcade,
//     off means Regular (decided 2026-11-07: existing installs keep their config).
// Runs once per start-up, from nm_mode. If two threads both get here before either has latched the mode, both make the
// same writes from the same reading: harmless.
#ifndef ARCADE_TEST
int nm_mode(void) { logic_settings_share(); return plat_logic_nm_mode(); }
int nm_arcade(void) { return nm_mode() == MODE_ARCADE; }
#else
static void settings_migrate(void) {
    int sv = (int)plat_config("settings_version", 0);
    mode_sv_seen = sv;
    // (folderdata 2026-11-26: versions 2-4 also wrote the old wrestler switches -- "new_superstars", the four new Superstars',
    //  "benoit", "jarrett", "meanie" -- which nothing reads any more: no longer written. Decision: no option
    //  to turn off a wrestler; who is in is his folder and his source game.)
    if (sv < 2) plat_config_set("titantron", 0);
    if (sv >= 1 && sv < 5) {
        int arcade_was_on = (int)plat_config("enabled", 1) != 0;
        plat_config_set("game_mode", arcade_was_on ? MODE_ARCADE : MODE_REGULAR);   // (an Enum: its index)
        mode_migrated = arcade_was_on ? 2 : 1;
    }
    // (6, ctrlsave 2026-11-25: up to settings version 5 the "controls" option was read and written as the continue
    //  timer -- hooks_recomp.c plat_config took any key starting "con" for continue_secs -- so every save stored
    //  6-BUTTON, whatever the player had picked: what such a machine holds is not his choice. It goes back to the
    //  factory N64 once; from here on the player's choice is kept. A new install, 0, has none stored: mod.toml's N64.)
    if (sv >= 1 && sv < 6) { plat_config_set("controls", 0); ctl_migrated = 1; }
    if (sv < SETTINGS_VERSION) plat_config_set("settings_version", SETTINGS_VERSION);
}
// The running mode: read the first time it is asked for (after the migration), the same answer every time after.
int nm_mode(void) {
    if (!mode_latched) {
        settings_migrate();
        int m = (int)plat_config("game_mode", MODE_REGULAR) == MODE_ARCADE ? MODE_ARCADE : MODE_REGULAR;
        mode_running = m;
        mode_next = m;
        mode_latched = 1;
    }
    return mode_running;
}
int nm_arcade(void) { return nm_mode() == MODE_ARCADE; }

// The option that holds the running mode's value of a per-mode toggle (W9): F2 reads and writes only that one, the
// other mode's is kept as it is.
static const char* mode_key(const char* arcade_key, const char* regular_key) { return nm_arcade() ? arcade_key : regular_key; }
// (2026-11-14, revfix -- decision: wrestlers are handled by their folders and families.json, not by switches) The roster's
// options are no longer the operator's: every one is ON -- every added Superstar in, Big Show in Benoit's box AND Chris
// Benoit among the added ones (before, Benoit was off by default: no one is left out now; leaving a man out is data, his
// line in a families.json "hidden" list, or his folder taken out). No Mercy Plus's themes and videos stay the operator's.
// Changed for new features (Ultimate No Mercy) -- folderdata, 2026-11-26 (decision: no option to turn off a
// wrestler): a value an older version kept in the settings for a wrestler is not even read now (it used to be, for a log
// line), and nothing can set one: who is in is his folder (deleted: removed) and his source game (arcade_roster_opt).
static void roster_opts_load(void) {
    nm_mode();   // (the migration first -- the controller read can ask before the settings load)
    for (int k = 0; k < ROSTER_OPTS; k++) roster_opt[k] = roster_live[k] = 1;
    // (No Mercy Plus's themes and videos: not a wrestler -- still the player's, the settings menu's SOUND page)
    roster_opt[RO_MEDIA] = roster_live[RO_MEDIA] = plat_config(roster_opt_key[RO_MEDIA], roster_opt_def[RO_MEDIA]) != 0;
    roster_opt_loaded = 1;
}
static void load_settings(void) {
    nm_mode();                                   // (the one-time migration, and the mode latched: settings_migrate)
    // F2's GAME MODE row shows the option as saved (EXIT WITHOUT SAVING comes back here: an unsaved change dropped);
    // the running mode stays what it was at start-up
    mode_next = (int)plat_config("game_mode", MODE_REGULAR) == MODE_ARCADE ? MODE_ARCADE : MODE_REGULAR;
    roster_opts_load();
    free_play = (int)plat_config("free_play", 0);
    continue_secs = (int)plat_config("continue_secs", 10);
    if (continue_secs < 5 || continue_secs > 30) continue_secs = 10;
    attract_demos = (int)plat_config("attract_demos", 1) != 0;
    fast_getup = (int)plat_config(mode_key("fast_getup", "fast_getup_regular"), 1) != 0;   // (per mode: W9)
    rr_cont_on = (int)plat_config(mode_key("rumble_continue_arcade", "rumble_continue_regular"), 1) != 0;
    short_menus = (int)plat_config(mode_key("short_menus_arcade", "short_menus_regular"), 1) != 0;
    splash_on = (int)plat_config(mode_key("splash_arcade", "splash_regular"), 1) != 0;
    attract_on = (int)plat_config(mode_key("attract_arcade", "attract_regular"), 1) != 0;
    rules_preset_on = (int)plat_config(mode_key("rumble_rules_arcade", "rumble_rules_regular"), 1) != 0;
    unlock_all = (int)plat_config("unlock_all", 1) != 0;
    rumble_ai = (int)plat_config("rumble_ai", 1) != 0;
    coin_sound = (int)plat_config("coin_sound", 1);
    if (coin_sound < 0 || coin_sound > COIN_SOUNDS) coin_sound = 1;
    titantron = (int)plat_config("titantron", 0) != 0;
    full_entrances = (int)plat_config("full_entrances", 1) != 0;
    tron_screens = (int)plat_config("titantron_screens", 1) != 0;
    tron_live = (int)plat_config("titantron_live", 1) != 0;
    pic_window = (int)plat_config("picture_window", 0); pic_shape = (int)plat_config("picture_shape", 0); pic_smooth = (int)plat_config("picture_smooth", 1) != 0;
    pic_limit = (int)plat_config("picture_limit", 0); pic_crt = (int)plat_config("picture_crt", 0); pic_hdr = (int)plat_config("picture_hdr", 0) != 0;
    picture_send();
    host_volume = (int)plat_config("main_volume", 100); host_rumble = (int)plat_config("rumble_strength", 25); host_deadzone = (int)plat_config("stick_deadzone", 5);
    host_send();
    rumble_no_women = (int)plat_config("rumble_no_women", 1) != 0;
    rumble_entrant_cam = (int)plat_config("rumble_entrant_cam", 0) != 0;   // (rrcam)
    rumble_ring_cam = (int)plat_config("rumble_ring_cam", 0) != 0;         // (rrcam)
    rumble_one_each = (int)plat_config("rumble_one_each", 1) != 0;
    custom_story = plat_config("custom_story", 1) != 0;
    merge_next = (int)plat_config("auto_merge", 0) != 0;               // (automerge: F2's MERGE SAME WRESTLERS, as saved)
    if (merge_running < 0) merge_running = merge_next;               // (what this run's families were made with: the start-up's)
    int swap = (int)plat_config("pad_swap", 0) != 0;
    if (swap != pad_swap) { plat_pad_swap(); pad_swap = swap; }
    selftest = (int)plat_config("selftest", 0) != 0;
    rumble_size = (int)plat_config("rumble_entrants", 15);
    if (rumble_size < 2 || rumble_size > 40) rumble_size = 15;
    lj_count = (int)plat_config("lumberjacks", 12);                // (lumberjack: F2 > LUMBERJACK MATCH; 12 since lumberjack2)
    if (lj_count < 2 || lj_count > NM_SLOTS_CAP - 2) lj_count = 12;
    lj_pick = (int)plat_config("lumberjack_pick", 0) != 0;            // (lumberjack2: RANDOM / SELECT)
    lj_variant = (int)plat_config("lumberjack_match", 0);             // (lumberjack2: ONE ON ONE / TRIPLE THREAT / TORNADO TAG)
    { extern int sv_size, sv_pick;                                      // (survivor, 2026-11-27: F2 > SURVIVOR SERIES, teams.c)
      sv_size = (int)plat_config("survivor_size", 4); if (sv_size < 2 || sv_size > 8) sv_size = 4;
      sv_pick = (int)plat_config("survivor_pick", 0) != 0;
      { extern int sv_pick_b; sv_pick_b = (int)plat_config("survivor_pick_b", 0) != 0; } }   // (round 6: team 2's own)
    { extern u32 sv_rules_word; extern int sv_rules_set;              // (svfix: a Survivor Series' own RULES, teams.c)
      sv_rules_set = (int)plat_config("survivor_rules_set", 0) != 0;
      sv_rules_word = (plat_config("survivor_rules_lo", 0) & 0xFFFFu) | (plat_config("survivor_rules_hi", 0) & 0xFFFFu) << 16; }
    if (lj_variant < 0 || lj_variant > 2) lj_variant = 0;
    rumble_interval = (int)plat_config("rumble_interval", 30);
    if (rumble_interval < 10 || rumble_interval > 120) rumble_interval = 30;
    rumble_start4 = (int)plat_config("rumble_start4", 0) != 0;   // (W10: a game-menu Rumble's start, 2 or 4 in the ring)
    menu_idle_secs = (int)plat_config("menu_idle_secs", 90);     // (W11)
    if (menu_idle_secs < 0 || menu_idle_secs > 300) menu_idle_secs = 90;
    menu_idle_secs -= menu_idle_secs % 30;
    rumble_ring = (int)plat_config("rumble_ring", 6);
    if (rumble_ring < 4 || rumble_ring > NM_SLOTS_CAP) rumble_ring = NM_SLOTS_CAP < 6 ? NM_SLOTS_CAP : 6;
    arcade_speed = (int)plat_config(mode_key("arcade_speed", "regular_speed"), 1) != 0;   // (GAME SPEED, per mode: W9)
    speed_boost = (int)plat_config("speed_boost", 15);
    if (speed_boost < 5 || speed_boost > 30) speed_boost = 15;
    speed_boost -= speed_boost % 5;
    comm_on = (int)plat_config("commentary", 1) != 0;
    ann_on = (int)plat_config("announcers", 1) != 0;
    {   // CONTROL MODE: 0 N64 (mod.toml's default, a new install's), 1 6-BUTTON
        u32 c = plat_config("controls", 0);
        arc_controls = c != 0;
        dbg_ctl_loaded = c + 1u;
    }
    qa_ctlmode = (int)plat_config("qa_ctlmode", 0) != 0;
    qa_ctlmap = (int)plat_config("qa_ctlmap", 0) != 0;
    comm_volume = (int)plat_config("commentary_volume", 80);
    if (comm_volume < 0 || comm_volume > 100) comm_volume = 80;
    comm_volume -= comm_volume % 10;
    comm_talk = (int)plat_config("commentary_talk", 2);
    if (comm_talk < 0 || comm_talk > 3) comm_talk = 2;
    // (2026-11-14, revfix -- Legends of WrestleMania dropped: no commentary-source choice; LINES FROM is gone from the
    //  operator menu and mod.toml. Always WWE '13's lines, the old default: the pack's WWE '13 rows only (Hollywood Hogan's ten
    //  clips among them), never its Legends rows, which an older pack still holds. A value an older version kept -- "Both"
    //  or "Legends" -- is not read. The pack itself is as it was.)
    comm_lines = 0;
    comm_splice = (int)plat_config("commentary_splice", 1) != 0;
    qa_on = (int)plat_config("qa_mode", 0);           // 1 a singles match, 2 a Royal Rumble
    qa_w[0] = (int)plat_config("qa_w1", 0); qa_w[1] = (int)plat_config("qa_w2", 0);
    qa_w[2] = (int)plat_config("qa_w3", 0); qa_w[3] = (int)plat_config("qa_w4", 0);
    qa_rules = (int)plat_config("qa_rules", 0) & 0x3F;
    qa_setup_flags = (u32)plat_config("qa_setup_flags", 0);
    qa_demo_set = (int)plat_config("qa_demo_set", 1); if (qa_demo_set < 0 || qa_demo_set > 8 || qa_demo_set == 5) qa_demo_set = 1;
    qa_c[0] = (int)plat_config("qa_c1", 0) & 3; qa_c[1] = (int)plat_config("qa_c2", 0) & 3;
    qa_c[2] = (int)plat_config("qa_c3", 0) & 3; qa_c[3] = (int)plat_config("qa_c4", 0) & 3;
    qa_arena = (int)plat_config("qa_arena", 0);
    qa_arena2 = (int)plat_config("qa_arena2", 0);       // (QA: the arena of the second match on; 0 qa_arena's)
    qa_ringstage = (int)plat_config("qa_ringstage", 0);  // (QA: state.csv bs_* = the area, slot 0's and 1's lift; 2: the men put in the aisle: the exe's native_ringstage.cpp)
    qa_walls = (int)plat_config("qa_walls", 0);         // (QA: state.csv bs_* = the arena's walls, arena_ring.c)
    qa_ctl[0] = (int)plat_config("qa_ctl1", 0); qa_ctl[1] = (int)plat_config("qa_ctl2", 0);
    qa_ctl[2] = (int)plat_config("qa_ctl3", 0); qa_ctl[3] = (int)plat_config("qa_ctl4", 0);
    qa_special = (int)plat_config("qa_special", 0);
    qa_over_wait = (int)plat_config("qa_over_wait", 2);
    qa_matches = (int)plat_config("qa_matches", 0);
    qa_fslot = qa_on ? (int)plat_config("qa_fslot", 0) : 0;
    qa_bs = qa_on == 2 ? (int)plat_config("qa_bsuplex", 0) : 0;
    qa_rr_ports = qa_on == 2 ? (int)plat_config("qa_rr_ports", 0) : 0;
    qa_rr_folders = qa_on == 2 ? (int)plat_config("qa_rr_folders", 0) : 0;
    qa_rr_first = qa_on == 2 ? (int)plat_config("qa_rr_first", 0) : 0;
    qa_rr_out = qa_on == 2 ? (int)plat_config("qa_rr_out", 0) : 0;
    qa_rr_out_after = qa_on == 2 ? (int)plat_config("qa_rr_out_after", 0) : 0;
    qa_rr_ring = qa_on == 2 ? (int)plat_config("qa_rr_ring", 0) : 0;
    qa_extras = qa_on == 1 ? (int)plat_config("qa_extras", 0) : 0;   // (any32: slots.c)
    qa_extras_rule = (int)plat_config("qa_extras_rule", 0);
    qa_extras_wait = (int)plat_config("qa_extras_wait", 0);
    qa_lumberjacks = qa_on == 1 ? (int)plat_config("qa_lumberjacks", 0) : 0;   // (lumberjack: lumberjack.c)
    qa_survivor = qa_on == 1 ? (int)plat_config("qa_survivor", 0) : 0;   // (survivor: teams.c)
    qa_sv_elim = (int)plat_config("qa_sv_elim", 0);
    { extern int teams_trace; teams_trace = qa_survivor ? 1 : 0; }
    { extern int qa_sv_p1; qa_sv_p1 = (int)plat_config("qa_sv_p1", 0); }   // (survivor round 2: player 1 plays -- teams.c teams_qa_pad)
    qa_sv_menu = (int)plat_config("qa_sv_menu", 0);
    qa_sv_size = (int)plat_config("qa_sv_size", 0); qa_sv_mask = (int)plat_config("qa_sv_mask", 0);   // (survivor round 6)
    qa_m7_walk = (int)plat_config("qa_m7_walk", 0); qa_m7_key = (int)plat_config("qa_m7_key", 0);       // (svladder)
    qa_m7_row = (int)plat_config("qa_m7_row", 0);
    qa_sv_rules_co = (int)plat_config("qa_sv_rules_co", 0);           // (svfix: COUNT OUT chosen on the RULES page)
    { extern int qa_sv_taunt_stock; qa_sv_taunt_stock = (int)plat_config("qa_sv_taunt_stock", 0); }   // (svfix: the taunts as the game chooses them)
    { extern int qa_tag_reach; qa_tag_reach = (int)plat_config("qa_tag_reach", 0); }   // (svfix: player 1 tags by reach, teams.c)
    qa_sameperson = (int)plat_config("qa_sameperson", 0);              // (sameperson: the draws' QA measure, qa_state)
    { extern int qa_apron; qa_apron = (int)plat_config("qa_apron", 0); }   // (apronaudit: the apron men and the ropes, teams.c apron_audit_*)
    qa_tl_state = (int)plat_config("qa_tl_state", 0);                  // (survivor round 7: the target lists' measure in any match, qa_state)                       // (survivor round 3: the menus driven -- 1 Regular, 2 Arcade)
    { extern int teams_trace; if (qa_sv_menu) teams_trace = 1; }
    // (lumberjack2: read whatever the QA mode -- the menu drivers, qa_reg / qa_versus, run with qa_on 0, as qa_reg itself is
    //  read; every default is 0 = nothing. b5's select run lost its picks and its brawl rate to "qa_on ? ...")
    qa_lj_out = (int)plat_config("qa_lj_out", 0);
    qa_lj_esc = (int)plat_config("qa_lj_esc", 0);
    qa_lj_brawl = (int)plat_config("qa_lj_brawl", 0) - 1;               // (0: the match's own 10%; 1 + percent)
    qa_lj_p1 = (int)plat_config("qa_lj_p1", 0);
    qa_lj_menu = (int)plat_config("qa_lj_menu", 0);                      // (ljround8: the Regular driver's Lumberjack type)                          // (lumberjack4: player 1 played at his controller)
    qa_lj_trace = (int)plat_config("qa_lj_trace", 0);                    // (lumberjack5: the game's log traces, lumberjack.c qa_trace)
    { extern int qa_lj_behind; qa_lj_behind = (int)plat_config("qa_lj_behind", 0); }   // (lumberjack5: grabs from behind, QA)
    { extern int qa_lj_set; qa_lj_set = (int)plat_config("qa_lj_set", 0); }             // (ljtwitch: the 11-23 play-test twelve, QA)
    { extern int qa_lj_cam[4]; static const char* const k[4] = { "qa_lj_camx", "qa_lj_camy", "qa_lj_camin", "qa_lj_gap" };   // (lumberjack5: the intro's camera, tried)
      for (int i = 0; i < 4; i++) qa_lj_cam[i] = (int)plat_config(k[i], 0); }
    qa_camprobe = qa_on ? (int)plat_config("qa_camprobe", 0) : 0;        // (guestref: the match camera in lj_a .. lj_e)
    qa_gr_p1 = qa_on ? (int)plat_config("qa_gr_p1", 0) : 0;              // (guestref: player 1 played at his controller, guestref.c)
    { extern int qa_gr_taunt; qa_gr_taunt = qa_on ? (int)plat_config("qa_gr_taunt", 0) : 0; }   // (revreview: and taunts, guestref.c)
    for (int i = 0; i < 4; i++) { static const char* const k[4] = { "qa_lj_w1", "qa_lj_w2", "qa_lj_w3", "qa_lj_w4" }; qa_lj_w[i] = (int)plat_config(k[i], 0); }
    qa_void_off = qa_on ? (int)plat_config("qa_void_off", 0) : 0;
    qa_area_trace = qa_on ? (int)plat_config("qa_area_trace", 0) : 0;   // (ljround9: the game's log traces every man's place bits, qa_area_trace_step)
    qa_outfight = qa_on ? (int)plat_config("qa_outfight", 0) : 0; qa_of_a = (int)plat_config("qa_of_a", 0); qa_of_b = (int)plat_config("qa_of_b", 1); qa_of_stage = (int)plat_config("qa_of_stage", 0); qa_of_wx = (int)plat_config("qa_of_wx", 0);   // (ljround9: qa_outfight_step)
    qa_rr_ring_first = qa_on == 2 ? (int)plat_config("qa_rr_ring_first", 0) : 0;
    qa_watch[0] = qa_on == 2 ? (u32)plat_config("qa_watch1", 0) : 0;
    qa_watch[1] = qa_on == 2 ? (u32)plat_config("qa_watch2", 0) : 0;
    qa_table = qa_on == 1 ? (int)plat_config("qa_table", 0) : 0;
    qa_headgrab = qa_on == 1 ? (int)plat_config("qa_headgrab", 0) : 0;
    qa_pspecial = qa_on == 1 ? (int)plat_config("qa_pspecial", 0) : 0;
    qa_p2 = (int)plat_config("qa_p2", 0);
    qa_p2_after_op = (int)plat_config("qa_p2_after_op", 0);
    qa_story = (int)plat_config("qa_story", 0);
    qa_versus = qa_on ? 0 : (int)plat_config("qa_versus", 0);
    qa_versus_p2 = qa_versus ? (int)plat_config("qa_versus_p2", 0) : 0;
    qa_variant = (int)plat_config("qa_variant", 0);
    if (qa_variant & 1) { const int t = (int)plat_config("qa_variant_tour", 0); qv_tour = (t > 0 ? t : 8) + 2; }   // (2026-11-14, families)
    if (qa_variant & 8) { extern u16 variant_qa_random; variant_qa_random = 0x0003; qv_random = 8; }
    { extern u32 dbg_tron_any; dbg_tron_any = qa_on ? plat_config("qa_tron", 0) : 0; }   // (tron.c: the screen's mode forced)
    // (qa_table 2, qa_ann_stand, qa_ann_nan, qa_no_zbuf: JR and King's QA options, read by the exe -- native_announce.cpp)
    {   // a scenario's camera (qa_camera.c qa_camera_mul): on, then the eye and the point looked at, each option
        // the coordinate + 3000 (the options are unsigned)
        extern float qa_cam[7];
        static const char* const k[7] = { "qa_cam", "qa_cam_ex", "qa_cam_ey", "qa_cam_ez", "qa_cam_ax", "qa_cam_ay", "qa_cam_az" };
        qa_cam[0] = qa_on && plat_config(k[0], 0) ? 1.0f : 0.0f;
        qa_cam_from = qa_on ? (int)plat_config(k[0], 0) - 1 : 0;   // (more than 1: on from that many seconds into the match --
                                                                   //  the game's own cameras till then, tron.c's sided pieces)
        for (int i = 1; i < 7; i++) qa_cam[i] = (float)((s32)plat_config(k[i], 3000) - 3000);
    }
    qa_op = qa_on || qa_story ? (int)plat_config("qa_op", 0) : 0; qa_op_at = (int)plat_config("qa_op_at", 0);
    qa_bind_row = qa_on ? (int)plat_config("qa_bind_row", 0) : 0;
    dbg_list_label = qa_on ? (int)plat_config("qa_list_dbg", 0) : 0;
    qa_ffrom = (int)plat_config("qa_ffrom", 0); qa_fto = (int)plat_config("qa_fto", 0); qa_fas = (int)plat_config("qa_fas", 0); qa_fcycle = (int)plat_config("qa_fcycle", 0); qa_fsub = (int)plat_config("qa_fsub", 0);
    qa_animcols = qa_on ? (int)plat_config("qa_animcols", 0) : 0;   // (revreview)
    qa_modes = (int)plat_config("qa_modes", 0) != 0;   // (QA: the modes' state in state.csv's bs_* columns -- qa_state)
    qa_reg = (int)plat_config("qa_reg", 0);            // (QA: Regular's own menus driven -- qa_regular_frame)
    qa_reg_right = (int)plat_config("qa_reg_right", 0); // (QA: RIGHT presses on the Rumble's NUMBER page -- qa_regular_rumble)
    qa_reg_order = (int)plat_config("qa_reg_order", 0);  // (QA: the ORDER page's row, 1.. the rows shown; 0 Random)
    qa_reg_player = (int)plat_config("qa_reg_player", 0);   // (QA: the Rumble's PLAYER row -- 1 the computer's only, 2 players 1 and 2)
    qa_out_p[0] = (int)plat_config("qa_out_p1", 0); qa_out_p[1] = (int)plat_config("qa_out_p2", 0);   // (QA: the players put out)
    qa_rr_credits = (int)plat_config("qa_rr_credits", 0);   // (QA, qa_mode 2: credits instead of free play)
    qa_st_own = (int)plat_config("qa_st_own", 0);           // (QA: the game's own World Heavyweight story -- champloss)
    qa_st_result = (int)plat_config("qa_st_result", 0);     // (QA: its matches won / lost by the player, forced)
    qa_st_no = (int)plat_config("qa_st_no", 0);             // (QA: its Retry? answered No -- storyloop)
    qa_st_p1 = (int)plat_config("qa_st_p1", 0);             // (QA: its matches played by player 1 -- storyloop)
    qa_st_row = (int)plat_config("qa_st_row", 0);           // (QA: qa_story 4's championship row -- storyloop)
    if (qa_st_row < 0 || qa_st_row > 6) qa_st_row = 0;
    if (qa_st_p1 && !qa_gr_p1) qa_gr_p1 = 4;                // (player 1 at his controller: guestref.c's competitor)
    settings_loaded = 1;
}

// The operator's settings are kept: the next power-on starts with them (the mod's options, plat_config_set).
static void save_settings(void) {
    plat_config_set("game_mode", (u32)mode_next);   // (F2's GAME MODE: from the next start-up -- the running mode stays)
    plat_config_set("free_play", (u32)free_play);
    plat_config_set("continue_secs", (u32)continue_secs);
    plat_config_set("attract_demos", (u32)attract_demos);
    plat_config_set(mode_key("fast_getup", "fast_getup_regular"), (u32)fast_getup);     // (the running mode's: W9)
    plat_config_set(mode_key("rumble_continue_arcade", "rumble_continue_regular"), (u32)rr_cont_on);
    plat_config_set(mode_key("short_menus_arcade", "short_menus_regular"), (u32)short_menus);
    plat_config_set(mode_key("splash_arcade", "splash_regular"), (u32)splash_on);
    plat_config_set(mode_key("attract_arcade", "attract_regular"), (u32)attract_on);
    plat_config_set(mode_key("rumble_rules_arcade", "rumble_rules_regular"), (u32)rules_preset_on);
    plat_config_set("unlock_all", (u32)unlock_all);
    plat_config_set("rumble_ai", (u32)rumble_ai);
    plat_config_set("coin_sound", (u32)coin_sound);
    plat_config_set("titantron", (u32)titantron);
    plat_config_set("full_entrances", (u32)full_entrances);
    plat_config_set("titantron_screens", (u32)tron_screens);
    plat_config_set("titantron_live", (u32)tron_live);
    plat_config_set("picture_window", (u32)pic_window); plat_config_set("picture_shape", (u32)pic_shape); plat_config_set("picture_smooth", (u32)pic_smooth);
    plat_config_set("main_volume", (u32)host_volume); plat_config_set("rumble_strength", (u32)host_rumble); plat_config_set("stick_deadzone", (u32)host_deadzone);
    plat_config_set("picture_limit", (u32)pic_limit); plat_config_set("picture_crt", (u32)pic_crt); plat_config_set("picture_hdr", (u32)pic_hdr);
    plat_config_set("rumble_entrants", (u32)rumble_size);
    plat_config_set("lumberjacks", (u32)lj_count);
    plat_config_set("lumberjack_pick", (u32)lj_pick); plat_config_set("lumberjack_match", (u32)lj_variant);
    { extern int sv_size, sv_pick, sv_pick_b; plat_config_set("survivor_size", (u32)sv_size); plat_config_set("survivor_pick", (u32)sv_pick);
      plat_config_set("survivor_pick_b", (u32)sv_pick_b); }   // (survivor; round 6: each team its own PICKED)
    { extern u32 sv_rules_word; extern int sv_rules_set; if (sv_rules_set) {   // (svfix: a Survivor Series' own RULES)
      plat_config_set("survivor_rules_lo", sv_rules_word & 0xFFFFu); plat_config_set("survivor_rules_hi", sv_rules_word >> 16); plat_config_set("survivor_rules_set", 1); } }
    plat_config_set("rumble_interval", (u32)rumble_interval);
    plat_config_set("rumble_ring", (u32)rumble_ring);
    plat_config_set("rumble_start4", (u32)rumble_start4);
    plat_config_set("menu_idle_secs", (u32)menu_idle_secs);
    plat_config_set(mode_key("arcade_speed", "regular_speed"), (u32)arcade_speed);
    plat_config_set("speed_boost", (u32)speed_boost);
    plat_config_set("rumble_no_women", (u32)rumble_no_women);
    plat_config_set("rumble_entrant_cam", (u32)rumble_entrant_cam);   // (rrcam)
    plat_config_set("rumble_ring_cam", (u32)rumble_ring_cam);         // (rrcam)
    plat_config_set("custom_story", (u32)custom_story);
    plat_config_set("auto_merge", (u32)merge_next);   // (automerge: MERGE SAME WRESTLERS -- from the next start-up, as GAME MODE)
    plat_config_set("pad_swap", (u32)pad_swap);
    plat_config_set("commentary", (u32)comm_on);
    plat_config_set("announcers", (u32)ann_on);
    plat_config_set("controls", (u32)arc_controls);
    dbg_ctl_saved = plat_config("controls", 9) + 1u; dbg_ctl_saves++;   // (QA: what the settings hold now)
    plat_config_set("commentary_volume", (u32)comm_volume);
    plat_config_set("commentary_talk", (u32)comm_talk);
    plat_config_set("commentary_splice", (u32)comm_splice);
    // (2026-11-14, revfix: the roster's options are not the operator's any more -- not written, an old value stays unread;
    //  but No Mercy Plus's themes and videos, which is no wrestler's)
    plat_config_set(roster_opt_key[RO_MEDIA], (u32)roster_opt[RO_MEDIA]);
}
// The operator menu's RESTORE FACTORY SETTINGS (GAME MODE is left as it is: restoring the settings shouldn't turn a
// cabinet into the home game at its next start-up, or the other way round -- it is chosen on its own row)
static void factory_settings(void) {
    host_volume = 100; host_rumble = 25; host_deadzone = 5;
    pic_window = 0; pic_shape = 0; pic_smooth = 1; pic_limit = 0; pic_crt = 0; pic_hdr = 0;
    free_play = 0; continue_secs = 10; attract_demos = 1; fast_getup = 1; titantron = 0; full_entrances = 1; tron_screens = 1; tron_live = 1; unlock_all = 1; coin_sound = 1; rumble_ai = 1;
    rumble_size = 15; rumble_interval = 30; rumble_ring = NM_SLOTS_CAP < 6 ? NM_SLOTS_CAP : 6; arcade_speed = 1; speed_boost = 15; rumble_no_women = 1; rumble_one_each = 1;
    rumble_entrant_cam = 0; rumble_ring_cam = 0;      // (rrcam: the game's own cameras)
    lj_count = 12; lj_pick = 0; lj_variant = 0;
    { extern int sv_size, sv_pick, sv_pick_b; sv_size = 4; sv_pick = 0; sv_pick_b = 0; }   // (survivor)
    custom_story = 1;
    merge_next = 0;                                   // (automerge: MERGE SAME WRESTLERS off, the game's own boxes)
    comm_on = 1; comm_volume = 80; comm_talk = 2; comm_lines = 0; comm_splice = 1; ann_on = 1; arc_controls = 0;
    if (pad_swap) { plat_pad_swap(); pad_swap = 0; }
    roster_opt[RO_MEDIA] = roster_opt_def[RO_MEDIA];   // (folderdata: the one roster option left -- no wrestler has one)
    // (the per-mode toggles: the running mode's factory values -- ON in Arcade, OFF in Regular; splash and attract ON)
    int arc = nm_arcade();
    arcade_speed = arc; fast_getup = arc; rr_cont_on = arc; short_menus = arc; rules_preset_on = arc;
    splash_on = 1; attract_on = 1;
    rumble_start4 = 0; menu_idle_secs = 90;
}
#endif

// ---- game state helpers --------------------------------------------------------------------
#ifdef ARCADE_TEST
static int title_loaded(void) { return RD32(SIG_TITLE_ADDR) == SIG_TITLE; }
static int in_menus(void) { return title_loaded() && RDS32(NM_MODE) == 0; }
static int on_title(void) { return in_menus() && RDS16(NM_SCREEN) == SCR_TITLE; }
static int intro_running(void) {
    return RD32(SIG_INTRO_ADDR) == SIG_INTRO && RDS32(NM_MODE) == 0 && RDS32(NM_INTRO_SCENE) == 0 &&
           RDS32(NM_INTRO_SKIPPABLE) != 0;
}
static int match_running(void) { return RDS32(NM_MODE) == -2 && RD16(NM_MATCH_FRAMES) != 0xFFFF; }
static int nobody_playing(void) { return !active[0] && !active[1]; }
static int active_any(void) { return active[0] || active[1]; }
#endif

// A roster option as the game has it now: the operator's from when nobody is playing and the operator menu is
// closed (a game in progress keeps its roster).
#ifndef ARCADE_TEST
int arcade_roster_opt(int i) { logic_settings_share(); return plat_logic_roster_opt(i); }
void arcade_roster_service(int on) { logic_settings_share(); plat_logic_roster_service(on); }
#else
static const u8 ro_bank_base[ROSTER_BANKS_N] = { RO_BRET, RO_SAVAGE, RO_SSTEINER, RO_BOOKER, RO_STEVIE, RO_REY };
// Between games (W7, 2026-11-07): Arcade -- nobody has paid; Regular, which has no paying players -- the title or a main
// menu page (Multi Play, Single Play, Options) is up: never in a select, a match or the pages leading to one.
static int between_games(void) {
    if (nm_arcade()) return nobody_playing();
    if (!in_menus()) return 0;
    s16 scr = RDS16(NM_SCREEN);
    return scr == SCR_TITLE || scr == SCR_MULTIPLAY || scr == SCR_SINGLEPLAY || scr == SCR_COMMISSIONER;
}
int arcade_roster_opt(int i) {
    if (i >= RO_BANK0 && i < RO_BANK0 + ROSTER_BANKS_N) i = ro_bank_base[i - RO_BANK0];   // (a second ID: his base's option)
    if (!roster_opt_loaded) roster_opts_load();
    // (folderdata 2026-11-26: only No Mercy Plus's themes and videos follow the settings -- a wrestler is in whenever his
    //  source game is, below: there is no switch for him)
    if (i != RO_MEDIA) roster_live[i] = 1;
    else if (!op_open && between_games()) roster_live[i] = roster_opt[i];
    // (firstrun 2026-11-17) Without the built-in extras (extras.c: a first start that had only the No Mercy ROM) none of them
    // is in, whatever the options say: no added Superstar, no No Mercy Plus themes and videos -- the game's own roster. With
    // them (every build of the mod) the options as they always were.
    // (phase3 2026-11-19) an added Superstar whose source game the player hasn't: not in, whatever the options say.
    // (nmplus 2026-11-19) One that needs no other game is in with any ROMs, the extras or none. (content2 2026-11-19: Big
    // Show needs No Mercy Plus again -- extras.c -- so without it he is off: Benoit's box, the game's own Story Mode.)
    const u32 need = arcade_ro_needs(i);
    if (need && !arcade_extras_has(need)) return 0;   // (2026-11-19, roster: RO_BENOIT is never asked -- Benoit is always in)
    return roster_live[i];
}
// The roster as the game has it, each frame (the controller read; with the arcade off: the game's own):
// Big Show in Benoit's box; the new Superstars, each on or off; Chris Benoit -- in his own box
// without Big Show, among the new Superstars with him (roster.c ext 4; since 2026-11-19 always in: no option, his box
// never taken off -- a player leaves him out by families.json "hidden" or select_pages.json); No Mercy Plus's themes
// and videos.
void arcade_roster_service(int on) {
    int bs = on && arcade_roster_opt(RO_BIG_SHOW), media = on && arcade_roster_opt(RO_MEDIA);
    u64 mask = 0;   // (a u64: one bit per late Superstar from bit 6 -- 29 of them since ports4)
    for (int k = 0; k < 4; k++) if (on && arcade_roster_opt(RO_EXT0 + k)) mask |= 1u << k;
    for (int k = 0; k < ROSTER_LATE_N; k++) if (on && arcade_roster_opt(RO_JARRETT + k)) mask |= (u64)ROSTER_EXT_JARRETT << k;
    bigshow_frame(bs);
    media_frame(on, bs, media, (u32)(mask >> 6) & 0xFu);   // (media.c reads the first four's: CT_SONG_LATE_N; ROSTER_EXT_JARRETT is bit 6)
    roster_frame(mask, media);
    { void roster_menus_frame(void); if (in_menus()) roster_menus_frame(); }   // (staging seats: the select's window, 2026-11-13)
}
#endif
#ifdef ARCADE_TEST
static int is_select(s16 scr) { return scr == SCR_SELECT || scr == SCR_SELECT2; }
static int is_main_page(s16 scr) {
    return scr == SCR_TITLE || scr == SCR_MULTIPLAY || scr == SCR_SINGLEPLAY || scr == SCR_COMMISSIONER ||
           scr == SCR_CHAMPIONSHIP;
}

static int pay(void) {
    if (free_play) return 1;
    if (credits <= 0) return 0;
    credits--;
    credit_flash = 180;
    return 1;
}
static int can_start(void) { return free_play || credits > 0; }

// ---- the menus' own code ---------------------------------------------------------------------
static u32 menu_record(int screen) { return NM_MENU_RECORDS + (u32)screen * NM_MENU_STRIDE; }
#endif

// A screen change exactly as the menus' main loop makes it (func_80111158, 0x80112134..0x801122F4):
// the new screen's set-up from the loop's switch (table 0x80154918), then the screen number.
// The pages that need wrestlers loaded (the superstar select 26 / 27, the match card 25, the story's
// chapter card 23, and 8) aren't switched to directly: as the main loop does when a choice leads
// there (0x80111E8C..0x80111F30, 0x801120D4), the page is readied, the sequencer's loading step
// (0x71: it loads the 3D wrestlers, shows screen 41, then opens the page) is given the page to open.
#define NM_PAGE_PENDING  0x801581C0u   // s16: the page the loading step opens
#define SEQ_LOAD_PAGE    0x71
#define SFX_MENU_CONFIRM 0x402
int dbg_no_load_route;
#ifdef ARCADE_TEST
static int menus_loading(void) {
    if (dbg_no_load_route) return 0;
    s32 st = RDS32(NM_SCENE_STEP); return st == SEQ_LOAD_PAGE || st == SEQ_LOAD_PAGE + 1; }
#endif
#ifndef ARCADE_TEST
#else
static void menu_change(int next) {
    s16 cur = RDS16(NM_SCREEN);
    if (next < 0 || next == cur) return;
    if (!dbg_no_load_route && RDS16(NM_SCREEN_CHANGED) != 0 && (next == 8 || next == 23 || next == 25 || next == 26 || next == 27)) {
        if (next == 25) plat_game_call(GF_INIT_25, 1, 0, 0);
        if (next == 26 || next == 27) plat_game_call(GF_SELECT_INIT, (u32)next, 1, 0);
        RDS16(NM_PAGE_PENDING) = (s16)next;
        RDS32(NM_SCENE_STEP) = SEQ_LOAD_PAGE;
        if (sfx_pending < 0) sfx_pending = SFX_MENU_CONFIRM;   // (played from the controller hook)
        return;
    }
    u32 rec_cur = menu_record(cur), rec_next = menu_record(next);
    if (RDS16(NM_SCREEN_CHANGED) != 0 && (u32)(next - 2) < 0x29u) {
        switch (next) {
        case 2: case 3: case 4:
            plat_game_call(GF_PAGE_INIT, (u32)next, 0, 0);
            RD16(0x8015832Cu) = 0;
            break;
        case 7: plat_game_call(GF_EXH_INIT, 0, 0, 0); break;
        case 5:
            plat_game_call(GF_INIT_5, 0, 0, 0);
            RD16(rec_cur + 0xA) = 0;
            RD32(0x80106470u) = 0;
            break;
        case 14: plat_game_call(GF_INIT_14, 0, 0, 0); break;
        case 26: case 27: plat_game_call(GF_SELECT_INIT, (u32)next, 0, 0); break;
        case 17: {
            plat_game_call(GF_INIT_17, 0, 0, 0);
            u32 v = RD8(0x800A946Cu);
            RD32(0x80158340u) = v;
            plat_game_call(GF_80003714, v == 0 ? 1u : 0u, 0, 0);
            break;
        }
        case 37: {
            u32 items = RD32(rec_next + 0x14);
            if (RDS16(0x800BD5AAu) == 0) RD16(items + 0x1E2) |= 1;
            else RD16(items + 0x1E2) &= 0xFFF0;
            break;
        }
        case 21: plat_game_call(GF_INIT_21, 0, 0, 0); break;
        case 20: plat_game_call(GF_INIT_20, 0, 0, 0); break;
        case 33: plat_game_call(GF_INIT_33, 0, 0, 0); break;
        case 34: plat_game_call(GF_INIT_34, 0, 0, 0); break;
        case 25:
            plat_game_call(GF_INIT_25, 1, 0, 0);
            RD32(0x800A10D4u) = 0;
            break;
        case 22: plat_game_call(GF_INIT_22, 0, 0, 0); break;
        case 42: RD16(0x8015B694u) = 0; break;
        default: break;
        }
    }
    RDS16(NM_SCREEN) = (s16)next;
}

// Choosing a menu item as the menus do when it's confirmed (func_80110C20): its action word goes
// through the action interpreter, which sets up what the choice means and names the next screen.
static int menu_choose(int screen, int item_index, int action) {
    u32 rec = menu_record(screen);
    u32 items = RD32(rec + 0x14);
    if (!GAME_PTR(items)) {     // that page was never built: build it
        if (screen >= 2 && screen <= 4) plat_game_call(GF_PAGE_INIT, (u32)screen, 0, 0);
        items = RD32(rec + 0x14);
        if (!GAME_PTR(items)) return -1;
    }
    u32 item = items + (u32)item_index * 0x88u;
    int next = plat_game_call(GF_ACTION, (u32)action, rec, item);
    RDS16(NM_SCREEN_CHANGED) = 1;
    if (next >= 0 && next < 0x40) menu_change(next);
    return next;
}

// An item of the screen showing (index < 0: the one under the cursor), confirmed with the action
// its definition carries.
// (a row's definition is the game's, or -- the story's chapter card's, moved for the championship list's Versus row,
// champ_versus_defs -- in the mod's memory, 0x81000000 on)
static int def_ptr(u32 p) { return (GAME_PTR(p)) || 0; }
static int menu_confirm(int screen, int index) {
    u32 rec = menu_record(screen);
    u32 items = RD32(rec + 0x14);
    if (!GAME_PTR(items)) return -1;
    int cursor = index < 0 ? RD8(rec + 5) : index;
    u32 def = RD32(items + (u32)cursor * 0x88u + 0x64);
    if (!def_ptr(def)) return -1;
    return menu_choose(screen, cursor, RD16(def + 0x12));
}

// The page's item that does an action (the first one), chosen.
static int menu_choose_action(int screen, int action) {
    u32 items = RD32(menu_record(screen) + 0x14);
    if (!GAME_PTR(items)) return -1;
    for (int i = 0; i < 16; i++) {
        u32 def = RD32(items + (u32)i * 0x88u + 0x64);
        if (!def_ptr(def)) return -1;
        if (RD16(def + 0x12) == (u16)action) return menu_choose(screen, i, action);
    }
    return -1;
}
#endif

int dbg_sel_screen, dbg_sel_item, dbg_sel_action, dbg_sel_result;
u32 dbg_rr_next;                 // tests: the Rumble results table's automatic Next (QA_STATE + 0x240)
u32 dbg_op_done;                 // tests: QUIT MATCH / RESET TO TITLE done

int dbg_keep_voice;



// ---- the Exhibition (Versus) pages: no BELT tab --------------------------------------------------------
// The tab bars (MATCH / PLAYER / ARENA / RULES / BELT, and the other modes' sets) are a table in the
// menus' data: 0x34-byte entries { char name[0x1C]; s32 ?; s32 x; s32 screen; ... }. The BELT
// (title match) tab is moved off the bar before a page builds it.
#define NM_TAB_TABLE      0x80149900u
#define NM_TAB_TABLE_END  0x80149E00u
// (Arcade only, 2026-11-07: Regular keeps the game's title matches -- the BELT tab stays on every bar there)
#ifndef ARCADE_TEST
#else
static void tabs_without_belt(void) {
    if (!nm_arcade() || !title_loaded()) return;
    for (u32 a = NM_TAB_TABLE; a < NM_TAB_TABLE_END; a += 4) {
        if (RD32(a) != 0x42454C54u || RD8(a + 4) != 0) continue;           // "BELT\0"
        if (RDS32(a + 0x24) != 12) continue;                               // (its page: 12)
        RDS32(a + 0x20) = 0x400;                                           // x: off the bar
    }
}
#endif

// ---- single-player Royal Rumble ----------------------------------------------------------------------
// The championship list has an eighth row, hidden (the Game Boy Color link-up, label 0x8517,
// action 0x428), in the free spot under Light Heavyweight. The arcade shows it as "Royal Rumble"
// (the Multi Play page's label, 0x8502). Choosing it sets the game's Royal Rumble up the way an
// arcade operator would have it (rr_open): no ORDER / NUMBER / PLAYER / ARENA / RULES pages, the
// Superstar Select with the player's pick only, and the match straight after it.
#define CHAMP_FREE_ROW     7
#define CHAMP_FREE_DEF     0x8014C06Eu   // that row's definition: label id +0xA, action +0x12
#define LABEL_GBC          0x8517
#define LABEL_ROYAL_RUMBLE 0x8502
#define ACT_GBC            0x0428
#define ACT_ROYAL_RUMBLE   0x0404
#define CONTEXT_RUMBLE     1
static u16 inject_bits;                  // a press for the game's controller 1 (from the pad hook)
static int inject_frames;
#ifdef ARCADE_TEST
static void inject_press(u16 bits) { inject_bits = bits; inject_frames = 3; }
#endif

static int list_on;
// (Arcade only, 2026-11-07: Regular plays the Rumble from Multi Play, the GBC row stays the game's hidden row)
#ifndef ARCADE_TEST
#else
static void champ_rumble_slot(void) {
    if (!nm_arcade() || !in_menus() || RDS16(NM_SCREEN) != SCR_CHAMPIONSHIP || list_on) return;
    u32 d = CHAMP_FREE_DEF;
    if (RD16(d + 0xA) == LABEL_GBC) RD16(d + 0xA) = LABEL_ROYAL_RUMBLE;   // (its action stays: the arcade takes the row)
    if (RD16(d + 0xA) != LABEL_ROYAL_RUMBLE) return;
    u32 items = RD32(menu_record(SCR_CHAMPIONSHIP) + 0x14);
    if (!GAME_PTR(items)) return;
    u32 row = items + CHAMP_FREE_ROW * 0x88u;
    if (RD32(row + 0x64) != d) return;
    RD16(row + 0x60) = LABEL_ROYAL_RUMBLE;
    if (RD8(row + 0x4B)) { RD8(row + 0x4B) = 0; RD8(row + 0x56) = 0xFF; RD8(row + 0x57) = 0x80; }
}
#endif
// ---- Survival: a row of the championship list -------------------------------------------------------
// The game's Survival (Single Play's second item: four in the ring, a new CPU Superstar in for each
// one put out, until the player is) gets the championship list's ninth place, under Royal Rumble.
// The list's "Complete" box (how much of Story Mode the save has done) is made that row: its
// definition (0x16 bytes: x, y, 0x0400, up / down / left / right, label, 0, style, -1, action) is
// changed while the menus' data is loaded, before the page is built. Choosing it starts Survival
// the menus' own way (Single Play's item), its ARENA and RULES pages go by at once, then the
// Superstar Select and the match.
#define CHAMP_SURV_ROW   9
#define CHAMP_SURV_DEF   0x8014C09Au   // the "Complete" box's definition
#define CHAMP_TAG_DEF    0x8014BFEAu   // Tag Team's (row 1: above it, Royal Rumble's wrapped round)
#define LABEL_COMPLETE   0x8519
#define LABEL_SURVIVAL   0x850A        // (Single Play's label)
#define ACT_SURVIVAL     0x0403
#define SINGLEPLAY_SURVIVAL 1
static int sv_open_pending;              // the player chose the Survival row (from the pad hook)
static int sv_setup;                     // its ARENA / RULES pages are on their way
// (Arcade only, 2026-11-07: Regular plays Survival from Single Play, the Complete box stays the game's. Until now this
// ran at every overlay load even with the arcade off: a disabled install's list had a dead Survival row, ACT_GBC.)
#ifndef ARCADE_TEST
#else
static void champ_survival_defs(void) {
    if (!nm_arcade() || !title_loaded()) return;
    u32 d = CHAMP_SURV_DEF;
    if (RD16(d + 0xA) != LABEL_COMPLETE || (RD16(CHAMP_FREE_DEF + 0xA) != LABEL_GBC && RD16(CHAMP_FREE_DEF + 0xA) != LABEL_ROYAL_RUMBLE)) return;
    RDS16(d + 0) = 0x46; RDS16(d + 2) = 0x30;          // under Royal Rumble
    RD8(d + 6) = 7; RD8(d + 7) = 1; RD8(d + 8) = 6; RD8(d + 9) = 6;
    RD16(d + 0xA) = LABEL_SURVIVAL;
    RD8(d + 0xE) = 0x12;                               // (a short row's style, as Hardcore's)
    RD16(d + 0x12) = ACT_GBC;                          // (the arcade takes the row, as Royal Rumble's)
    RD8(CHAMP_FREE_DEF + 7) = CHAMP_SURV_ROW;          // Royal Rumble: down to it
    RD8(CHAMP_TAG_DEF + 6) = CHAMP_SURV_ROW;           // Tag Team: up to it
}
#endif
#ifdef ARCADE_TEST
static void survival_open(void);
#endif
// ---- a story of ours: a row of the championship list (story.c, mod\stories\*.json) -----------------
// The list's "Belt" box (row 8, under Women's: it shows the belt of the row the cursor is on) is made a
// row of its own, "Custom Story" (the operator's GAME SETTINGS > CUSTOM STORY: which story built into the
// mod; OFF leaves the box as it is). Its label is a text id the game never asks for (story.c gives the
// story's menu name for it). Choosing it starts the story (story_start: its nodes, scenes and text over
// the engine's, for the championship it runs as) and takes that championship's row the menus' own way --
// the cursor put on it and A -- so the Superstar Select and everything after are the game's Story Mode.
// The game's own seven stories are untouched: with no story of ours running, story.c's four patches are
// the game's own code.
#define CHAMP_CUSTOM_ROW  8
#define CHAMP_CUSTOM_DEF  0x8014C084u   // the "Belt" box's definition
#define CHAMP_WORLD_DEF   0x8014BFD4u   // World Heavyweight's (row 0: up from it, to ours)
#define CHAMP_WOMENS_DEF  0x8014C058u   // Women's (row 6: down from it, to ours)
#define LABEL_BELT        0x8518
// The row is a picture, as the list's own (2026-10-28 evening, requirement: as if it was always there): "Custom Story"
// in the labels' own lettering (gen/labeltex.py: letters cut from the ROM's labels; FILE_LABEL_CUSTOM, files.c), under
// the label id of the Game Boy Color championship -- the arcade's list has none (its row is the Royal Rumble's) --
// so the game fades it, lights it orange under the cursor and puts its glow bar behind it as it does World's.
// Choosing it opens the stories' list (list_open: on this page), its rows pictures of the stories' menu names (the
// game's own lettering, made when the list opens: storylist_make), the stories the game folder's stories\*.json.
#define LABEL_CUSTOM      0x8517
#define LABEL_TABLE       0x80147F80u   // { u16 file, u16 variant } by a picture label's low byte
#define LABEL_ENTRY(l)    (LABEL_TABLE + 4u * ((u32)(l) & 0xFFu))
#define FILE_LABEL_CUSTOM 0x4C57u
#define FILE_LABEL_VERSUS 0x4C58u       // (the Versus row's: champ_versus_defs)
#define FILE_STORY_LABEL0 0x4E00u       // one a story (its place in the folder's list): never a stale picture in the
#define STORY_LABELS_N    32            //  game's file cache
#define LIST_ROWS         8
#define LIST_LABEL0       0x8525        // (the PPV / King of the Ring MATCH pages' match types: their entries lent)
#define CHAMP_HARDCORE_DEF 0x8014C02Cu
static int custom_open_pending;          // the player chose the row (from the pad hook)
static int custom_launch;                // its championship's row being taken (frames)
static int sp_custom;                    // single player is a story of ours
static int list_top, list_pick_pending = -1, list_back_pending;
// (W10b: the Rumble NUMBER page's three captions -- pictures made like the stories' rows, served as these files)
#define FILE_NP_CAP0  (FILE_STORY_LABEL0 + STORY_LABELS_N)
static u8 np_cap_tex[4][2096] __attribute__((aligned(8)));   // (rumblemenu 2026-11-25: a fourth, NUMBER's own -- FILE_NP_CAP_NUM)
// (lumberjack, 2026-11-21: the Exhibition MATCH page's Lumberjack Match row -- its picture, made like the captions)
#define FILE_LJ_LABEL (FILE_NP_CAP0 + 3u)
// (FILE_NP_CAP0 + 4, + 5: the Lumberjack page's two settings rows' pictures until menus -- now one file a value, below)
// (rumblemenu, 2026-11-25: the NUMBER page's own caption, "Number of Superstars" / "Number of Teams", as a picture like the
//  other three, so all four light up the same way: after the Lumberjack pages' files)
#define FILE_NP_CAP_NUM (FILE_NP_CAP0 + 6u)
// (survivor, 2026-11-27: the Survivor Series row's picture, and its MATCH page's two settings rows -- "Teams: N on N" (label_tex.h
//  label_sv_size, N 2..8) and "Picked: Random / Select" (label_lj_pick, the Lumberjack page's own) -- after the NUMBER page's)
#define FILE_SV_LABEL   (FILE_NP_CAP0 + 7u)
// (menus, 2026-11-29: the menu system's setting rows -- one picture a value, the row's label changing with the value, never
//  a file's picture: "Teams: N on N" N 2..8 (7), "Team 1: Random / Select", "Team 2: ..." (4), "Lumberjacks: N" N 2..30 (29),
//  "Picked: Random / Select" (2), in that order from 0x4E28: mod/menus/menus.json's "pictures")
#define FILE_MENU_VALUES0 (FILE_NP_CAP0 + 8u)
#define MENU_VALUES_N     42u
static int sv_mc = 4, sv_mp;               // the Survivor Series page's settings: men a side (2..8), picked (bit 0 team 1 Select, bit 1 team 2)
static int lj_mc = 12, lj_mp;              // the page's settings: how many lumberjacks (2..30), picked (0 random, 1 select)
static u8 lj_label_ram[2096] __attribute__((aligned(8)));   // (ljround8: the row's picture, served from here as rounds 1-7's was)
static u32 dbg_lj_label_reads, dbg_lj_label_sizes;           // (QA: the game's reads of it, its size asked)
#ifdef ARCADE_TEST
static u16 list_saved[LIST_ROWS][2];
static int list_saved_ok;
#endif
#define LABEL_CUSTOM_REG  0x852F
#ifndef ARCADE_TEST
#else
static u16 custom_lend_was[2];           // (0x852F's entry as the game has it, while ours is lent)
static int custom_lent;
static void champ_custom_defs_regular(void) {
    if (!title_loaded() || custom_story <= 0 || story_count() <= 0) return;
    u32 d = CHAMP_CUSTOM_DEF;
    if (RD16(d + 0xA) != LABEL_BELT) return;            // (done already: until the overlay comes back from the ROM)
    RDS16(d + 0) = RDS16(CHAMP_WOMENS_DEF + 0);
    RDS16(d + 2) = (s16)(RDS16(CHAMP_WOMENS_DEF + 2) + (RDS16(CHAMP_WOMENS_DEF + 2) - RDS16(CHAMP_HARDCORE_DEF + 2)));
    RD8(d + 6) = 6; RD8(d + 7) = 0; RD8(d + 8) = CHAMP_CUSTOM_ROW; RD8(d + 9) = CHAMP_CUSTOM_ROW;
    RD16(d + 0xA) = LABEL_CUSTOM_REG;
    RD8(d + 0xE) = RD8(CHAMP_WOMENS_DEF + 0xE);
    RD16(d + 0x12) = ACT_GBC;                          // (taken by the mod -- regular_pads -- before the game sees it)
    RD8(CHAMP_WOMENS_DEF + 7) = CHAMP_CUSTOM_ROW;      // Women's: down to it
    RD8(CHAMP_WORLD_DEF + 6) = CHAMP_CUSTOM_ROW;       // World Heavyweight: up to it
}
// Each frame in Regular: the row's picture lent while the championship list is up, given back as soon as it isn't.
static void custom_label_lend(void) {
    int up = in_menus() && RDS16(NM_SCREEN) == SCR_CHAMPIONSHIP && RD16(CHAMP_CUSTOM_DEF + 0xA) == LABEL_CUSTOM_REG;
    if (up && !custom_lent) {
        custom_lend_was[0] = RD16(LABEL_ENTRY(LABEL_CUSTOM_REG)); custom_lend_was[1] = RD16(LABEL_ENTRY(LABEL_CUSTOM_REG) + 2);
        custom_lent = 1;
    }
    if (up) {
        RD16(LABEL_ENTRY(LABEL_CUSTOM_REG)) = FILE_LABEL_CUSTOM;
        RD16(LABEL_ENTRY(LABEL_CUSTOM_REG) + 2) = RD16(LABEL_ENTRY(0x8516) + 2);   // (Women's quads)
    } else if (custom_lent) {
        if (title_loaded()) { RD16(LABEL_ENTRY(LABEL_CUSTOM_REG)) = custom_lend_was[0]; RD16(LABEL_ENTRY(LABEL_CUSTOM_REG) + 2) = custom_lend_was[1]; }
        custom_lent = 0;
    }
}
// Arcade's layout: under the Survival row's links (below).
static void champ_custom_defs(void) {
    if (!title_loaded()) return;
    if (!nm_arcade()) { champ_custom_defs_regular(); return; }
    if (custom_story <= 0 || story_count() <= 0) return;
    u32 d = CHAMP_CUSTOM_DEF;
    if (RD16(d + 0xA) != LABEL_BELT || RD16(CHAMP_SURV_DEF + 0xA) != LABEL_SURVIVAL) return;   // (after Survival's)
    // under Women's, as far below it as it is below Hardcore (the left column's own spacing), its style and size
    RDS16(d + 0) = RDS16(CHAMP_WOMENS_DEF + 0);
    RDS16(d + 2) = (s16)(RDS16(CHAMP_WOMENS_DEF + 2) + (RDS16(CHAMP_WOMENS_DEF + 2) - RDS16(CHAMP_HARDCORE_DEF + 2)));
    RD8(d + 6) = 6; RD8(d + 7) = 0; RD8(d + 8) = CHAMP_SURV_ROW; RD8(d + 9) = CHAMP_SURV_ROW;
    RD16(d + 0xA) = LABEL_CUSTOM;
    RD8(d + 0xE) = RD8(CHAMP_WOMENS_DEF + 0xE);
    RD16(d + 0x12) = ACT_GBC;                          // (the arcade takes the row)
    RD16(LABEL_ENTRY(LABEL_CUSTOM)) = FILE_LABEL_CUSTOM;
    RD16(LABEL_ENTRY(LABEL_CUSTOM) + 2) = RD16(LABEL_ENTRY(0x8516) + 2);   // (Women's quads)
    RD8(CHAMP_WOMENS_DEF + 7) = CHAMP_CUSTOM_ROW;      // Women's: down to it
    RD8(CHAMP_WORLD_DEF + 6) = CHAMP_CUSTOM_ROW;       // World Heavyweight: up to it
    RD8(CHAMP_SURV_DEF + 8) = CHAMP_CUSTOM_ROW;        // Survival: left / right to it
    RD8(CHAMP_SURV_DEF + 9) = CHAMP_CUSTOM_ROW;
}
static int custom_row_on(void) {   // (the row there: Arcade's label, or Regular's lent one)
    return RD16(CHAMP_CUSTOM_DEF + 0xA) == (nm_arcade() ? LABEL_CUSTOM : LABEL_CUSTOM_REG) && custom_story > 0 && story_count() > 0;
}
#endif
#ifdef ARCADE_TEST
static void inject_press(u16 bits);
#endif

// A story's picture: its menu name in the menus' own lettering -- the condensed one of their words ("Continue",
// "Decision": the game's rasterizer, func_80009F6C, in the menus' style 0x11) -- set on a label of the game's (128 x
// 32 CI4, the grey ramp of World's palette: index = brightness, 1 the dark outline round the letters), its letters
// as high as the labels' (19 px at most) and squeezed to fit their width, centred where theirs sit.
#include "label_tex.h"   // (ljround8: label_lumberjack too -- a table made from the ROM: the package ships it zeroed, the first start makes
                         //  it again from the player's ROM, exe arcade_firstrun_labels.cpp make_lumberjack)
#define STORY_TEXT_STYLE 0x11u
static u8 story_tex[STORY_LABELS_N][2096] __attribute__((aligned(8)));
static u8 story_tex_ok[STORY_LABELS_N];
u32 dbg_story_tex;
#ifdef ARCADE_TEST
static u8 story_g[32][128];
static int i4_at(u32 tx, int stride, int x, int y) {
    u8 b = RD8(tx + (u32)(y * (stride / 2) + x / 2));
    return (x & 1) ? (b & 15) : (b >> 4);
}
#endif
// A story that doesn't compile (story_belt 7: "ERROR: <file>" on the list) shows why when it's picked: the list's
// rows are its reason, a line each (2026-11-02); A or B goes back to the stories.
static int list_why = -1;
#ifdef ARCADE_TEST
static int why_n;
static char why_line[8][26];
static const char* list_text(int i) {
    if (list_why < 0) return story_title(i);
    return i >= 0 && i < why_n ? why_line[i] : "";
}
static int list_count(void) { return list_why >= 0 ? why_n : story_count(); }
static void why_split(const char* e) {         // (the reason in lines of 24 letters at most, broken at spaces; 8 lines)
    why_n = 0;
    int p = 0, n = 0;
    while (e[n]) n++;
    while (p < n && why_n < 8) {
        while (p < n && e[p] == ' ') p++;
        if (p >= n) break;
        int q = p + 24 < n ? p + 24 : n;
        if (q < n) { int b = q; while (b > p && e[b] != ' ') b--; if (b > p) q = b; }
        int k = 0;
        for (int j = p; j < q && k < 25; j++) why_line[why_n][k++] = e[j];
        why_line[why_n][k] = 0;
        why_n++;
        p = q;
    }
    if (p < n && why_n == 8) { int k = 0; while (why_line[7][k]) k++; if (k > 21) k = 21; why_line[7][k++] = '.'; why_line[7][k++] = '.'; why_line[7][k++] = '.'; why_line[7][k] = 0; }
}
// A label picture of a line of text (W10b: made out of storylist_make, which it still serves): "TEX", 128 x 32, CI4, the
// labels' palette; the text in the menus' condensed lettering (the game's rasterizer, func_80009F6C, style 0x11), as high
// as the labels' letters and squeezed to fit, centred, a dark outline round it. 0: the game's text maker had no room
// this time (to be tried again).
static int label_text_draw(u8* t, u32 r);
static int label_text_render(u8* t, const char* text) {
    for (u32 k = 0; k < 48; k++) t[k] = label_custom_story[k];
    for (u32 k = 48; k < 2096; k++) t[k] = 0;
    u32 r = plat_game_text(text, STORY_TEXT_STYLE);
    if (!GAME_PTR(r)) return 0;
    label_text_draw(t, r);
    plat_game_text_free(r);
    return 1;
}
static void storylist_make(int i) {
    if (i < 0 || i >= STORY_LABELS_N || story_tex_ok[i]) return;
    u8* t = story_tex[i];
    for (u32 k = 0; k < 48; k++) t[k] = label_custom_story[k];       // ("TEX", 128 x 32, CI4; the palette)
    for (u32 k = 48; k < 2096; k++) t[k] = 0;
    static u8 tried[STORY_LABELS_N];
    u32 r = plat_game_text(list_text(i), STORY_TEXT_STYLE);
    if (!GAME_PTR(r)) { tried[i] = 1; return; }
    story_tex_ok[i] = 1;
    if (tried[i]) { tried[i] = 0; plat_game_call(GF_SPRITE_RELEASE, FILE_STORY_LABEL0 + (u32)i, 0, 0); }
    label_text_draw(t, r);
    plat_game_text_free(r);
}
#endif
#ifdef ARCADE_TEST
// (the text's letters from the rasterizer's record r into the label picture t -- the part storylist_make had inline)
static int label_text_draw(u8* t, u32 r) {
    u32 tx = RD32(r + 4);
    int stride = RD16(r + 0xC), h = RD16(r + 0xE), w = RD16(r + 0x10);
    if (GAME_PTR(tx) && w > 0 && h > 0 && stride >= w) {
        int x0 = w, x1 = -1, y0 = h, y1 = -1;                         // (the letters' own extent)
        for (int y = 0; y < h; y++) for (int x = 0; x < w; x++)
            if (i4_at(tx, stride, x, y) >= 3) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
        if (x1 >= x0 && y1 >= y0) {
            int sw = x1 - x0 + 1, sh = y1 - y0 + 1;
            int fh = sh > 19 ? 19 : sh, fw = sw * fh / sh;
            if (fw > 118) fw = 118;
            int ox = (128 - fw) / 2, oy = 16 - fh / 2;
            for (int y = 0; y < 32; y++) for (int x = 0; x < 128; x++) story_g[y][x] = 0;
            for (int y = 0; y < fh; y++)
                for (int x = 0; x < fw; x++) {
                    int v = i4_at(tx, stride, x0 + x * sw / fw, y0 + y * sh / fh);
                    story_g[oy + y][ox + x] = (u8)(v < 3 ? 0 : v);
                }
            for (int y = 0; y < 32; y++)
                for (int x = 0; x < 128; x++) {
                    if (story_g[y][x]) continue;
                    int near = 0;
                    for (int dy = -1; dy <= 1 && !near; dy++)
                        for (int dx = -1; dx <= 1; dx++) {
                            int yy = y + dy, xx = x + dx;
                            if (yy >= 0 && yy < 32 && xx >= 0 && xx < 128 && story_g[yy][xx] > 1) { near = 1; break; }
                        }
                    if (near) story_g[y][x] = 1;
                }
            for (int y = 0; y < 32; y++)
                for (int x = 0; x < 128; x += 2) t[48 + y * 64 + x / 2] = (u8)(story_g[y][x] << 4 | story_g[y][x + 1]);
            dbg_story_tex++;
        }
    }
    return 1;
}
#endif
// files.c: share label tables for native_files.cpp
void storylist_files_share_fill(u32* ptrs) {
    ptrs[17] = FILE_LABEL_CUSTOM;
    ptrs[18] = (u32)label_custom_story;
    ptrs[19] = (u32)sizeof(label_custom_story);
    ptrs[20] = FILE_LABEL_VERSUS;
    ptrs[21] = (u32)label_versus;
    ptrs[22] = (u32)sizeof(label_versus);
    ptrs[23] = FILE_STORY_LABEL0;
    ptrs[24] = STORY_LABELS_N;
    ptrs[25] = (u32)story_tex;
    ptrs[26] = FILE_NP_CAP0;
    ptrs[27] = FILE_NP_CAP_NUM;
    ptrs[28] = (u32)np_cap_tex;
    ptrs[29] = FILE_LJ_LABEL;
    ptrs[30] = (u32)lj_label_ram;
    ptrs[31] = (u32)label_lumberjack;
    ptrs[32] = (u32)sizeof(lj_label_ram);
    ptrs[33] = (u32)&dbg_lj_label_reads;
    ptrs[34] = (u32)&dbg_lj_label_sizes;
    ptrs[35] = FILE_SV_LABEL;
    ptrs[36] = (u32)label_survivor;
    ptrs[37] = (u32)sizeof(label_survivor);
    ptrs[38] = FILE_MENU_VALUES0;
    ptrs[39] = MENU_VALUES_N;
    ptrs[40] = (u32)label_sv_size;
    ptrs[41] = (u32)label_sv_pick;
    ptrs[42] = (u32)label_lj_count;
    ptrs[43] = (u32)label_lj_pick;
}
// files.c: our label files (0: not one)
u32 storylist_file(u32 file, u32 dest) {
    if (file == FILE_LABEL_CUSTOM) {
        if (dest) for (u32 k = 0; k < sizeof label_custom_story; k++) RD8(dest + k) = label_custom_story[k];
        return sizeof label_custom_story;
    }
    if (file == FILE_LABEL_VERSUS) {
        if (dest) for (u32 k = 0; k < sizeof label_versus; k++) RD8(dest + k) = label_versus[k];
        return sizeof label_versus;
    }
    if (file >= FILE_STORY_LABEL0 && file < FILE_STORY_LABEL0 + STORY_LABELS_N) {
        u32 i = file - FILE_STORY_LABEL0;
        if (dest) for (u32 k = 0; k < 2096; k++) RD8(dest + k) = story_tex[i][k];
        return 2096;
    }
    if (file >= FILE_NP_CAP0 && file < FILE_NP_CAP0 + 3u) {          // (W10b: the NUMBER page's captions)
        u32 i = file - FILE_NP_CAP0;
        if (dest) for (u32 k = 0; k < 2096; k++) RD8(dest + k) = np_cap_tex[i][k];
        return 2096;
    }
    if (file == FILE_NP_CAP_NUM) {                                    // (rumblemenu: NUMBER's caption, the fourth)
        if (dest) for (u32 k = 0; k < 2096; k++) RD8(dest + k) = np_cap_tex[3][k];
        return 2096;
    }
    if (file == FILE_LJ_LABEL) {                                      // (lumberjack: the row -- ljround8: in the labels' own lettering)
        if (!lj_label_ram[0]) for (u32 k = 0; k < sizeof label_lumberjack; k++) lj_label_ram[k] = label_lumberjack[k];
        if (dest) { for (u32 k = 0; k < sizeof lj_label_ram; k++) RD8(dest + k) = lj_label_ram[k]; dbg_lj_label_reads++; }
        else dbg_lj_label_sizes++;
        return sizeof lj_label_ram;
    }
    if (file == FILE_SV_LABEL) {                                      // (survivor: the row, in the labels' own lettering)
        if (dest) for (u32 k = 0; k < sizeof label_survivor; k++) RD8(dest + k) = label_survivor[k];
        return sizeof label_survivor;
    }
    if (file >= FILE_MENU_VALUES0 && file < FILE_MENU_VALUES0 + MENU_VALUES_N) {   // (menus: one picture a setting's value, menus.json "pictures")
        u32 i = file - FILE_MENU_VALUES0;
        const unsigned char* src = i < 7u ? label_sv_size + 2096u * i : i < 11u ? label_sv_pick + 2096u * (i - 7u) :
                                   i < 40u ? label_lj_count + 2096u * (i - 11u) : label_lj_pick + 2096u * (i - 40u);
        if (dest) for (u32 k = 0; k < 2096; k++) RD8(dest + k) = src[k];
        return 2096;
    }
    return 0;
}
// The list is the championship page itself (the game's page 12 doesn't draw its rows when the arcade puts it up
// without its tab): while it's open, its rows 0..7 -- its own two-column grid, World / Tag / IC / European ... --
// show the stories list_top.. in reading order (their own pictures under the labels 0x8525.., lent), the rest of
// its rows hidden, the cursor's links the page's own (hidden rows are passed over); each row faded in again as a
// new page's are. B puts the championships back (faded in the same way); A starts the story on the row.
// (eleven rows with Versus's, champ_versus_defs; ten as the ROM has the page)
#define LIST_PAGE_ROWS_MAX 11
#define NM_PAGE_TABLE      0x8014DFC8u   // { def*, u8 count } a screen: what the menus build each page's rows from
#define PAGE_ENTRY(s)      (NM_PAGE_TABLE + 8u * (u32)(s))
#ifndef ARCADE_TEST
#else
static int list_count(void) { return list_why >= 0 ? 0 : story_count(); }
static int champ_rows(void) {
    int n = RD8(PAGE_ENTRY(SCR_CHAMPIONSHIP) + 4);
    return n > LIST_PAGE_ROWS_MAX ? LIST_PAGE_ROWS_MAX : n;
}
#define LIST_PAGE_ROWS champ_rows()
static u16 list_was_label[LIST_PAGE_ROWS_MAX], list_was_flags[LIST_PAGE_ROWS_MAX];
static u8 list_was_cursor;
static u32 champ_items(void) {
    u32 items = RD32(menu_record(SCR_CHAMPIONSHIP) + 0x14);
    return (GAME_PTR(items)) ? items : 0;
}
static void list_rows(void) {
    u32 items = champ_items();
    if (!items) return;
    int n = list_count() - list_top;
    if (n > LIST_ROWS) n = LIST_ROWS;
    for (int k = 0; k < LIST_PAGE_ROWS; k++) {
        u32 row = items + (u32)k * 0x88u;
        if (k < n) {
            int i = list_top + k;
            storylist_make(i);
            RD16(LABEL_ENTRY(LIST_LABEL0 + k)) = (u16)(FILE_STORY_LABEL0 + (u32)i);
            RD16(LABEL_ENTRY(LIST_LABEL0 + k) + 2) = 9;                 // (the 128-px quads)
            RD16(row + 0x60) = dbg_list_label == 1 ? 0x8510 : (u16)(LIST_LABEL0 + k);
            RD16(row + 0x4A) &= 0xFFF0u;
        } else RD16(row + 0x4A) |= 1u;
    }
}
static void list_fade_in(void) {                // (each row from nothing, as a page that comes up)
    u32 items = champ_items();
    if (items) for (int k = 0; k < LIST_PAGE_ROWS; k++) RD8(items + (u32)k * 0x88u + 0x56) = 0;
}
static void list_close(void) {
    if (!list_on) return;
    list_on = 0;
    if (list_why >= 0) { list_why = -1; for (int k = 0; k < STORY_LABELS_N; k++) story_tex_ok[k] = 0; }
    u32 items = champ_items();
    if (items)
        for (int k = 0; k < LIST_PAGE_ROWS; k++) {
            u32 row = items + (u32)k * 0x88u;
            RD16(row + 0x60) = list_was_label[k]; RD16(row + 0x4A) = list_was_flags[k];
        }
    if (list_saved_ok)
        for (int k = 0; k < LIST_ROWS; k++) { RD16(LABEL_ENTRY(LIST_LABEL0 + k)) = list_saved[k][0]; RD16(LABEL_ENTRY(LIST_LABEL0 + k) + 2) = list_saved[k][1]; }
    list_saved_ok = 0;
}
static void list_open(void) {
    story_rescan();
    for (int i = 0; i < STORY_LABELS_N; i++) story_tex_ok[i] = 0;    // (the folder read again: made again)
    u32 items = champ_items();
    if (story_count() <= 0 || !items) return;
    for (int k = 0; k < LIST_PAGE_ROWS; k++) {
        u32 row = items + (u32)k * 0x88u;
        list_was_label[k] = RD16(row + 0x60); list_was_flags[k] = RD16(row + 0x4A);
    }
    for (int k = 0; k < LIST_ROWS; k++) { list_saved[k][0] = RD16(LABEL_ENTRY(LIST_LABEL0 + k)); list_saved[k][1] = RD16(LABEL_ENTRY(LIST_LABEL0 + k) + 2); }
    list_saved_ok = 1;
    list_was_cursor = RD8(menu_record(SCR_CHAMPIONSHIP) + 5);
    list_top = 0; list_on = 1;
    list_rows();
    list_fade_in();
    RD8(menu_record(SCR_CHAMPIONSHIP) + 5) = 0;
    if (sfx_pending < 0) sfx_pending = SFX_MENU_CONFIRM;
}
static void why_show(int i) {                   // (i: the story; -1 the stories again)
    static char e[200];
    int was = list_why;
    if (i >= 0) { story_error(i, e, (int)sizeof e); why_split(e); if (!why_n) return; }
    list_why = i;
    // (the rows' pictures made again, and the game's sprite cache lets go of the old ones: it would go on drawing them)
    for (int k = 0; k < STORY_LABELS_N; k++) { story_tex_ok[k] = 0; plat_game_call(GF_SPRITE_RELEASE, FILE_STORY_LABEL0 + (u32)k, 0, 0); }
    list_top = i >= 0 ? 0 : (was / LIST_ROWS) * LIST_ROWS;
    list_rows();
    list_fade_in();
    RD8(menu_record(SCR_CHAMPIONSHIP) + 5) = (u8)(i >= 0 ? 0 : was - list_top);
}
static void list_back(void) {
    if (list_why >= 0) { why_show(-1); return; }
    list_close();
    list_fade_in();
    RD8(menu_record(SCR_CHAMPIONSHIP) + 5) = list_was_cursor;
}
// a story chosen: started, then its championship's row taken as A on it would be (from this page: the list not
// seen again) -- the game's own Superstar Select and new story (func_800ED28C) follow
static void custom_open(int i) {
    if (list_why >= 0) { why_show(-1); return; }
    if (story_belt(i) == 7) { why_show(i); return; }
    if (!story_start_builtin(i)) return;
    sp_custom = 1;
    list_close();
    RD8(menu_record(SCR_CHAMPIONSHIP) + 5) = (u8)story_belt(i);
    menu_confirm(SCR_CHAMPIONSHIP, story_belt(i));
    custom_launch = 1;
}
static void custom_frame(void) {
    if (list_on) {
        s16 sc = in_menus() ? RDS16(NM_SCREEN) : -1;
        if (sc == SCR_CHAMPIONSHIP) list_rows();
        else if (!menus_loading()) list_close();
    }
    if (list_back_pending) { list_back_pending = 0; list_back(); }
    if (list_pick_pending >= 0) { int i = list_pick_pending; list_pick_pending = -1; custom_open(i); }
    if (!custom_launch) return;
    s16 scr = in_menus() ? RDS16(NM_SCREEN) : -1;
    if (scr != SCR_CHAMPIONSHIP) { custom_launch = 0; return; }   // (the row taken: on to the select)
    if (++custom_launch > 400) { custom_launch = 0; story_stop(); sp_custom = 0; }   // (never taken)
}
#endif
// ---- one player's Versus: a row of the championship list ---------------------------------------------
// (2026-10-31, request: a mode in the Single Player menu for a Versus-style match, one player against a
// computer opponent, played as Versus is) The list gets an eleventh row, "Versus" -- a picture in the labels'
// own lettering (gen/labeltex.py: V from "Pay Per View", e from "Guest Referee", the rest as Custom Story's; the
// game's own "Exhibition" picture is the Multi Play page's name for it, but the arcade calls two players' matches
// Versus, its MULTI PLAY header reads "versus", and that's what was asked for) -- under Survival in the right-hand
// column: the arcade's own ways to play, Royal Rumble, Survival, Versus, one under another. Choosing it takes one
// player to the Exhibition menu Versus has (route G_VERSUS: MATCH, PLAYER, ARENA, RULES, then the Superstar Select);
// its PLAYER page is re-dealt with the line-ups of player 1 and the CPU (players_page: 1P vs CPU and the like), so the
// player picks his Superstar and the CPU's at the select, as the game's own 1P vs CPU exhibition has it. It stays single
// player (game_mode GM_STORY: a challenger comes in the Story way; but the RULES page isn't passed by, nor anything
// else Story Mode's): sp_versus says the menus are Versus's (versus_menus) and that single player goes back to them --
// after a match, a challenge, a continue; B on its MATCH page leaves it for the list, the cursor on the row again.
// The eleventh row, the game's own way: the page table (0x8014DFC8: { defs, u8 count } a screen) says 11 for the list,
// its definitions running on into the eleventh place of 0x16 bytes, 0x8014C0B0 -- the story chapter card's (screen 23,
// three rows), which are moved into the mod's memory first (card_defs; the card's table entry pointed there: nothing in
// ovl_c names them but the table, the ROM has no other pointer to them, and the game reads them through the rows built
// from it). The rows come from a pool of 512 (0x11000 bytes, allocated as the menus start): the menus have 386, one
// more is room. Done while ovl_c's data is as the ROM has it, before the pages are built (arcade_overlay_loaded); the
// card's entry still at 0x8014C0B0 is the sign it isn't done yet.
#define CHAMP_ROWS_ROM     10
#define CHAMP_VERSUS_ROW   10
#define CHAMP_VERSUS_DEF   0x8014C0B0u   // (where the chapter card's first definition was)
#define CARD_DEFS_N        3
#define LABEL_VERSUS       0x852D        // (a match type of the PPV MATCH page's -- a page the arcade never shows -- its entry lent)
static u8 card_defs[CARD_DEFS_N * 0x16] __attribute__((aligned(4)));
static int sp_versus;                    // single player is a Versus of his own (the row chosen): the Exhibition menu is his
static int vs_open_pending, vs_back_pending;   // (the row chosen / B on its MATCH page: from the pad hook)
static int vs_cursor_pending;            // (back on the list: the cursor on the row)
// (Arcade only, 2026-11-07: Regular's list keeps its ten rows and the chapter card its own definitions)
#ifndef ARCADE_TEST
#else
static void champ_versus_defs(void) {
    if (!nm_arcade() || !title_loaded()) return;
    if (RD32(PAGE_ENTRY(SCR_STORY_CARD)) != CHAMP_VERSUS_DEF || RD8(PAGE_ENTRY(SCR_CHAMPIONSHIP) + 4) != CHAMP_ROWS_ROM) return;
    if (RD16(CHAMP_SURV_DEF + 0xA) != LABEL_SURVIVAL) return;          // (after Survival's)
    for (u32 k = 0; k < sizeof card_defs; k++) card_defs[k] = RD8(CHAMP_VERSUS_DEF + k);
    RD32(PAGE_ENTRY(SCR_STORY_CARD)) = (u32)card_defs;
    u32 d = CHAMP_VERSUS_DEF;
    for (u32 k = 0; k < 0x16; k++) RD8(d + k) = RD8(CHAMP_SURV_DEF + k);   // (Survival's, then made ours)
    // under Survival, as far below it as it is below Royal Rumble (the right-hand column's own spacing)
    RDS16(d + 2) = (s16)(RDS16(CHAMP_SURV_DEF + 2) + (RDS16(CHAMP_SURV_DEF + 2) - RDS16(CHAMP_FREE_DEF + 2)));
    RD8(d + 6) = CHAMP_SURV_ROW; RD8(d + 7) = 1;                       // up Survival, down round to Tag Team (as Survival did)
    RD8(d + 8) = 6; RD8(d + 9) = 6;                                    // left / right: the left column's last (versus_links)
    RD16(d + 0xA) = LABEL_VERSUS;
    RD8(d + 0xE) = RD8(CHAMP_WOMENS_DEF + 0xE);                        // (a 128-px picture's style, as World's / Women's)
    RD16(d + 0x12) = ACT_GBC;                                          // (the arcade takes the row)
    RD16(LABEL_ENTRY(LABEL_VERSUS)) = FILE_LABEL_VERSUS;
    RD16(LABEL_ENTRY(LABEL_VERSUS) + 2) = RD16(LABEL_ENTRY(0x8516) + 2);   // (Women's quads)
    RD8(CHAMP_SURV_DEF + 7) = CHAMP_VERSUS_ROW;                        // Survival: down to it
    RD8(CHAMP_TAG_DEF + 6) = CHAMP_VERSUS_ROW;                         // Tag Team: up to it
    RD8(PAGE_ENTRY(SCR_CHAMPIONSHIP) + 4) = CHAMP_ROWS_ROM + 1;
}
static int champ_versus_on(void) {
    return title_loaded() && RD8(PAGE_ENTRY(SCR_CHAMPIONSHIP) + 4) > CHAMP_VERSUS_ROW && RD16(CHAMP_VERSUS_DEF + 0xA) == LABEL_VERSUS;
}
// left / right from it: the row beside it in the left column, Custom Story's -- or, the operator's CUSTOM STORIES off
// (the Belt box there, not a row), Women's (the cursor's own links: read from the definition as it moves)
static void versus_links(void) {
    if (!nm_arcade() || !champ_versus_on()) return;   // (Arcade only: the row is the arcade's)
    u8 to = custom_row_on() ? CHAMP_CUSTOM_ROW : 6;
    RD8(CHAMP_VERSUS_DEF + 8) = to; RD8(CHAMP_VERSUS_DEF + 9) = to;
}
#endif
#ifdef ARCADE_TEST
static int versus_menus(void);
#endif
// An overlay was loaded: the menus' data is as the ROM has it, before they build pages from it.
// The arcade's rows (Survival, Custom Story in its arcade layout, Versus, Ladder Match) only in Arcade -- this hook was
// never gated, so until 2026-11-07 an install with the arcade off got them on the game's own pages (the plan's latent
// bug; discovery D3 saw an 11-row list with "enabled" off). The story runner's patches are both modes'. nm_arcade()
// here may be the run's first reader of the mode: it latches it (after the settings' migration) before any page is built.
extern int dbg_passive;
static int sv_menu;                     // (the Survivor Series / Lumberjack MATCH page asked for: the menu system's, menus_frame)
static int lj_menu;
#ifdef ARCADE_TEST
static void number_page_defs(void);
static void menus_share(int tell);      // (menus: the menu system's block, below)
#endif
static u32 gameplay_share_ptrs[53] __attribute__((aligned(8)));
static int gameplay_shared;
void gameplay_share(void) {
    if (gameplay_shared) return;
    gameplay_shared = 1;
    extern float qa_cam[7];
    extern float lumberjack_cam[7];
    extern void save_sanitize(void);
    extern void save_restore(void);
    extern s32 qa_move_entry(u32 w, s32 owner, s32 entry);
    extern s32 roster_random_ord(s32 r);
    extern void variant_random_pick(u32 id, u32 page);
    extern void roster_build_pages(void);
    extern void roster_pages_from_save(void);
    extern void plat_gameplay_share(u32 ptrs);
    extern void hd_frame_done(void);
    extern void survivor_rules_apply_pre(s32 apply);
    extern void match_slots_on_records_cb(void);
#ifndef ARCADE_TEST
    extern void arcade_cpu_pre(s32 slot);
    extern void arcade_cpu_post(void);
    extern void arcade_sv_plan0_done(void);
    extern void arcade_tron_music_stop(s32 fade);
    extern void arcade_page_wait_pre(void);
    extern void arcade_frame_take_pre(s32 slot);
    extern void arcade_rumble_frame_pre(void);
    extern void arcade_rules_preset_post(void);
    extern void arcade_frame_list_pre(u32 picture, s32 clear);
    extern void arcade_frame_list_end_pre(u32 head);
#endif
#ifdef LOGIC_HOOKS
    extern void qa_preset_pre(s32 e, u32 dst);
    extern void qa_preset_post(void);
#endif
    gameplay_share_ptrs[0]  = (u32)qa_cam;
    gameplay_share_ptrs[1]  = (u32)lumberjack_cam;
    gameplay_share_ptrs[2]  = 0u;   // (save_sanitize is native in native_save.cpp)
    gameplay_share_ptrs[3]  = 0u;   // (save_restore is native in native_save.cpp)
    gameplay_share_ptrs[4]  = 0u;   // (qa_move_entry is native in native_logic_rt.cpp)
    gameplay_share_ptrs[5]  = 0u;   // (roster_random_ord is native in native_roster.cpp)
    gameplay_share_ptrs[6]  = 0u;   // (variant_random_pick is native in native_variants.cpp)
    gameplay_share_ptrs[7]  = 0u;   // (arcade_cpu_pre is native in native_logic_menus.cpp)
    gameplay_share_ptrs[8]  = 0u;   // (arcade_cpu_post is native in native_logic_menus.cpp)
    gameplay_share_ptrs[9]  = 0u;   // (tron_scene_begin is native in native_tron.cpp)
    gameplay_share_ptrs[10] = 0u;   // (tron_scene_end is native in native_tron.cpp)
    gameplay_share_ptrs[11] = 0u;   // (draw_scene_end is native in native_draw.cpp)
    gameplay_share_ptrs[12] = 0u;   // (arcade_heap_service is native in native_logic_rt.cpp)
    gameplay_share_ptrs[13] = 0u;   // (arcade_roster_service is native in native_logic_settings.cpp)
    gameplay_share_ptrs[14] = 0u;   // (arcade_pad_hook is native in native_logic_core.cpp)
    gameplay_share_ptrs[15] = 0u;   // (roster_build_pages is native in native_roster.cpp)
    gameplay_share_ptrs[16] = 0u;   // (roster_pages_from_save is native in native_roster.cpp)
    gameplay_share_ptrs[17] = 0u;   // (arcade_sv_plan0_done is native in native_logic_menus.cpp)
    gameplay_share_ptrs[18] = 0u;   // (tron_music_stop is native in native_tron.cpp)
    gameplay_share_ptrs[22] = 0u;   // (arcade_page_wait_pre is native in native_logic_menus.cpp)
    gameplay_share_ptrs[19] = 0u;   // (roster_moves_pre is native in native_roster.cpp)
    gameplay_share_ptrs[20] = 0u;   // (roster_moves_post is native in native_roster.cpp)
    gameplay_share_ptrs[21] = 0u;   // (arcade_qa_sprite_request is native in native_logic_menus.cpp)
    gameplay_share_ptrs[23] = 0u;   // (bigshow_pack_pre is native in native_bigshow.cpp)
    gameplay_share_ptrs[24] = 0u;   // (bigshow_pack_post is native in native_bigshow.cpp)
    gameplay_share_ptrs[25] = 0u;   // (qa_preset_pre is native in native_logic_menus.cpp)
    gameplay_share_ptrs[26] = 0u;   // (qa_preset_post is native in native_logic_menus.cpp)
    gameplay_share_ptrs[27] = 0u;   // (bigshow_story_tables is native in native_bigshow.cpp)
    gameplay_share_ptrs[28] = 0u;   // (arcade_overlay_loaded is native in native_logic_menus.cpp)
    gameplay_share_ptrs[29] = 0u;   // (tron_hardcam_build is native in native_tron.cpp)
    gameplay_share_ptrs[38] = 0u;   // (ring_void_guard + arcade_rr_frame are native in native_hooks.cpp)
    gameplay_share_ptrs[43] = 0u;   // (survivor_rules_apply_post + arcade_rules_preset_done are native in native_hooks.cpp)
    gameplay_share_ptrs[47] = 0u;   // (tron_frame_begin is native in native_tron.cpp)
    gameplay_share_ptrs[48] = 0u;
    gameplay_share_ptrs[30] = 0u;   // (hd_frame_done is native in native_hd.cpp)
    gameplay_share_ptrs[31] = 0u;   // (arcade_rr_hud is native in native_logic_rt.cpp)
    gameplay_share_ptrs[32] = 0u;   // (arcade_row_update is native in native_logic_rumble.cpp)
    gameplay_share_ptrs[33] = 0u;   // (arcade_row_update_done is native in native_logic_rumble.cpp)
    gameplay_share_ptrs[34] = 0u;   // (arcade_number_setup is native in native_logic_rumble.cpp)
    gameplay_share_ptrs[35] = 0u;   // (arcade_menu_action_done is native in native_logic_rumble.cpp)
    gameplay_share_ptrs[36] = 0u;   // (arcade_qa_sprite_draw is native in native_logic_menus.cpp)
    gameplay_share_ptrs[37] = 0u;   // (arcade_menu_sprites is native in native_logic_menus.cpp)
    gameplay_share_ptrs[39] = 0u;   // (media_video_picked is native in native_media.cpp)
    gameplay_share_ptrs[40] = 0u;   // (arcade_number_setup_done is native in native_logic_rumble.cpp)
    gameplay_share_ptrs[41] = 0u;   // (arcade_number_confirm_done is native in native_logic_rumble.cpp)
    gameplay_share_ptrs[42] = 0u;   // (survivor_rules_apply_pre is native in native_teams_rt.cpp)
    gameplay_share_ptrs[44] = 0u;   // (arcade_rr_finalize_pre is native in native_logic_rumble.cpp)
    gameplay_share_ptrs[45] = 0u;   // (arcade_rr_finalize_post is native in native_logic_rumble.cpp)
    gameplay_share_ptrs[46] = 0u;   // (match_slots_on_records_cb is native in native_slots.cpp)
    gameplay_share_ptrs[49] = 0u;   // (dl_big_done is native in native_draw.cpp)
    gameplay_share_ptrs[50] = 0u;   // (roster_match_moves_pre is native in native_roster.cpp)
    gameplay_share_ptrs[51] = 0u;   // (roster_match_moves_post is native in native_roster.cpp)
    gameplay_share_ptrs[52] = 0u;   // (arcade_match_step is native in native_logic_menus.cpp)
    plat_gameplay_share((u32)gameplay_share_ptrs);
}

#ifndef ARCADE_TEST
void arcade_overlay_loaded(void) { logic_menus_share(); plat_logic_overlay_loaded(); }
#else
void arcade_overlay_loaded(void) {
    gameplay_share();
    { extern void match_slots_after(void); match_slots_after(); }   // (any32: after a match with extra slots, the menus' slots as the type left them -- slots.c)
    if (!dbg_passive && nm_arcade()) { champ_survival_defs(); champ_custom_defs(); champ_versus_defs(); versus_links(); }
    if (!dbg_passive && !nm_arcade()) champ_custom_defs();   // (Regular's own layout of the Custom Story row, W5)
    menus_share(1);                                          // (menus: the block, F2's settings and the mode, told to the exe
                                                             //  before the menus build their pages -- native_menus.cpp)
    { extern void hands_share(void); hands_share(); }        // (native_hands.cpp: extras-patched WM2000 hand tables & RDRAM buffers)
    { extern void movex_share(void); movex_share(); }        // (native_movex.cpp: shared movex tables & animation metadata buffers)
    { extern void media_audio_share(void); media_audio_share(); }  // (native_audio_dma.cpp: shared audio theme DMA tables)
    { extern void rumble_share(void); rumble_share(); }      // (native_rumble.cpp: shared Royal Rumble entrant clock state)
    { extern void roster_share(void); roster_share(); }      // (native_roster.cpp + native_parts.cpp: shared page/parts tables)
    { extern void bigshow_share(void); bigshow_share(); }    // (native_bigshow.cpp: shared Big Show / Story Mode table state)
    { extern void files_share(void); files_share(); }        // (native_files.cpp: shared ROM/ext file tables & Titantron state)
    { extern void skel_share(void); skel_share(); }          // (native_skel.cpp: shared palette-group debug counters)
    { extern void teams_share(void); teams_share(); }        // (native_teams.cpp: shared Survivor Series state & sv_panel_args)
    { extern void arena_build_share(void); arena_build_share(); }  // (native_arena_build/copies.cpp: arena_on_build/scene)
    if (!dbg_passive) number_page_defs();                    // (the Rumble's NUMBER page's own rows, both modes: W10b)
    story_install();
}
#endif

// ---- Versus: Ladder Match among the match types ------------------------------------------------------
// The Exhibition MATCH page lists Single / Tag / Triple Threat / Handicap / Cage; its sixth row
// (unused there) is shown as "Ladder Match" (Multi Play's label). Choosing it goes on as the game's
// own Ladder Match (Multi Play's item: its MATCH page, Single / Tag / Triple Threat / Handicap ladder
// matches, then PLAYER, ARENA, RULES and the Superstar Select). B there goes back to Exhibition.
#define EXH_LADDER_ROW   5
#define LABEL_LADDER     0x8506
#define LABEL_CAGE       0x8520
#define ACT_LADDER       0x040E
#define MULTIPLAY_LADDER 5
#ifdef ARCADE_TEST
static u16 ob_taken(u16 e) { return (u16)(e & (BTN_A | BTN_START)); }
static int exh_is_exhibition(void) {             // the MATCH page as Exhibition has it (not Ladder Match's)
    u32 items = RD32(menu_record(SCR_EXHIBITION) + 0x14);
    if (!GAME_PTR(items)) return 0;
    u32 cage = items + 4u * 0x88u;           // (Ladder Match's has Cage Match hidden)
    return RD16(cage + 0x60) == LABEL_CAGE && RD8(cage + 0x4B) == 0;
}
static int exh_rows_in(void) {                   // the MATCH page has rows to show
    u32 items = RD32(menu_record(SCR_EXHIBITION) + 0x14);
    if (!GAME_PTR(items)) return 0;
    for (u32 i = 0; i < 6; i++) if (RD8(items + i * 0x88u + 0x4B) == 0) return 1;
    return 0;
}
#endif
// Versus's MATCH page come up with no rows (got to without its set-up): set up as the game does (GF_EXH_INIT)
#ifndef ARCADE_TEST
#else
static int exh_fix_frames;
static void exh_rows_fix(void) {
    if (!nm_arcade()) return;                          // (Arcade only: a page the arcade's routing reaches)
    if (!in_menus() || RDS16(NM_SCREEN) != SCR_EXHIBITION || menus_loading() || exh_rows_in()) { exh_fix_frames = 0; return; }
    if (++exh_fix_frames < 10) return;                                 // (a page coming up has none for a moment)
    plat_game_call(GF_EXH_INIT, 0, 0, 0);
    RD8(menu_record(SCR_EXHIBITION) + 5) = 0;
    exh_fix_frames = 0;
}
#endif
// ---- the menu system's block (menus, 2026-11-29; docs/MENUS.md 2.5) -----------------------------------------------------
// Survivor Series and Lumberjack Match are rows and pages of the menu system, native in the exe (native_menus.cpp, from
// menus\menus.json): labels, kinds and pictures of their own, nothing of the game's lent, no row list or definition of the
// game's written, no presses taken. Regular: Multi Play's Lumberjack Match and Survivor Series rows open their MATCH pages
// (Single / Tag / Triple Threat, LUMBERJACKS, PICKED; Tag Match, Teams, Team 1, Team 2). Arcade: Versus's MATCH page has
// Ladder Match, Lumberjack Match and Survivor Series after the game's rows.
// The mod keeps the modes' requests (teams.c survivor_arm / survivor_menu_set, lumberjack.c lumberjack_arm /
// lumberjack_menu_set) and this block, which the exe reads and writes (its address told whenever an overlay is loaded):
//   +0x00 .. +0x1F  the mod's: 'MNU1', the mode (bit 0 Arcade), F2's MEN A SIDE, TEAM 1 / TEAM 2 PICKED, LUMBERJACKS,
//                   PICKED, MATCH -- the pages' settings start from them;
//   +0x20 .. +0x3F  the exe's: the request a confirmed row of ours makes (a new one each time +0x20 changes): +0x24 none 0,
//                   Survivor Series 1, Lumberjack 2; +0x28 F2's settings (Arcade's rows); then the page's settings;
//   +0x40 .. +0x5F  the exe's, for the QA drivers here: the page asked for and the page up (1 Survivor Series, 2 Lumberjack,
//                   3 Versus), Multi Play's first row of ours, the settings as they are now;
//   +0x80 ..        the exe's: Multi Play's row definitions (the game's seven, then ours), its page table entry pointed at them.
#define EXH_LJ_ROW 6u      // (Arcade's Versus page: its Lumberjack Match and Survivor Series rows, under Ladder Match: menus.json's order)
#define EXH_SV_ROW 7u
#define MENUS_BLOCK_BYTES 0x200u
static u8 menus_block[MENUS_BLOCK_BYTES] __attribute__((aligned(8)));
#define MB(o) ((u32)menus_block + (u32)(o))
static int mp_lj_row = -1, mp_sv_row = -1, lj_row_shown, sv_row_shown;   // (the QA drivers' view: Multi Play's rows of ours, Versus's)
static u32 dbg_lj_nav, dbg_lj_reg, dbg_sv_reg;  // (QA: where the drivers' presses left the cursor; the flow's bits)
extern void plat_menus_share(u32 at, u32 bytes);
extern void plat_gameplay_fast_getup(int on);
void lumberjack_menu_set(int count, int pick, int variant);
extern int lj_count, lj_pick, lj_variant;
#ifndef ARCADE_TEST
#else
static u32 menus_seq_seen;
static int menus_armed_sv, menus_armed_lj;   // (armed from the block: only those does its "none" end)
static int fast_getup_sent = -1;
static void menus_share(int tell) {
    extern int sv_size, sv_pick, sv_pick_b;
    RD32(MB(0x00)) = 0x4D4E5531u;
    RD32(MB(0x04)) = nm_arcade() ? 1u : 0u;
    RD32(MB(0x08)) = (u32)sv_size; RD32(MB(0x0C)) = (u32)sv_pick; RD32(MB(0x10)) = (u32)sv_pick_b;
    RD32(MB(0x14)) = (u32)lj_count; RD32(MB(0x18)) = (u32)lj_pick; RD32(MB(0x1C)) = (u32)lj_variant;
    if (tell) plat_menus_share((u32)menus_block, MENUS_BLOCK_BYTES);
    if (tell || fast_getup != fast_getup_sent) {
        fast_getup_sent = fast_getup;
        plat_gameplay_fast_getup(fast_getup);
    }
}
// every frame, both modes: the request, the select's picks, the drivers' view
static void menus_frame(void) {
    menus_share(0);
    u32 seq = RD32(MB(0x20));
    if (seq != menus_seq_seen) {
        menus_seq_seen = seq;
        int req = (int)RD32(MB(0x24)), f2 = (int)RD32(MB(0x28));
        if (req != 1 && menus_armed_sv) { if (survivor_armed()) survivor_arm(0); menus_armed_sv = 0; }
        if (req != 2 && menus_armed_lj) { if (lumberjack_armed()) lumberjack_arm(0); menus_armed_lj = 0; }
        if (req == 1) { survivor_arm(1); menus_armed_sv = 1; if (!f2) survivor_menu_set((int)RD32(MB(0x2C)), (int)RD32(MB(0x30))); }
        if (req == 2) { lumberjack_arm(1); menus_armed_lj = 1; if (!f2) lumberjack_menu_set((int)RD32(MB(0x34)), (int)RD32(MB(0x38)), (int)RD32(MB(0x3C))); }
    }
    int scr = in_menus() ? RDS16(NM_SCREEN) : -1;
    // (the request ends on Multi Play, the title and the championship list, as it always has)
    if (scr == SCR_MULTIPLAY || scr == SCR_TITLE || scr == SCR_CHAMPIONSHIP) {
        if (survivor_armed()) survivor_arm(0);
        if (lumberjack_armed()) lumberjack_arm(0);
        menus_armed_sv = menus_armed_lj = 0;
    }
    {   // (lumberjack2: picked by the player -- the Superstar Select takes the competitors, then N more picks: the lumberjacks)
        int want = lumberjack_select_picks();
        if (want && in_menus() && is_select(scr) && !menus_loading() && RDS16(0x800A9582u) == lumberjack_competitors())
            RDS16(0x800A9582u) = (s16)want;                       // (NM_SEL_PICKS: the picks the select asks for)
    }
    {   // (survivor, 2026-11-27: the same for a Survivor Series picked by the player -- the four, then the men past two a side)
        extern int survivor_select_picks(void);
        int want = survivor_select_picks();
        if (want && in_menus() && is_select(scr) && !menus_loading() && RDS16(0x800A9582u) == 4)
            RDS16(0x800A9582u) = (s16)want;
        // (svfix: the select in team order -- each Select team's whole team in turn, a Random team not on it: teams.c)
        extern void survivor_select_step(int on_select, s32 scr);
        if (!menus_loading()) survivor_select_step(in_menus() && is_select(scr), scr);
    }
    // (the QA drivers' view of the menu system: the page asked for, the rows of ours, the settings)
    u32 asked = RD32(MB(0x40)), up = RD32(MB(0x44));
    s32 first = (s32)RD32(MB(0x48));
    lj_menu = asked == 2; sv_menu = asked == 1;
    mp_lj_row = first > 0 ? first : -1; mp_sv_row = first > 0 ? first + 1 : -1;
    lj_row_shown = sv_row_shown = up == 3 && scr == SCR_EXHIBITION;
    if (asked) { sv_mc = (int)RD32(MB(0x50)); sv_mp = (int)RD32(MB(0x54)); lj_mc = (int)RD32(MB(0x58)); lj_mp = (int)RD32(MB(0x5C)); }
    int page7 = scr == SCR_EXHIBITION && !menus_loading();
    u32 wrong = RD32(0x807F3000u + 0x2E4u) != 0;                 // (the exe's count: a row drawn on a page it is not on)
    u32 mp_cur = scr == SCR_MULTIPLAY ? RD8(menu_record(SCR_MULTIPLAY) + 5) & 0xFu : 0xFu;
    u32 pg_cur = page7 ? RD8(menu_record(SCR_EXHIBITION) + 5) & 0xFu : 0xFu;
    int lj_pics = 0, sv_pic = label_survivor[100] != 0 || label_survivor[600] != 0;   // (the first start made them: not blank)
    for (u32 k = 48; k < 2096 && !lj_pics; k++) lj_pics = label_lj_count[k] != 0;
    // (the bits as they were: Multi Play's row | asked for << 4 | the page up << 5 | a row not its page's << 6 | the pictures
    //  made << 7 | the settings | the cursors | armed | Multi Play's rows of ours there)
    dbg_lj_reg = (u32)(mp_lj_row & 0xF) | (u32)(lj_menu & 1) << 4 | (u32)(page7 && up == 2) << 5 | wrong << 6 | (u32)lj_pics << 7 |
                 (u32)(lj_mc & 0x3F) << 8 | (u32)(lj_mp & 1) << 14 | mp_cur << 16 | (page7 && up == 2 ? pg_cur : 0xFu) << 20 |
                 (u32)(lumberjack_armed() & 1) << 24 | (u32)(first > 0) << 25;
    dbg_sv_reg = (u32)(mp_sv_row & 0xF) | (u32)(sv_menu & 1) << 4 | (u32)(page7 && up == 1) << 5 | wrong << 6 | (u32)sv_pic << 7 |
                 (u32)(sv_mc & 0xF) << 8 | (u32)(sv_mp & 1) << 12 | (u32)(survivor_armed() & 1) << 13 | (u32)(first > 0) << 14 |
                 (page7 && up == 1 ? pg_cur : 0xFu) << 16 | mp_cur << 20;
}
#endif

enum { RR_OFF, RR_SELECT, RR_START, RR_LIVE };
static int rr_mode;                      // where the arcade's Royal Rumble is
static int rr_open_pending;              // the player chose the Rumble row (from the pad hook)
#ifdef ARCADE_TEST
static void rr_open(int rebuild);
#endif

// ---- challenges: the winner takes over single player ------------------------------------------------
// Like a fighting game: a challenger stops single player (Story Mode or the Royal Rumble) for a
// Versus match; whoever wins it carries on in single player, where it was, as the Superstar they
// won with; the loser is out (a coin and Start challenges again). If neither player loses the
// match (a team win, a time-out) the player who was challenged keeps their place.
enum { SP_NONE, SP_STORY, SP_RUMBLE, SP_SURVIVAL };
#define NM_SLOT_WRESTLER SIXA_800A4038    // s32[4]: the wrestler in each match slot
static int sp_kind;            // what single player is in the middle of (from its Superstar Select)
static int sp_belt;            // its championship (Story Mode)
static u16 sp_pick;            // the Superstar single player plays as
static u8 sp_costume;          // (and the costume, when the Rumble's select picked it)
static int challenge_on, challenge_played, challenger = -1;
static int challenge_old;       // the match (or its entrances) on when the challenger came: not the challenge match
static int resume_pending;     // the winner goes back to where single player was
#ifdef ARCADE_TEST
static int pick_wait, pick_steps;

// The Superstar Select's pages (roster_pages_n x { 9 x (u16 ID, u16 ordinal), u16 count at +0x24, name }; R goes
// to the next one shown, L to the one before): roster.c's, since the WCW page (2026-10-30) -- not the game's
// 0x800A9990; how many, the game's thirteen or select_pages.json's
#define NM_SEL_PAGES  ((u32)roster_pages_tab)
#define SEL_PAGE_SIZE 0x38u
#define SEL_PAGES_N   roster_pages_n
static int sel_find(u16 id, int* page, int* cell) {
    if (id == 0) return 0;
    for (int p = 0; p < SEL_PAGES_N; p++) {
        u32 pg = NM_SEL_PAGES + SEL_PAGE_SIZE * (u32)p;
        u32 n = RD16(pg + 0x24);
        if (n > 9) n = 9;
        for (u32 c = 0; c < n; c++)
            if (RD16(pg + 4u * c) == id) { *page = p; *cell = (int)c; return 1; }
    }
    return 0;
}
// The Superstar under the select's cursor: its box's row (+0x62; variants.c makes it a variant's), else the game's hover
#define NM_SEL_COSTUME 0x800A9588u    // s16: the costume under the cursor (Type - 1)
static u16 sel_hover(void) {
    s16 scr = RDS16(NM_SCREEN);
    u32 rec = menu_record(scr), items = RD32(rec + 0x14);
    s32 cur = RDS16(rec + 4);
    if (is_select(scr) && GAME_PTR(items) && cur >= 0 && cur < 9) {
        u16 id = RD16(items + 0x88u * (u32)cur + 0x62u);
        if (id && id < 0x1000) return id;
    }
    return RD16(NM_SELECT_HOVER);
}
// Moves the select's cursor to a Superstar, a press at a time, and picks them -- a costume variant (variants.c) in his
// base's box, the Type arrows (C-right) to him; want_c >= 0: that costume too. pl: whose controller (-1 the game's
// controller 1, inject_press; 0 / 1 player 1's / 2's, qa_pad / qa_pad2). 1: picked; 0: on the way; -1: not there (the
// player picks).
static u32 dbg_pick_presses;   // (QA qa_variant: state.csv "forced" = the last press | how many << 16 | the cursor << 24)
static void pick_press(int pl, u16 b) { dbg_pick_presses = (dbg_pick_presses & 0xFF0000u) + 0x10000u + b; if (pl < 0) inject_press(b); else if (pl == 0) qa_pad(b); else qa_pad2(b); }
int roster_staging(void);   // (roster.c: more folder wrestlers than seats)
static int auto_pick_c(u16 want, int want_c, int pl) {
    if (inject_frames > 0 || qa_pad_frames[0] > 0 || qa_pad_frames[1] > 0) return 0;
    if (pick_wait > 0) { pick_wait--; return 0; }
    u16 h = sel_hover();
    // (2026-11-14, families: the box is the one holding that variant -- a partial family's member has a box of his own for
    //  the variants it doesn't list; the cursor's box is the page's entry for it)
    u16 hb = variant_base_of(h);
    u16 box = variant_box_for(want, want_c), hbox = variant_cursor_box();
    if (!hbox) hbox = hb ? hb : h;
    int tp, tc, cp, cc;
    // (2026-11-13, seatsroot: with the select's pages a window on more of them -- roster.c staging -- a box on a page not in
    //  the window now is reached the way a player reaches it, R page after page: the window follows; as many steps as pages)
    {   if (roster_staging() && !sel_find(box, &tp, &tc) && sel_find(hbox, &cp, &cc) && ++pick_steps <= 600) { pick_press(pl, BTN_R); pick_wait = 8; return 0; } }
    if (!sel_find(box, &tp, &tc) || !sel_find(hbox, &cp, &cc) || ++pick_steps > (roster_staging() ? 600 : 80)) return -1;
    if (hbox == box) {
        // (QA: a tour first -- C-right round the whole family and once more, then C-left, C-right; a shot each)
        if (qv_tour > 0) { pick_press(pl, qv_tour == 2 ? BTN_CL : BTN_CR); qv_tour--; pick_steps--; pick_wait = 75; return 0; }
        if (h == want && (want_c < 0 || RDS16(NM_SEL_COSTUME) == want_c)) { pick_press(pl, BTN_A); pick_steps = 0; pick_wait = 20; return 1; }
        pick_press(pl, BTN_CR);                           // (the Type arrows: on to him / his costume)
        pick_wait = qa_variant ? 75 : 20;
        return 0;
    }
    u16 b;
    if (cp != tp) b = BTN_R;                              // (round the pages shown, to its page)
    else if (cc / 3 != tc / 3) b = (tc / 3 > cc / 3) ? BTN_DD : BTN_DU;
    else b = (tc % 3 > cc % 3) ? BTN_DR : BTN_DL;
    pick_press(pl, b);
    pick_wait = 8;
    return 0;
}
static int auto_pick(u16 want) { return auto_pick_c(want, -1, -1); }

static u16 slot_wrestler_of(int pl) {
    for (int s = 0; s < 4; s++) {
        if (slot_owner[s] != pl) continue;
        u32 id = RD32(NM_SLOT_WRESTLER + 4u * (u32)s) & 0xFFFFu;
        if (id != 0 && id < 0x1000) return (u16)id;
    }
    return 0;
}

static void survival_open(void) {
    sp_kind = SP_SURVIVAL; sv_setup = 1;
    menu_choose(SCR_SINGLEPLAY, SINGLEPLAY_SURVIVAL, ACT_SURVIVAL);
}

// The challenge is decided: the loser is out, the winner carries on in single player.
static void challenge_decided(int loser) {
    int winner = loser ^ 1;
    if (winner != challenger || !active[winner]) winner = challenger ^ 1, loser = challenger;
    u16 w = slot_wrestler_of(winner);
    if (w && winner == challenger) { sp_pick = w; sp_costume = 0; }
    active[loser] = 0;
    lost_pending[loser] = 0;
    port_player[0] = winner; port_player[1] = loser;
    challenge_on = 0; challenge_played = 0; challenger = -1;
    if (sp_kind != SP_NONE) resume_pending = 1;
}

static void rumble_capture(void);
// The winner back where single player was: its championship on the list, then their Superstar at
// the select; Story Mode picks up from its chapter card (Continue). The Royal Rumble is set up again
// from where it stood (rr_open(1)), straight from the list.
static int resume_list_wait;
static void resume_single(void) {
    if (!resume_pending || phase != PLAY || game_mode != GM_STORY || goal != G_NONE || cont_player >= 0) return;
    if (!in_menus() || menus_loading() || inject_frames > 0) return;
    s16 scr = RDS16(NM_SCREEN);
    if (scr == SCR_CHAMPIONSHIP) {
        if (scr_stable < 20) { resume_list_wait = 0; return; }
        if (sp_kind == SP_RUMBLE) { resume_pending = 0; rr_open(1); return; }
        if (sp_kind == SP_SURVIVAL) { survival_open(); return; }       // (then the Superstar, below)
        RD8(menu_record(SCR_CHAMPIONSHIP) + 5) = (u8)sp_belt;
        if (++resume_list_wait < 20) return;              // (the cursor on it a moment)
        resume_list_wait = -100;
        pick_steps = 0; pick_wait = 30;
        inject_press(BTN_A);
        return;
    }
    if (is_select(scr) && (sp_kind == SP_STORY || sp_kind == SP_SURVIVAL)) {
        if (scr_stable < 30) return;
        int r = auto_pick(sp_pick);
        if (r != 0) resume_pending = 0;                  // (picked, or the player picks)
    }
}
#endif

// ---- the single-player Royal Rumble ------------------------------------------------------------------
// What the arcade's Rumble is, in the game's own terms:
//  - the set-up: the game's Royal Rumble (action 0x404) with what its pages would answer for an
//    operator's game: ORDER Random, NUMBER the operator's size, PLAYER 1P against the CPU, ARENA the
//    Royal Rumble's, its RULES' defaults (the game's own preset, func_80134140). The Superstar
//    Select is opened in the game's one-pick context (7): one box, the player's, and right after the
//    pick the game sets the match up (func_80135728, func_80136784) and goes to it (screen 42) --
//    no versus card, so who comes out is a surprise.
//  - two at the bell: the player and the first entrant. The other two ring slots are empty the way
//    a singles match leaves them: no Superstar (-1, which the match's AI, camera, physics and
//    entrances skip), nobody on the line-up (the entrance scenes stop at the first such slot).
//  - one more every interval (the operator's, 30 s by default), into an empty slot, with the
//    game's own Rumble entrance (the stage shot, the walk down; func_8011D400 starts it, action 0xA3
//    loads the Superstar). With four in, the one called waits for the next elimination.
//  - an eliminated CPU Superstar leaves: once he lands outside, his slot is emptied the same way.
#define NM_SEL_CTX      0x800A9578u   // u8: the menus' context (1 Multi Play, 7 one pick then the match, 8 Story)
#define NM_SEL_FLAGS    0x800A957Cu   // u32: the match type's set-up bits (0x200 Royal Rumble, 0x20000 random order)
#define NM_SEL_PICKS    0x800A9582u   // s16: picks the Superstar Select asks for
#define NM_SEL_COUNT    0x800A958Cu   // s16: Royal Rumble entrants (NUMBER)
#define NM_SEL_REC      0x800A95A0u   // 12-byte picks: u16 Superstar, u8 costume, u8 human
#define NM_SEL_REC_SIZE 12u
#define NM_SEL_ARENA    0x800A946Fu   // u8: ARENA row
#define NM_RR_COUNT_SRC 0x800457ACu   // s32: entrants the match takes (the select's completion sets it)
#define CTX_ONE_PICK    7
#define SEL_FLAGS_RUMBLE 0x00020200u
#define ARENA_ROYAL_RUMBLE 6
extern int arena_count(void); extern int arena_venue(int a); extern void arena_choose(int a); extern int arena_random(u32 r);   // (arena.c)
#define NM_RR_LIST     0x800BD4D0u    // u16 per entrant: Superstar (id | costume << 8 as the select has it)
#define NM_RR_TABLE_A  0x800A9358u    // u8 per entrant: costume
#define NM_RR_TABLE_B  0x800A98E0u    // u8 per entrant
#define NM_RR_COUNT    0x80159210u    // s32: entrants in this match
#define NM_RR_NEXT     0x80159214u    // s32: the next entrant (list index)
#define NM_WRESTLER    (SIXA_80159990 + 8u)
#define WRESTLER_SIZE  0x358u
#define NM_TB          SIXA_80159990    // the wrestler structs as the game's code points at them (W - 8)
#define NM_CAM_IDS     SIXA_8016B920    // s16[4]: the Superstar each slot shows the camera (-1: none)
#define NM_MATCH_MINUTES 0x8016B930u
#define NM_MATCH_SECONDS 0x8016B934u
#define NM_MATCH_FLAGS_RUMBLE 0x4000u
#define NM_RR_RULES    0x800A9950u
#define NM_RR_FIELD3DD8 (SIXA_800A3DC0 + 0x18u)   // s32 per slot (stride 0x1C): the entrant's list index
#define NM_RR_SLOT_B   SIXA_8009ED10    // s16 per slot: the entrant's table B entry
#define RR_MAX         48
#define NM_RR_SPOTS    SIX_RR_SPOTS    // s16 x, z per slot: where func_80115E54 puts a Royal Rumble's four at the bell
#define W(s)           (NM_WRESTLER + WRESTLER_SIZE * (u32)(s))
// wrestler struct fields (W): +0x00 the slot he faces, +0x0C phase, +0x7A ring (4: outside),
// +0xF4 / +0xF8 / +0xFC position (float x, y, z), +0x104 the way he faces (0..4095),
// +0x8C bit 0 out of the match, +0x98 Superstar (-1: none), +0xD0 / +0xE0 / +0xF0 the entrant on
// the way (Superstar, costume, list index), +0xE1 bit 4 in the Rumble, +0xE9 bit 0 an entrant is
// coming to the slot.
static int rr_called;          // entrants the clock has called since the bell
static int rr_due;             // called, not sent to a slot yet
static s32 rr_last_call;       // match second of the last call (the bell: 0)
static u16 rr_model[NM_SLOTS_CAP];        // an emptied slot: the Superstar its engine model still is
static int rr_rebuild;         // the Royal Rumble being set up again after a challenge
static u16 rr_rest[RR_MAX];    // (a challenge: who's still in, then everyone still to come)
static u8 rr_rest_a[RR_MAX], rr_rest_b[RR_MAX];
static int rr_rest_n, rr_kept;  // (rr_kept: how many of them were in the ring)
static int rr_next_cap;        // (... and how many had come in when it stopped)
int rr_num_offset;             // a list place -> the entrant's number (+ 1): after a challenge, the list starts again
static int rr_time0;           // (seconds of the wait for the next entrant already run)
static int rr_player_out;      // the player has been eliminated (the Rumble goes on; a continue puts him back)
static int reg_cont[NM_SLOTS_CAP];      // (Regular, RUMBLE CONTINUE: frames each human slot's CONTINUE? has run; 0: none, -1: run out)
static int rr_players_over;    // (rumbleout: the players' match over -- 1 its decision to be forced, 2 done: arcade_rr_co_call)
static int rr_reelim_slot = -1;  // (rumbleout: a player marked out again for the end check -- his elimination's time kept)
static s32 rr_reelim_time;
#ifdef ARCADE_TEST
static int rr_players_in(int slots, int not_this);
#endif
static int rr_restore_due;            // frames until he's put back (free play: no countdown)
static int rr_walk_in;                // frames the computer still has him (getting back in)
static int rr_walk_slot = -1;
static u32 rr_walk_rule;              // (the count-out rule, off while he gets back in)
int dbg_rr_interval;           // tests: seconds between entrants (0: the operator's)
// ---- the F2 Rumble settings in the game's own Royal Rumble (W10, 2026-11-07) ----------------------------------------
// The spec: the game's own Rumble screens open with F2's values; a change made there is for that match only and
// is never written back to F2. So each time Multi Play's Royal Rumble is chosen (the action 0x404 through the menus'
// action interpreter: arcade_menu_action_done) the match gets its own copy of F2's Rumble values (gm_*), and everything
// from there on -- the NUMBER page, the match's set-up, its clock -- reads the copy.
//   gm_size      SUPERSTARS IN IT (the game's NUMBER)        gm_ring      IN THE RING AT ONCE (rw_rumble_ring)
//   gm_interval  TIME BETWEEN ENTRANTS                        gm_start4    the Rumble starts with four, not two
// gm_on: the copy is for the Rumble being set up now (cleared when the menus are left for another match type).
// gm_live: the match running is such a Rumble, on the arcade's clock (its entrants called by TIME BETWEEN ENTRANTS).
static int gm_on, gm_live, gm_size = 15, gm_ring = 6, gm_interval = 30, gm_start4, gm_page_index = -1;
#ifdef ARCADE_TEST
static int rr_interval(void) {
    if (dbg_rr_interval > 0) return dbg_rr_interval;
    return gm_live ? gm_interval : rumble_interval;
}
static s32 rr_clock(void) { return RDS32(NM_MATCH_MINUTES) * 60 + RDS32(NM_MATCH_SECONDS); }
static int rr_live(void) {
    return rr_mode == RR_LIVE && RDS32(NM_MODE) == -2 && (RD32(NM_MATCH_FLAGS) & NM_MATCH_FLAGS_RUMBLE);
}
static int rr_absent(int s) { return RDS16(W(s) + 0x98) == -1; }
static int rr_cpu(int s) { return RDS32(NM_SLOT_PAD + 4u * (u32)s) == 0; }
#endif

// A Superstar off the select's pages (the CPU who starts against the player): not the player's. The
// SUPERSTARS pages (1-5, and 6-7 with the new Superstars), not the ladies' or the hidden ones.
// The same man twice: two versions of one Superstar -- a base and his costume variants (variants.c's table: the game's
// Undertaker 0x003 and No Mercy Plus's, his 1999 look, 0x00A) -- with rumble_one_each, a Royal Rumble has one of them
// (sameperson, 2026-11-27: the rule for every random draw -- never another version or variant of anyone in the
//  match, picked or drawn -- so the draws' test is variants.c same_person whatever ONE OF EACH says; a player's own picks
//  are never tested)
int same_person(u16 a, u16 b);
static u32 sp_caught;                   // (QA, qa_sameperson: the draws' refusals the old test let through -- below)
#ifdef ARCADE_TEST
static const u8 rr_rules_default[12] = { 0x0D, 0x00, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00 };
#endif
#define NM_RULE_ROWS        0x800AA044u   // u8[12]: the RULES page's choices (0: a row's first, Yes)
#define RULES_SLOT_RUMBLE 13
u32 dbg_rumble_rules_default;           // (QA: a new save's Rumble slot given them -- state.csv on the RULES page)
u32 dbg_number_setups;                  // tests: calls (QA: whether the game calls these each frame on the page)
#define NUMBER_MIN 2
#define NUMBER_MAX 40
static int number_by_one;               // the page is set up counting by one (this Rumble's ORDER is Random)
#define NP_ROWS      9
#define NP_DEF       0x16u
static u8 np_defs[NP_ROWS * NP_DEF] __attribute__((aligned(4)));
static int np_rows_on, np_rows_up;
#ifndef ARCADE_TEST
void arcade_rr_offer(u16 box) { logic_rumble_share(); plat_logic_rr_offer(box); }
int arcade_draw_lumberjacks(u16* ids, u8* looks, int n, const u16* not_these, int n_not) { logic_rumble_share(); return plat_logic_draw_lumberjacks((u32)ids, (u32)looks, n, (u32)not_these, n_not); }
int arcade_picked_lumberjacks(u16* ids, u8* looks, int from, int n) { logic_rumble_share(); return plat_logic_picked_lumberjacks((u32)ids, (u32)looks, from, n); }
int arcade_not_a_wrestler(u16 id) { logic_rumble_share(); return plat_logic_not_a_wrestler(id); }
void arcade_rr_finalize_pre(void) { logic_rumble_share(); plat_logic_rr_finalize_pre(); }
void arcade_rr_finalize_post(void) { logic_rumble_share(); plat_logic_rr_finalize_post(); }
void arcade_rr_match_setup(void) { logic_rumble_share(); plat_logic_rr_match_setup(); }
#else
static int rr_same_man(u16 a, u16 b) {
    if (a == b) return 1;
    if (!same_person(a, b)) return 0;
    if (!variant_same_man(a, b) && ++sp_caught <= 12) {   // (a version the families in play don't join: the old test drew him)
        extern void removal_s(const char* s); extern void removal_who(u32 id); extern void removal_say(void);
        removal_s("sameperson: not drawn -- "); removal_who(a); removal_s(" is the same person as "); removal_who(b); removal_say();
    }
    return 1;
}
// (QA, qa_rr_ports: the Superstars brought over from other games -- their models made as the match goes on have
// packed palettes, skel.c pal_group_guard)
static const u16 qa_ports[] = { 0x030B, 0x060E, 0x060B, 0x0509, 0x050A, 0x030C, 0x030D, 0x030E, 0x060C,
                                0x030F, 0x0409, 0x060A, 0x0408, 0x0309, 0x030A, 0x000A, 0x060D, 0x0105, 0x0106, 0x0107 };
#define QA_PORTS_N (int)(sizeof(qa_ports) / sizeof(qa_ports[0]))
static int qa_is_port(u16 id) { for (int i = 0; i < QA_PORTS_N; i++) if (qa_ports[i] == id) return 1; return 0; }
int roster_is_folder_id(u32 id);
u16 roster_folder_id_at(u32 r);
int roster_not_drawn(u16 id);       // (roster.c: the random pools' one rule -- rostertags, 2026-11-21)
int roster_class(u16 id);
int roster_rivals(u16 a, u16 b);
static u16 rr_random_superstar(u16 not_this) {
    if (qa_on == 2 && qa_rr_first > 0 && qa_rr_first < 0x1000) return (u16)qa_rr_first;   // (QA: rumblecrash's guard test)
    if (qa_on == 2 && qa_rr_folders)     // (QA, qa_rr_folders: a wrestler from a folder, any of them -- 2026-11-13)
        for (int tries = 0; tries < 8; tries++) {
            u16 id = roster_folder_id_at(rng());
            if (id && !rr_same_man(id, not_this)) return id;
        }
    // (rumblecrash, 2026-11-22: only a port this install has -- the same roster check as every other draw here
    //  (GF_RR_ELIGIBLE). The list is fixed, and since the source games became separate (2026-11-19) some of it is
    //  only there with its game: No Mercy Plus's THRASHER, drawn on an install without No Mercy Plus, had an empty
    //  match record and crashed music_rumble_late at the bell)
    if (qa_on == 2 && qa_rr_ports)
        for (int tries = 0; tries < 8; tries++) {
            u16 id = qa_ports[rng() % (u32)QA_PORTS_N];
            if (!rr_same_man(id, not_this) && plat_game_call(GF_RR_ELIGIBLE, id, 0, 0)) return id;
        }
    // (a page of the draw's -- not the ladies', the hidden ones', Create-a-Wrestler's: PAGE_NO_RANDOM -- at random,
    // one of it at random, one the game lets into its field)
    for (int tries = 0; tries < 64; tries++) {
        u32 p = rng() % (u32)(SEL_PAGES_N > 0 ? SEL_PAGES_N : 1);
        if (roster_pages_flags[p] & PAGE_NO_RANDOM) continue;
        u32 pg = NM_SEL_PAGES + SEL_PAGE_SIZE * p;
        u32 n = RD16(pg + 0x24);
        if (n == 0 || n > 9) continue;
        u16 id = RD16(pg + 4u * (rng() % n));
        if (id && id < 0x1000) id = variant_pick_member(id, rng());   // (a box's family: its costume variants have none of their own)
        if (id && id < 0x1000 && rumble_no_women && roster_not_drawn(id)) continue;   // (rostertags, 2026-11-21: an import's page has no
                                                                                      //  PAGE_NO_RANDOM: the same rule as the field's)
        if (id && id < 0x1000 && !rr_same_man(id, not_this) && plat_game_call(GF_RR_ELIGIBLE, id, 0, 0)) return id;
    }
    return not_this == 0x001 ? 0x002 : 0x001;
}

// The operator's Royal Rumble, set up as its pages leave it: the game's own Royal Rumble choice,
// then what ORDER Random, NUMBER, PLAYER 1P vs CPU, ARENA Royal Rumble and its default RULES write
// (read off the game's pages: the set-up bits, the picks, the line-up, the arena, the rules and the
// match flags and venue they lead to), then the Superstar Select's context.
// RULES as the page leaves them (a byte per choice; 0 is a row's first choice), with
//  - COUNT OUT on Lose (byte 2; 1 Hardcore, 2 No): thrown out of the ring is out of the Rumble --
//    the game's own over-the-top elimination (func_80135EE8 makes it the match rule 0x400);
//  - TIME COUNT on Yes (byte 11): each entrant's entrance (action 0xA3) starts with the game's
//    countdown, :10 down to :00 in the HUD with the buzzer at :00 (match rule 0x40000; without it
//    func_8011D400 starts the entrance past the countdown, at step 4).
// The rest: PIN No, SUBMISSION No, TKO No, ROPE BREAK No, DQ No, BLOODSHED Yes -- over the top
// rope is the only way out, as in the real Rumble (the game's own preset has PIN, SUBMISSION and
// ROPE BREAK on Yes: rr_rules_defaults puts them on No wherever a Royal Rumble's rules are preset).
// The rows (bytes 3..8) and the match rule bits func_80135EE8 makes of a row on Yes: PIN 0x20,
// SUBMISSION 0x10, TKO 0x1, ROPE BREAK 0x2, DQ 0x2000, BLOODSHED 0x800.
#define RULE_ROW_COUNT_OUT  2
#define RULE_ROW_PIN        3
#define RULE_ROW_SUBMISSION 4
#define RULE_ROW_ROPE_BREAK 6
#define NM_RULE_ROWS        0x800AA044u   // u8[12]: the RULES page's choices (0: a row's first, Yes)
static const u8 rr_rules_rumble[12] = { 0x0D, 0x05, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00 };
// func_80134140 (the RULES page's preset for the match type chosen) has run: a Royal Rumble's is
// without pins, submissions and rope breaks (the page can still turn them on).
void arcade_rules_preset_done(void) {
    if (!rules_preset_on) return;                     // (the running mode's toggle, W9: on in Arcade, off in Regular by default)
    if (!(RD32(NM_SEL_FLAGS) & 0x200u)) return;      // (the set-up bits: Royal Rumble)
    RD8(NM_RULE_ROWS + RULE_ROW_COUNT_OUT) = 0;      // COUNT OUT: Lose -- out of the ring is out
    RD8(NM_RULE_ROWS + RULE_ROW_PIN) = 1;
    RD8(NM_RULE_ROWS + RULE_ROW_SUBMISSION) = 1;
    RD8(NM_RULE_ROWS + RULE_ROW_ROPE_BREAK) = 1;
}
#define RR_COUNTDOWN 10                // seconds of an entrance's countdown (TIME COUNT)
static void rr_configure(void) {
    u32 rec = menu_record(SCR_CHAMPIONSHIP);
    u32 items = RD32(rec + 0x14);
    plat_game_call(GF_ACTION, ACT_ROYAL_RUMBLE, rec, items + CHAMP_FREE_ROW * 0x88u);   // Royal Rumble
    plat_game_call(GF_RULES_PRESET, 1, 0, 0);                                           // its rules
    RD32(NM_SEL_FLAGS) = SEL_FLAGS_RUMBLE;                                              // ORDER: Random
    plat_game_call(GF_SETTINGS_SLOT, 2, 0, 0);          // (the menus remember each match type's choices)
    RD16(NM_SEL_FLAGS + 4) = 0x0318;                                                    // (the pages visited)
    RDS16(NM_SEL_PICKS) = 4;
    // NUMBER: the operator's size. The ring slots that start empty take two places in the order
    // the game makes (the picks come first in it); they're taken out again (rr_finalize_post).
    RDS16(NM_SEL_COUNT) = (s16)(rumble_size + 2);
#ifdef NM_SIX
    // IN THE RING AT ONCE: the engine's rw_rumble_ring, read by the set-up (rw_rumble_fill); a QA scenario's own wins
    RD8(SIX_RUMBLE_RING) = (u8)(qa_ring() ? qa_ring() : rumble_ring);
#endif
    for (u32 r = 0; r < 4; r++) {                                                       // PLAYER: 1P vs CPU
        u32 p = NM_SEL_REC + r * NM_SEL_REC_SIZE;
        RD16(p) = 0xFFFF; RD8(p + 2) = 0xFF; RD8(p + 3) = r == 0;
    }
    int qa_ar = qa_on == 2 && qa_arena >= 1 && qa_arena <= arena_count();   // (QA: the scenario's arena -- ours too, arena.c)
    arena_choose(qa_ar ? qa_arena - 1 : -1);
    RD8(NM_SEL_ARENA) = qa_ar ? (u8)arena_venue(qa_arena - 1) : (u8)ARENA_ROYAL_RUMBLE;   // ARENA
    for (u32 i = 0; i < 12; i++) RD8(NM_RULE_ROWS + i) = rr_rules_rumble[i];            // RULES
    RD32(NM_RR_RULES) = 0x00040C00u;                                                    // (what they make)
    RD32(SIXA_800AA078 + 0xCu) = 0xFFFFFFFFu;
    RD8(0x800A3E31u) = 0xFF; RD8(0x800A9461u) = 0xFF;
    // the choices as the pages record them: ORDER, PLAYER, ARENA, RULES, -, NUMBER
    // (QA: a scenario's arena instead -- the Titantron's entrances at RAW IS WAR, 2026-10-28)
    u8 venue = qa_ar ? (u8)arena_venue(qa_arena - 1) : (u8)ARENA_ROYAL_RUMBLE;
    RD8(0x80158154u) = 0; RD8(0x80158155u) = 3; RD8(0x80158156u) = venue; RD8(0x80158157u) = 1;
    RD8(0x80158158u) = 0xFF; RD8(0x80158159u) = (u8)(rumble_size + 2);
    RD32(NM_MATCH_FLAGS) = NM_MATCH_FLAGS_RUMBLE | 0xFu;                                // the match flags and
    RD8(NM_VENUE - 1) = 5; RD8(NM_VENUE) = venue;                                       // venue they lead to
    RD8(NM_SEL_CTX) = CTX_ONE_PICK;
}
static void rr_open(int rebuild) {
    rr_configure();
    gm_live = 0; gm_on = 0;              // (the arcade's own Rumble: F2's values, not a game-menu match's copy -- W10; after
                                         //  rr_configure, whose own Royal Rumble action would have taken a copy)
    rr_rebuild = rebuild;
    rr_player_out = 0;
    rr_mode = RR_SELECT;
    RDS16(NM_SCREEN_CHANGED) = 1;
    if (!rebuild) { menu_change(SCR_SELECT); return; }
    // after a challenge the winner goes on as who they won with: no select, the match at once
    u32 p = NM_SEL_REC;
    RD16(p) = sp_pick; RD8(p + 2) = sp_costume;
    plat_game_call(GF_SELECT_DONE, 1, 0, 0);
    plat_game_call(GF_FINALIZE, 0, 0, 0);
    menu_change(SCR_MATCH);
}

// The menus' action interpreter (func_8010F0A8) has run an action (W10). 0x404 is Multi Play's Royal Rumble: it has
// just reset the pages' remembered choices (func_8010D874(0): NUMBER's, 0x80158159, to -1). The match gets its copy of
// F2's Rumble values, and the game's own NUMBER page and Start's skip-ahead (func_8010CE74, which reads 0x80158159
// before anything else) start from F2's SUPERSTARS IN IT: written as the page's remembered NUMBER (a byte, 4..40 there).
#define ACT_RUMBLE_MP     0x0404
#define NM_PAGES_NUMBER   0x80158159u   // s8: the NUMBER page's remembered count (-1: none)
void arcade_menu_action_done(s32 action) {
    if (action != ACT_RUMBLE_MP) return;
    gm_on = 1; gm_live = 0;
    gm_size = rumble_size; gm_ring = rumble_ring; gm_interval = rumble_interval; gm_start4 = rumble_start4;
    int n = gm_size < 4 ? 4 : gm_size > 40 ? 40 : gm_size;
    RDS8(NM_PAGES_NUMBER) = (s8)n;
    gm_page_index = n >> 2;               // (where the page's widget starts: a different index at its confirm is a change)
}
// The NUMBER page is about to be set up (func_8012E934), or Start skips ahead past it (func_8010CE74) (W10): both read
// the remembered NUMBER first -- and ORDER's confirm resets it (func_8010D874(2 / 4) when its row differs from the one
// remembered: the first run, 2026-11-07, showed the page at 40, the match type's record, not F2's 12). So the match's
// own count goes in just before either reads it.
void arcade_number_setup(void) {
    dbg_number_setups++;
    if (!gm_on || !(RD32(NM_SEL_FLAGS) & 0x200u)) return;
    int n = gm_size < 4 ? 4 : gm_size > 40 ? 40 : gm_size;
    RDS8(NM_PAGES_NUMBER) = (s8)n;
    gm_page_index = n >> 2;
}
static int np_page_index_was[4];         // (the new rows' values as the page opened: a different one at the confirm is a change)
static u32 number_row(void) {            // (the page's widget row: screen 9's first)
    u32 items = RD32(menu_record(9) + 0x14);
    return GAME_PTR(items) ? items : 0;
}
// ---- the Rumble's own rows on the NUMBER page (W10b, phase 3) ----
// The F2 Rumble settings the game's screen lacks, as rows of its own NUMBER page -- the champ_versus_defs way: the page
// table (0x8014DFC8: { defs, u8 count } a screen) says 8 for screen 9, its definitions moved into the mod's memory with
// six more after the game's two (the rows are built from the table as the menus start: the pool has room). Each new
// setting is a widget row like NUMBER's own (a type-5 row: UP / DOWN steps it, the game's big number shows it through
// its label's multiplier and offset) under a caption of its own: a picture of its name in the menus' lettering, made the
// way the stories' list makes its rows (label_text_render), its picture label lent while the page is up. LEFT / RIGHT
// go from one setting to the next (UP / DOWN are the values'). A on any of them is the page's own confirm (0x41C).
//   rows 0, 1  NUMBER (the game's widget, counting by one for ORDER Random) and its caption (the game's)
//   rows 2, 3  IN THE RING AT ONCE  4..32         (any ORDER but the teams one, whose ring is its four teams -- 2026-11-15:
//              the order the players pick has its ring filled by the mod, gm_fill_ring; it was ORDER Random only)
//   rows 4, 5  TIME BETWEEN ENTRANTS 10..95 s, x5 (the big number has two digits: F2's 100..120 show as 95 and the match
//              keeps F2's own unless the page is changed)
//   rows 6, 7  STARTS WITH 2 or 4 (x2 + 2)
//   row 8      NUMBER's caption as a picture like the other three ("Number of Superstars", "Number of Teams" for the teams
//              ORDER), in row 1's place while the rows are up -- row 1, the game's text caption, hidden then (rumblemenu)
// The other match type with a NUMBER tab (counting 3..16) gets the page as the game has it: the new rows hidden. The rows
// are up for every ORDER of a game-menu Rumble (requirement 2026-11-15: for every Rumble choice); only ORDER
// Random's NUMBER counts by one (the others' players pick every entrant: the game's steps of four).
// Which setting LEFT / RIGHT is on (rumblemenu 2026-11-25, a play-test report: nothing showed which one was selected): its caption lit
// as the game lights a picture row under the cursor -- the ORDER page's Random, the championship list's titles: the
// row's +0x57 at 0, which the picture rows' drawer (func_80123588) draws in the lit colour with the pulsing frame round
// it; the others at 0x80, as the game leaves a row that isn't. The game lights only a row the cursor is on (or one with
// the 0x10 draw flag), and a caption is never the cursor's row -- it is linked to its number (def +0x10), and a linked
// row's update (func_801079B4) always puts it unlit -- so the page's update hook lights the current setting's caption
// after that update has run (np_caption_light).
#define NP_PAIRS     8                    // (rows 0..7: the four settings, widget and caption; row 8 NUMBER's picture caption)
#define NP_CAP_NUM_ROW 8
#define NP_DEFS_ROM  0x8014CCA0u          // (the page's two definitions in ovl_c's data)
// (each setting's place: x, y -- from run 193858's shot, in the page's own units: 1 ~ 4.2 px of a 960-px picture; a
//  number's top ~ 304 px + 4.06 y; the game's text caption at the row's own y draws ~80 px above its number; a picture
//  caption ~205 px lower than a text row at the same y -- so the pictures go 33 units above their widgets)
// (2026-11-15, a playtest: the Rumble options page's labels overlapped the title and the tab bar. At y -30 the top row's
//  numbers (~217 px tall) covered the tab bar (~170..222 px) and its captions sat on the title: the game's "Number of Superstars"
//  over "royal rumble", ours over the tabs -- QA 2026-11-15_094928 shot 125.0s shows it too. Now everything below the tab bar: the
//  top row's numbers from ~300 px (y -1), the bottom row's from ~584 (y 69, ending ~809, clear of START / Decide); the game's
//  text caption (65 px tall, ~128 px above its number at its widget's own y) put 13 lower, ~10 px above its number as ours are.)
// (2026-11-25, rumblemenu -- a play-test report: the bottom row's "30" and "5" hung below the panel. At y 69 the bottom numbers ended
//  ~780 px, ~45 px into the dark bar the page's START / Decision sits on (its top edge ~735 px); the stock page has one
//  number, up top, and no clipping of its own. Now the bottom row is 13 units up (y 56: its numbers ~518..725 px, inside the
//  panel), the top row 3 up (y -4: ~267..455 px, its caption still under the tab bar) and the picture captions 3 units
//  nearer their numbers (-30), so each caption keeps clear of the number above it.)
static const s16 np_xy[4][2] = { { -76, -4 }, { 76, -4 }, { -76, 56 }, { 76, 56 } };
#define NP_CAP_DY_TEXT 13                  // (the game's caption: from its widget's y, down to sit just over its number)
#define NP_CAP_DY_PIC  (-30)               // (ours, pictures)
static const u16 np_label[4] = { 0x0800, 0x0800, 0x0850, 0x0822 };   // (x1, x1, x5, x2 + 2)
static const s8 np_min[4] = { NUMBER_MIN, 4, 2, 0 }, np_max[4] = { NUMBER_MAX, NM_SLOTS_CAP, 19, 1 };
#define NP_CAP_LABEL0 0x8528               // (captions' picture labels lent on the page: PPV / KotR MATCH types, never up with it)
static const char* const np_caption[4] = { "In the Ring at Once", "Entry Time (sec)", "Starts With", "Number of Superstars" };
static u8 np_cap_ok[4];
static u16 np_lend_was[4][2];
static int np_row1_hidden;                // (the game's caption row hidden by us -- shown again on a page without the rows)
static int np_cap_num_teams;              // (NUMBER's caption as made: 1 "Number of Teams")
static int np_lent;                       // (captions lent)
static int label_text_render(u8* t, const char* text);
// An overlay was loaded (both modes): while ovl_c's data is as the ROM has it, the page table says 8 rows for screen 9.
static void number_page_defs(void) {
    if (!title_loaded()) return;
    if (RD32(PAGE_ENTRY(9)) != NP_DEFS_ROM || RD8(PAGE_ENTRY(9) + 4) != 2) { np_rows_on = RD32(PAGE_ENTRY(9)) == (u32)np_defs; return; }
    for (u32 k = 0; k < 2 * NP_DEF; k++) np_defs[k] = RD8(NP_DEFS_ROM + k);
    for (int r = 2; r < NP_ROWS; r++)                       // (a widget like row 0, a caption like row 1; row 8 a caption)
        for (u32 k = 0; k < NP_DEF; k++) np_defs[(u32)r * NP_DEF + k] = np_defs[(u32)(r < NP_PAIRS ? (r & 1) : 1) * NP_DEF + k];
    // the caption rows take a picture row's style -- the championship list's Women's row, a 128-px picture label
    for (int r = 3; r < NP_ROWS; r += 2) { np_defs[(u32)r * NP_DEF + 0xE] = RD8(CHAMP_WOMENS_DEF + 0xE); np_defs[(u32)r * NP_DEF + 0xF] = RD8(CHAMP_WOMENS_DEF + 0xF); }
    np_defs[(u32)NP_CAP_NUM_ROW * NP_DEF + 0xE] = RD8(CHAMP_WOMENS_DEF + 0xE); np_defs[(u32)NP_CAP_NUM_ROW * NP_DEF + 0xF] = RD8(CHAMP_WOMENS_DEF + 0xF);
    for (int g = 0; g < 4; g++) {
        u32 w = (u32)(2 * g) * NP_DEF, c = w + NP_DEF;
        *(s16*)&np_defs[w + 0] = np_xy[g][0]; *(s16*)&np_defs[w + 2] = np_xy[g][1];
        *(s16*)&np_defs[c + 0] = np_xy[g][0]; *(s16*)&np_defs[c + 2] = (s16)(np_xy[g][1] + (g ? NP_CAP_DY_PIC : NP_CAP_DY_TEXT));
        // links: up / down the widget's own (the values'); left / right round the four settings
        np_defs[w + 6] = (u8)(2 * g); np_defs[w + 7] = (u8)(2 * g);
        np_defs[w + 8] = (u8)(2 * ((g + 3) & 3)); np_defs[w + 9] = (u8)(2 * ((g + 1) & 3));
        np_defs[c + 6] = np_defs[c + 7] = np_defs[c + 8] = np_defs[c + 9] = (u8)(2 * g + 1);
        if (g) { *(u16*)&np_defs[c + 0xA] = (u16)(NP_CAP_LABEL0 + g - 1); *(u16*)&np_defs[c + 0x12] = 0xFFFF; }
        *(s16*)&np_defs[c + 0x10] = (s16)(2 * g);        // (each caption linked to its own number: its wobble -- row 1 is the game's, to 0)
    }
    {   // row 8: NUMBER's picture caption, where the other pictures sit over their numbers; linked to row 0
        u32 c = (u32)NP_CAP_NUM_ROW * NP_DEF;
        *(s16*)&np_defs[c + 0] = np_xy[0][0]; *(s16*)&np_defs[c + 2] = (s16)(np_xy[0][1] + NP_CAP_DY_PIC);
        np_defs[c + 6] = np_defs[c + 7] = np_defs[c + 8] = np_defs[c + 9] = (u8)NP_CAP_NUM_ROW;
        *(u16*)&np_defs[c + 0xA] = (u16)(NP_CAP_LABEL0 + 3); *(u16*)&np_defs[c + 0x12] = 0xFFFF;
        *(s16*)&np_defs[c + 0x10] = 0;
    }
    RD32(PAGE_ENTRY(9)) = (u32)np_defs;
    RD8(PAGE_ENTRY(9) + 4) = NP_ROWS;
    np_rows_on = 1;
}
static u32 np_row(int r) { u32 it = number_row(); return it ? it + (u32)r * 0x88u : 0; }
// the captions' pictures, made once each (the game's text maker can be out of room a moment: tried again next frame)
static u32 np_cap_file(int k) { return k < 3 ? FILE_NP_CAP0 + (u32)k : FILE_NP_CAP_NUM; }
static void np_captions_make(void) {
    int teams = (RD32(NM_SEL_FLAGS) & 0x10000u) != 0;          // (NUMBER's caption: the teams ORDER counts teams)
    if (np_cap_ok[3] && np_cap_num_teams != teams) np_cap_ok[3] = 0;
    for (int k = 0; k < 4; k++)
        if (!np_cap_ok[k] && label_text_render(np_cap_tex[k], k == 3 && teams ? "Number of Teams" : np_caption[k])) {
            np_cap_ok[k] = 1;
            if (k == 3) np_cap_num_teams = teams;
            plat_game_call(GF_SPRITE_RELEASE, np_cap_file(k), 0, 0);
        }
}
// the captions' labels lent while the page is up, given back as soon as it isn't (as Regular's Custom Story label)
static void np_captions_lend(int up) {
    if (up && !np_lent) {
        for (int k = 0; k < 4; k++) { np_lend_was[k][0] = RD16(LABEL_ENTRY(NP_CAP_LABEL0 + k)); np_lend_was[k][1] = RD16(LABEL_ENTRY(NP_CAP_LABEL0 + k) + 2); }
        np_lent = 1;
    }
    if (up) for (int k = 0; k < 4; k++) { RD16(LABEL_ENTRY(NP_CAP_LABEL0 + k)) = (u16)np_cap_file(k); RD16(LABEL_ENTRY(NP_CAP_LABEL0 + k) + 2) = 9; }
    else if (np_lent) {
        if (title_loaded()) for (int k = 0; k < 4; k++) { RD16(LABEL_ENTRY(NP_CAP_LABEL0 + k)) = np_lend_was[k][0]; RD16(LABEL_ENTRY(NP_CAP_LABEL0 + k) + 2) = np_lend_was[k][1]; }
        np_lent = 0;
    }
}
static void number_row_put(u32 row, int v, int show_from) {
    RD8(row + 0x4C) = (u8)v; RD8(row + 0x4D) = (u8)show_from; RD8(row + 0x4E) = (u8)v;
    RDS16(row + 0x62) = (s16)v; RDS16(row + 0x50) = (s16)(v << 7);
}
// func_8012E934 (the page's set-up) has returned: the widget made to count by one, the match's count in it.
void arcade_number_setup_done(void) {
    number_by_one = 0; np_rows_up = 0;
    // (the new rows only for a game-menu Rumble -- hidden on the other NUMBER pages, the game's own as they are)
    if (np_rows_on) for (int r = 2; r < NP_ROWS; r++) { u32 x = np_row(r); if (x) RD8(x + 0x4B) = 1; }
    if (np_rows_on && np_row1_hidden) { u32 x = np_row(1); if (x) RD8(x + 0x4B) = 0; np_row1_hidden = 0; }   // (the game's caption back)
    if (!gm_on || !(RD32(NM_SEL_FLAGS) & 0x200u)) return;
    u32 row = number_row();
    if (!row) return;
    int v = gm_size < NUMBER_MIN ? NUMBER_MIN : gm_size > NUMBER_MAX ? NUMBER_MAX : gm_size;
    if (RD32(NM_SEL_FLAGS) & 0x20000u) {             // (ORDER Random: NUMBER counts by one)
        RD16(row + 0x60) = 0x0800;                                   // (x 1 + 0: the value as it is)
        RD16(row + 0x4A) = (u16)((RD16(row + 0x4A) & 0x00FFu) | 0xF000u);   // (no min / max: the page's own code steps it)
        number_row_put(row, v, v);
        number_by_one = 1;
    }
    if (!np_rows_on) return;
    // (the teams ORDER, 0x10000: one slot a team, its men coming in turn -- its ring is its four teams, no row for it)
    int teams = (RD32(NM_SEL_FLAGS) & 0x10000u) != 0;
    for (int r = teams ? 4 : 2; r < NP_ROWS; r++) { u32 x = np_row(r); if (x) RD8(x + 0x4B) = 0; }
    { u32 x = np_row(1); if (x && !RD8(x + 0x4B)) { RD8(x + 0x4B) = 1; np_row1_hidden = 1; } }   // (NUMBER's caption: ours, row 8)
    { u32 x = np_row(NP_CAP_NUM_ROW); if (x) RD16(x + 0x60) = (u16)(NP_CAP_LABEL0 + 3); }
    np_rows_up = 1;
    // the new rows (phase 3): each widget its value from the match's copy, as the game's own set-up does row 0 (its
    // limits as row 0's, its label the value's format); each caption its lent picture
    int iv = gm_interval / 5; if (iv > 19) iv = 19; if (iv < 2) iv = 2;
    int val[4] = { v, gm_ring, iv, gm_start4 ? 1 : 0 };
    for (int g = 1; g < 4; g++) {
        u32 w = np_row(2 * g), c = np_row(2 * g + 1);
        if (!w || !c) continue;
        int x = val[g] < np_min[g] ? np_min[g] : val[g] > np_max[g] ? np_max[g] : val[g];
        RD16(w + 0x60) = np_label[g];
        RD16(w + 0x4A) = (u16)((RD16(row + 0x4A) & 0x00FFu) | 0xF000u);
        // (as the game's set-up leaves its own widget: the fields the menus' loop and the drawer read besides the value --
        //  +0x52 the step's direction, +0x54 the drawer's colour source, +0x5A the row's help, +0x74 the value's source;
        //  the loop steps a type-5 row only with +0x74 and +0x52 at 0 -- the first run's new rows took no UP / DOWN)
        RD16(w + 0x52) = RD16(row + 0x52); RD16(w + 0x54) = RD16(row + 0x54);
        RD16(w + 0x5A) = RD16(row + 0x5A); RD16(w + 0x74) = RD16(row + 0x74);
        number_row_put(w, x, x);
        RD16(c + 0x60) = (u16)(NP_CAP_LABEL0 + g - 1);
    }
    np_page_index_was[0] = v; np_page_index_was[1] = val[1]; np_page_index_was[2] = iv; np_page_index_was[3] = val[3];
}
// The game has two "no limits" conventions for a widget row and they can't both hold at once: the menus' loop takes
// +0x4A & 0xFF00 == 0xF000 (min 15, max 0) as none (L_801115D4), while the rows' own per-frame update
// (func_801079B4, L_801082B0 -- called for each row by func_80108C54) takes min == max as none and otherwise clamps
// +0x4E into min..max -- with 0xF000 it put every value to 15 (runs 191433..192719). So for this page's widget rows,
// while that update runs the limits read min == max (0); after it, 0xF000 again for the loop.
static u32 row_update_at, np_cap_update_at;
static int np_cap_update_widget;
void arcade_row_update(u32 row) {
    row_update_at = 0; np_cap_update_at = 0;
    if (!(number_by_one || np_rows_up) || !in_menus() || RDS16(NM_SCREEN) != 9) return;
    if (np_rows_up) {                     // (a caption: lit after the update when its setting is the cursor's -- np_caption_light)
        static const u8 caps[4] = { NP_CAP_NUM_ROW, 3, 5, 7 };   // (the four captions: NUMBER's, then IN THE RING's, ENTRY TIME's, STARTS WITH's)
        for (int g = 0; g < 4; g++) if (row == np_row(caps[g])) { np_cap_update_at = row; np_cap_update_widget = 2 * g; return; }
    }
    int r = -1;
    for (int k = number_by_one ? 0 : 2; k < (np_rows_up ? NP_PAIRS : 1); k += 2) if (row == np_row(k)) r = k;
    if (r < 0) return;
    RD16(row + 0x4A) = (u16)(RD16(row + 0x4A) & 0x00FFu);
    row_update_at = row;
}
// (np_caption_light: the update has put the caption unlit, +0x57 0x80, as for any linked row; the current setting's is lit,
//  0 -- what the update gives a row under the cursor -- so the drawer draws it in the lit colour with its pulsing frame)
static void np_caption_light(void) {
    u32 c = np_cap_update_at;
    np_cap_update_at = 0;
    if (!c || (RD8(c + 0x4B) & 1u)) return;
    int cur = RD8(menu_record(9) + 5);
    if (cur == np_cap_update_widget && RD8(c + 0x56) == 0xFF) RD8(c + 0x57) = 0;
}
void arcade_row_update_done(void) {
    if (np_cap_update_at) np_caption_light();
    if (!row_update_at) return;
    RD16(row_update_at + 0x4A) = (u16)((RD16(row_update_at + 0x4A) & 0x00FFu) | 0xF000u);
    row_update_at = 0;
}
// Each frame (both modes, the universal part of arcade_frame): on the page counting by one, the value kept within
// 2..40 -- past 40 round to 2, below 2 round to 40, as the game's own min / max wrap; the number shows from where it was.
static void number_page_frame(int hold_limits) {
    int up = np_rows_up && in_menus() && RDS16(NM_SCREEN) == 9;
    if (!hold_limits) { if (up) np_captions_make(); np_captions_lend(up); }   // (the captions: from the frame task)
    if (!number_by_one && !np_rows_up) return;
    if (!in_menus() || RDS16(NM_SCREEN) != 9) return;
    u32 row = number_row();
    if (!row) return;
    // (the limits held at "none" each frame: something of the page's own ORs the game's 0x1A00 -- min 1, max 10 -- back in
    //  after its set-up, which with ours made min 15 / max 10 and sent every value to 15, run 191433)
    // (only from the controller read, the game's own thread, before the menus' loop: not from the frame task, which could
    //  land in the middle of the row's update -- arcade_row_update)
    for (int g = number_by_one ? 0 : 1; g < (np_rows_up ? 4 : 1); g++) {   // (row 0 the game's own unless by one)
        u32 w = np_row(2 * g);
        if (!w) continue;
        if (hold_limits) { RD16(w + 0x4A) = (u16)((RD16(w + 0x4A) & 0x00FFu) | 0xF000u); RD16(w + 0x60) = np_label[g]; }
        int v = RDS8(w + 0x4C);
        if (v > np_max[g]) number_row_put(w, np_min[g], RDS8(w + 0x4D));
        else if (v < np_min[g]) number_row_put(w, np_max[g], RDS8(w + 0x4D));
    }
}
// The NUMBER page's confirm (func_8012E9F0) has run (W10): it made NM_SEL_COUNT the widget's index x 4. Unchanged on
// the page, the match keeps F2's own count (any 2..40, not just steps of four); changed there, that is the match's.
void arcade_number_confirm_done(void) {
    if (!gm_on) return;
    if (number_by_one) {                 // (W10b: the page's own value, by one -- the game's confirm made it x 4)
        u32 row = number_row();
        if (row) {
            int v = RDS8(row + 0x4E);
            if (v >= NUMBER_MIN && v <= NUMBER_MAX) gm_size = v;
        }
        RDS16(NM_SEL_COUNT) = (s16)(gm_size < 4 ? 4 : gm_size);   // (the four picks start it: at least four in the order)
        RDS8(NM_PAGES_NUMBER) = (s8)gm_size;                         // (the page's memory: as it was left)
    } else {
        s32 n = RDS16(NM_SEL_COUNT);
        if ((n >> 2) != gm_page_index) gm_size = n;
    }
    if (np_rows_up) {                    // (the new rows, any ORDER: a value changed on the page is the match's)
        for (int g = 1; g < 4; g++) {
            u32 w = np_row(2 * g);
            if (!w || RD8(w + 0x4B)) continue;   // (hidden: the teams ORDER's ring)
            int v = RDS8(w + 0x4E);
            if (v < np_min[g] || v > np_max[g] || v == np_page_index_was[g]) continue;
            if (g == 1) gm_ring = v; else if (g == 2) gm_interval = v * 5; else gm_start4 = v != 0;
        }
    }
}
// The game-menu Rumble's start (W10, the spec 2026-11-07: one on one by default (two at the bell, then one per
// interval); a toggle makes it start with 4): the slots past the start (CPU ones -- a human is never left out of the
// bell) are emptied as the arcade's own start has them (no Superstar, no controller: rr_absent), their men back to
// coming in order (the game's order list has the slots' men first, so the next one called is the first of them). The
// clock (arcade_rr_frame, TIME BETWEEN ENTRANTS) calls the rest. ORDER Random only gets the field drawn again with NO
// WOMEN / ANNOUNCERS and ONE UNDERTAKER (the players didn't choose who's in it), the four at the start kept.
static int rr_draw_field_from(int from, int w);
// IN THE RING AT ONCE for the ORDER whose players pick every entrant (match kind 0x40000; 2026-11-15, requirement: the
// Rumble's options for every choice, not only Random). The six-man engine's end of the Rumble's set-up (rw_rumble_fill,
// six-engine rw/r_menu.c) fills slots 4 on only for a drawn field and leaves this ORDER at the stock four. But its order
// list is made the same way -- the picks in order (func_8013486C copies every pick into 0x800BD4D0), the first four in
// slots 0..3 -- so its ring is filled here as rw_rumble_fill fills a drawn one: entrants 4 .. n-1 into slots 4 .. n-1
// (the Superstar, costume, the computer's controller, the entrant's level) and the match's count n (rw_match_count,
// which the match overlay reads as it starts); gm_start then empties those past the start as for any ORDER. Fewer than
// six in the ring stays four, as the engine has it. Not the teams ORDER (0x10000): one slot a team, its men in turn.
#ifdef NM_SIX
#define RR_ENTRANT_COSTUME 0x800A9358u     // u8 per entrant (rw_rumble_fill's ROSTER_COST)
#define RR_ENTRANT_LEVEL   0x800A98E0u     // u8 per entrant: the computer's level (ROSTER_LEVEL)
static void gm_fill_ring(void) {
    u32 kind = RD32(NM_SEL_FLAGS);
    if (!(kind & 0x200u) || !(kind & 0x40000u) || (kind & 0x30000u)) return;
    s32 n = RD8(SIX_RUMBLE_RING), entrants = RDS16(NM_SEL_COUNT);
    if (n > entrants) n = entrants;
    if (n > NM_SLOTS_CAP) n = NM_SLOTS_CAP;
    if (n < 6 || RDS32(SIX_MATCH_COUNT) >= n) return;
    for (s32 i = 4; i < n; i++) {
        RDS32(NM_SLOT_WRESTLER + 4u * (u32)i) = RD16(NM_RR_LIST + 2u * (u32)i);
        RDS32(SIXA_800A8958 + 4u * (u32)i) = RD8(RR_ENTRANT_COSTUME + (u32)i);
        RDS32(NM_SLOT_PAD + 4u * (u32)i) = 0;
        RD16(SIXA_8009ED10 + 2u * (u32)i) = RD8(RR_ENTRANT_LEVEL + (u32)i);
    }
    RDS32(SIX_MATCH_COUNT) = n;
}
#else
static void gm_fill_ring(void) {}
#endif
static void gm_start(void) {
    int slots = RDS32(SIX_MATCH_COUNT);
    if (slots < 4) slots = 4;
    if (slots > NM_SLOTS_CAP) slots = NM_SLOTS_CAP;
    int keep = gm_start4 ? 4 : 2;
    if (keep > gm_size && gm_size >= NUMBER_MIN) keep = gm_size;   // (never more at the bell than there are in it)
    for (int s = 0; s < 4; s++) { s32 pad = RDS32(NM_SLOT_PAD + 4u * (u32)s); if (pad > 0 && s + 1 > keep) keep = s + 1; }
    for (int s = keep; s < slots; s++) {
        if (RDS32(NM_SLOT_PAD + 4u * (u32)s) > 0) continue;
        RDS32(NM_SLOT_WRESTLER + 4u * (u32)s) = -1;
        RDS32(NM_SLOT_PAD + 4u * (u32)s) = -1;
        if (s < 4) RD16(NM_SEL_REC + (u32)s * NM_SEL_REC_SIZE) = 0xFFFF;
    }
}
// The menus set the match up from the picks (func_80136784): the order is made from the picks and
// the roster at random (func_8013486C), the slots from the picks.
void arcade_rr_finalize_pre(void) {
    lumberjack_finalize_pre();                   // (lumberjack2: a Lumberjack tornado tag: the RULES page's tag row tornado, for now)
    { extern void survivor_finalize_pre(void); survivor_finalize_pre(); }   // (survivor: a Survivor Series' tag row never tornado, for now)
    // (W10) a Royal Rumble from the game's own menus with the match's copy of F2's values: IN THE RING AT ONCE for this
    // match (written each time: the engine's byte otherwise keeps whatever the last Rumble left -- discovery D2), and for
    // ORDER Random SUPERSTARS IN IT (four at least: the four picks start it)
    if (rr_mode == RR_OFF && gm_on && RD8(NM_SEL_CTX) == CONTEXT_RUMBLE && (RD32(NM_SEL_FLAGS) & 0x200u)) {
#ifdef NM_SIX
        RD8(SIX_RUMBLE_RING) = (u8)(qa_ring() ? qa_ring() : gm_ring);
#endif
        if (RD32(NM_SEL_FLAGS) & 0x20000u) RDS16(NM_SEL_COUNT) = (s16)(gm_size < 4 ? 4 : gm_size > 40 ? 40 : gm_size);
        // (2 or 3, W10b: the game's order is made of four at least -- the picks -- and cut to that many after it, below)
        gm_live = 2;                                // (the post below takes it on)
        return;
    }
    if (rr_mode != RR_SELECT) return;
    u16 me = RD16(NM_SEL_REC);
    RD8(NM_SEL_REC + 3) = 1;
    if (!rr_rebuild && me != 0xFFFF && me < 0x1000) { sp_pick = me; sp_costume = RD8(NM_SEL_REC + 2); }   // (who single player goes on as)
    if (rr_rebuild) {
        for (int k = 0; k < rr_kept && k < 3; k++) {
            u32 p = NM_SEL_REC + (u32)(k + 1) * NM_SEL_REC_SIZE;
            RD16(p) = rr_rest[k]; RD8(p + 2) = rr_rest_a[k]; RD8(p + 3) = 0;
        }
        return;
    }
    u32 p = NM_SEL_REC + NM_SEL_REC_SIZE;
    RD16(p) = rr_random_superstar(me); RD8(p + 2) = 0; RD8(p + 3) = 0;
}
// The game's random field (func_8013486C) takes one Superstar from each select page in turn (page 1,
// page 2, ... the ladies, the others, the hidden ones, page 1 again), so who comes when follows the
// pages. The arcade draws the whole field again from the same Superstars (the pages', those the game
// lets into its field), in a shuffled order: after the player and the first entrant, anyone can come
// out next. Costumes as the game picks them (1 or 2). -> the entrants in the list
#define NM_SEL_PAGE_TABLE (NM_SEL_PAGES + 0x24u)   // the select's pages: u16 how many, 0x38 bytes each (roster.c's)
#define SEL_PAGE_SLOTS ((u32)SEL_PAGES_N)   // (the game's field went through its 12; now every page there is)
// The women (the ladies' page, Linda McMahon, Mae Young, the Kat, Ho: IDs 0x702.. 0x7xx and 0x8xx --
// Chyna, 0x701, is one of the Superstars), Earl Hebner and Jim Ross (0x903, 0x904): kept out of the
// Rumble's field with the operator's NO WOMEN / ANNOUNCERS IN THE RUMBLE.
// Changed for new features (Ultimate No Mercy) -- rostertags, 2026-11-21 (requirement: Revenge and WM2000
// wrestlers marked as women or announcers, and counted in that setting): the one rule every random pool takes, roster.c
// roster_not_drawn -- a folder's "class" (the importers write it: Revenge's valets and managers, WrestleMania 2000's women,
// announcers, officials, managers), else the numbers above, as before. So the setting keeps the imports' women and
// announcers out too (the Lumberjack draw always: lj_drawing).
static int rr_not_a_wrestler(u16 id) {
    return roster_not_drawn(id);
}
// (from: the places kept as they are -- the arcade's 2, the player and the first entrant; a game-menu Rumble's 4, the
// four picks -- nobody drawn the same man as one of them)
// (2026-11-13, seatsroot) The draw's pool holds 128; it used to stop there, so with more Superstars on the pages than that
// the ones after the 128th (in page order) were never drawn. Past 128 now each further one replaces one of the pool at
// random (a reservoir: each of the n has the same 128-in-n chance), so anyone on any page can be drawn; up to 128 nothing
// changes, not even the random numbers used. The pool is what the field is drawn from, never more than the field's 101
// places can take: an "at once" size, not a count of who can be in it. With the select's pages a window (roster.c
// staging), the boxes come from every page of the whole layout (roster_boxes_to_rumble), not the window's.
int roster_boxes_to_rumble(void);
void roster_probe(int on);
#define RR_KEEP_MAX 16                  // (survivor round 6: the men already in a match a draw keeps clear of -- a Survivor Series'
                                        //  four and its picked men: up to 16; a Rumble's kept places 2 or 4)
static u16 rr_pool[128], rr_pool_keep[RR_KEEP_MAX];
static int rr_pool_n, rr_pool_past, rr_from;
static int lj_drawing;                          // (the pool drawn for a Lumberjack match's lumberjacks: arcade_draw_lumberjacks)
void arcade_rr_offer(u16 box) {
    if (box == 0 || box >= 0x1000) return;
    int nf = variant_family_n(box);             // (the box's family too: variants.c -- none of the others has a box;
    if (!nf) nf = 1;                            //  2026-11-14, families: any number of them)
    for (int k = 0; k < nf; k++) {
        u16 id = variant_family_at(box, k);
        int kept = 0;
        for (int k = 0; k < rr_from && k < RR_KEEP_MAX && !kept; k++) kept = rr_same_man(id, rr_pool_keep[k]);
        if (kept) continue;
        if ((rumble_no_women || lj_drawing) && rr_not_a_wrestler(id)) continue;   // (lumberjacks: wrestlers only, below)
        { int arcade_not_a_wrestler(u16 id); if (lj_drawing && arcade_not_a_wrestler(id)) continue; }   // (lumberjack2: imports' women too)
        roster_probe(1);                         // (the check asks his ordinal: no seat for that -- roster.c)
        const int ok = plat_game_call(GF_RR_ELIGIBLE, id, 0, 0);
        roster_probe(0);
        if (!ok) continue;
        if (qa_on == 2 && qa_rr_ports && !qa_is_port(id)) continue;
        if (qa_on == 2 && qa_rr_folders && !roster_is_folder_id(id)) continue;
        int dup = 0;
        for (int j = 0; j < rr_pool_n && !dup; j++) dup = rr_same_man(rr_pool[j], id);
        if (dup) continue;
        if (rr_pool_n < 128) { rr_pool[rr_pool_n++] = id; continue; }
        const u32 j = rng() % (u32)(128 + ++rr_pool_past);
        if (j < 128) rr_pool[j] = id;
    }
}
static int rr_draw_field_from(int from, int w) {
    u16* pool = rr_pool;
    rr_pool_n = 0; rr_pool_past = 0; rr_from = from;
    for (int k = 0; k < from && k < 4; k++) rr_pool_keep[k] = RD16(NM_RR_LIST + 2u * (u32)k) & 0x0FFFu;
    if (!roster_boxes_to_rumble())
        for (u32 pg = 0; pg < SEL_PAGE_SLOTS; pg++) {
            u32 count = RD16(NM_SEL_PAGE_TABLE + pg * 0x38u);
            if (count > 9) continue;
            for (u32 i = 0; i < count; i++) arcade_rr_offer((u16)plat_game_call(GF_PAGE_MEMBER, pg, i, 0));
        }
    int n = rr_pool_n;
    if (n == 0 || w <= from) return w;
    for (int i = n - 1; i > 0; i--) {
        int j = (int)(rng() % (u32)(i + 1));
        u16 t = pool[i]; pool[i] = pool[j]; pool[j] = t;
    }
    if (w > n + from) w = n + from;
    for (int k = from; k < w; k++) {
        RD16(NM_RR_LIST + 2u * (u32)k) = pool[k - from];
        RD8(NM_RR_TABLE_A + (u32)k) = (u8)variant_shown_look(pool[k - from], (int)(rng() & 1u));   // (2026-11-14: never a hidden variant)
    }
    return w;
}
static int rr_draw_field(int w) { return rr_draw_field_from(2, w); }
// New feature (Ultimate No Mercy) -- lumberjack, 2026-11-21: a Lumberjack match's lumberjacks (lumberjack.c), n of them at random from the same
// pool the Royal Rumble's random field is drawn from -- the Superstar Select's pages, the Superstars the game lets into a
// random field, one of a man's versions -- never the two competitors (nor another version of them), never the managers,
// announcers or the women's page (rr_not_a_wrestler, whatever the Rumble's NO WOMEN / ANNOUNCERS says), each in a look the
// select shows. Only the pool is the Rumble's: nothing is written to its entrant list. Too few on the pages (a test's
// title match): the core roster's in turn. -> how many drawn.
// (lumberjack2, 2026-11-21: the competitors are 2, 3 or 4 -- a one on one, a triple threat, a tornado tag -- none of them drawn)
int arcade_draw_lumberjacks(u16* ids, u8* looks, int n, const u16* not_these, int n_not) {
    if (n_not > RR_KEEP_MAX) n_not = RR_KEEP_MAX;
    rr_pool_n = 0; rr_pool_past = 0; rr_from = n_not;
    for (int k = 0; k < RR_KEEP_MAX; k++) rr_pool_keep[k] = k < n_not ? (u16)(not_these[k] & 0x0FFFu) : 0;
    lj_drawing = 1;
    if (!roster_boxes_to_rumble())
        for (u32 pg = 0; pg < SEL_PAGE_SLOTS; pg++) {
            u32 count = RD16(NM_SEL_PAGE_TABLE + pg * 0x38u);
            if (count > 9) continue;
            for (u32 i = 0; i < count; i++) arcade_rr_offer((u16)plat_game_call(GF_PAGE_MEMBER, pg, i, 0));
        }
    lj_drawing = 0;
    int m = rr_pool_n;
    for (int i = m - 1; i > 0; i--) { int j = (int)(rng() % (u32)(i + 1)); u16 t = rr_pool[i]; rr_pool[i] = rr_pool[j]; rr_pool[j] = t; }
    int k = 0;
    for (int i = 0; i < m && k < n; i++) { ids[k] = rr_pool[i]; looks[k] = (u8)variant_shown_look(rr_pool[i], (int)(rng() & 1u)); k++; }
    for (int i = 0; i < 4 * ROSTER_N && k < n; i++) {           // (too few: the core roster, then its second looks)
        u16 id = roster_id[i % ROSTER_N]; int used = 0;
        for (int c = 0; c < n_not && !used; c++) used = rr_same_man(id, rr_pool_keep[c]);
        for (int j = 0; j < k && !used; j++) used = same_person(ids[j], id);   // (sameperson: never two of one man -- was: the same look)
        if (used || arcade_not_a_wrestler(id)) continue;
        ids[k] = id; looks[k] = (u8)(i / ROSTER_N); k++;
    }
    return k;
}
// (lumberjack2) The lumberjacks the player picked on the Superstar Select, after the competitors' picks (the select took
// competitors + N picks: lumberjack_select_picks, below) -- whoever he picked, women and announcers too. -> how many
int arcade_picked_lumberjacks(u16* ids, u8* looks, int from, int n) {
    int k = 0;
    for (int i = from; i < 50 && k < n; i++) {
        u16 id = RD16(NM_SEL_REC + (u32)i * NM_SEL_REC_SIZE);
        if (id == 0 || id >= 0x1000) continue;
        ids[k] = id; looks[k] = RD8(NM_SEL_REC + (u32)i * NM_SEL_REC_SIZE + 2u); k++;
    }
    return k;
}
// (lumberjack2) Not a lumberjack drawn at random: the women and the announcers / the referee (decided 2026-11-21). Since
// lumberjack3 (main's roster-tags merged in) the random pools' one rule, roster.c roster_not_drawn: a folder's "class" (the
// importers write it -- Revenge's valets and managers, WrestleMania 2000's women, announcers, officials), else the IDs the
// Rumble keeps out. (It was the IDs and the women's weight 500, which let Revenge's Ming Chee through.)
int arcade_not_a_wrestler(u16 id) {
    return roster_not_drawn(id);     // (lumberjack3: roster-tags' one rule for every random pool -- a folder's "class", else the IDs)
}
// (2026-11-13, removal2) The Royal Rumble's field as drawn, with someone removed (roster.c): said in the log -- a removed man
// in it would be a WARNING (the draw is from the pages, which don't have him); QA qa_removal 2: every entrant, 8 a line.
static void rm_rumble_field_say(int w) {
    extern int roster_removed_n(void); extern int roster_removed_qa(void); extern int roster_id_removed(u32 id);
    extern void removal_s(const char* s); extern void removal_who(u32 id); extern void removal_num(s32 v); extern void removal_say(void);
    if (roster_removed_n() <= 0 && !(roster_removed_qa() & 2)) return;
    int bad = 0;
    for (int i = 0; i < w && i < 100; i++) {
        const u16 id = RD16(NM_RR_LIST + 2u * (u32)i) & 0x0FFFu;
        if (roster_id_removed(id)) bad++;
        if ((roster_removed_qa() & 2) && i % 8 == 0) { removal_s("qa rumble field "); removal_num(i + 1); removal_s("-:"); }
        if (roster_removed_qa() & 2) { removal_s(" "); removal_who(id); if (i % 8 == 7 || i == w - 1) removal_say(); }
    }
    if (bad) { removal_s("WARNING: the Royal Rumble's field has "); removal_num(bad); removal_s(" removed men"); }
    else { removal_s("rumble: none of the field's "); removal_num(w); removal_s(" entrants is removed"); }
    removal_say();
}
// (rostertags, 2026-11-21) QA, option qa_tags (1): the random pools' rule and the rivals, in the log ([removal] lines) -- once a
// run, after the Royal Rumble's field is drawn: each entrant with his class; then 20 more draws of the whole pool (the field's
// own way, nothing written) and 20 Lumberjack draws of 30, each man checked (a woman, valet, manager, announcer, referee or
// official among them is a "BAD" line); every rival pair among the field; and set pairs (stock, ports, folders).
static const char* const rt_class_names[] = { "none", "wrestler", "woman", "valet", "manager", "announcer", "referee", "official", "authority" };
static void rt_qa_say_who(u16 id) {
    extern void removal_s(const char* s); extern void removal_who(u32 id);
    const int c = roster_class(id);
    removal_who(id); removal_s("="); removal_s(rt_class_names[c >= 0 && c <= 8 ? c : 0]);
}
static void rt_qa_field(int w) {
    extern void removal_s(const char* s); extern void removal_num(s32 v); extern void removal_say(void);
    static int done;
    if (done || !plat_config("qa_tags", 0)) return;
    done = 1;
    removal_s("tags: NO WOMEN / ANNOUNCERS "); removal_num(rumble_no_women); removal_s(", the field "); removal_num(w); removal_say();
    int bad = 0;
    for (int i = 0; i < w && i < 100; i++) {
        const u16 id = RD16(NM_RR_LIST + 2u * (u32)i) & 0x0FFFu;
        removal_s("tags: field "); removal_num(i + 1); removal_s(" "); rt_qa_say_who(id);
        if (i >= 2 && rumble_no_women && roster_not_drawn(id)) { removal_s(" BAD"); bad++; }
        removal_say();
    }
    // the draws again (the pool as the field takes it: rr_draw_field_from's offer, from every page), nothing written
    int draws = 0, men = 0, imports = 0;
    for (int d = 0; d < 20; d++) {
        rr_pool_n = 0; rr_pool_past = 0; rr_from = 0;
        if (!roster_boxes_to_rumble())
            for (u32 pg = 0; pg < SEL_PAGE_SLOTS; pg++) {
                u32 count = RD16(NM_SEL_PAGE_TABLE + pg * 0x38u);
                if (count > 9) continue;
                for (u32 i = 0; i < count; i++) arcade_rr_offer((u16)plat_game_call(GF_PAGE_MEMBER, pg, i, 0));
            }
        for (int i = 0; i < rr_pool_n; i++) {
            men++; imports += rr_pool[i] >= 0x340 && rr_pool[i] < 0x400;
            if (rumble_no_women && roster_not_drawn(rr_pool[i])) { removal_s("tags: pool BAD "); rt_qa_say_who(rr_pool[i]); removal_say(); bad++; }
        }
        draws++;
    }
    removal_s("tags: rumble pool draws "); removal_num(draws); removal_s(", men "); removal_num(men); removal_s(" (imports 0x340-0x3FF "); removal_num(imports); removal_s(")"); removal_say();
    int lj_men = 0, lj_imports = 0;
    for (int d = 0; d < 20; d++) {
        u16 ids[30]; u8 looks[30];
        static const u16 not_these[2] = { 0x001, 0x002 };   // (lumberjack2's signature: the competitors as a list)
        const int n = arcade_draw_lumberjacks(ids, looks, 30, not_these, 2);
        for (int i = 0; i < n; i++) {
            lj_men++; lj_imports += ids[i] >= 0x340 && ids[i] < 0x400;
            if (roster_not_drawn(ids[i])) { removal_s("tags: lumberjack BAD "); rt_qa_say_who(ids[i]); removal_say(); bad++; }
        }
    }
    removal_s("tags: lumberjack draws 20, men "); removal_num(lj_men); removal_s(" (imports "); removal_num(lj_imports); removal_s(")"); removal_say();
    // the not-drawn among every import (0x340-0x3FF: the frozen Revenge and WrestleMania 2000 numbers) -- the eyeball list
    for (u16 id = 0x340; id < 0x400; id++) {
        const int c = roster_class(id);
        if (c == 1 || !roster_is_folder_id(id)) continue;
        removal_s("tags: not drawn "); rt_qa_say_who(id); removal_say();
    }
    // rivals: every pair among the field; then set pairs (1 expected / 0 expected)
    int pairs = 0;
    for (int i = 0; i < w && i < 100; i++)
        for (int j = i + 1; j < w && j < 100; j++) {
            const u16 a = RD16(NM_RR_LIST + 2u * (u32)i) & 0x0FFFu, b = RD16(NM_RR_LIST + 2u * (u32)j) & 0x0FFFu;
            if (!roster_rivals(a, b)) continue;
            removal_s("tags: field rivals "); rt_qa_say_who(a); removal_s(" - "); rt_qa_say_who(b); removal_say(); pairs++;
        }
    static const u16 probe[][3] = {
        { 0x001, 0x101, 1 },   // The Rock - Triple H: No Mercy's own Rival 1-3
        { 0x101, 0x001, 1 },
        { 0x10D, 0x105, 1 },   // Goldberg - Hollywood Hogan: Revenge's rivals.json (two built-in ports)
        { 0x10B, 0x105, 1 },   // Sting - Hollywood Hogan
        { 0x035C, 0x0365, 1 }, // Raven - Saturn: Revenge's rivals.json (two Revenge folders)
        { 0x0362, 0x10D, 1 },  // Diamond Dallas Page (a folder) - Goldberg (a port)
        { 0x03A1, 0x03A2, 1 }, // Steve Austin - The Rock, WrestleMania 2000's own Rival 1-3 (its rivals.json)
        { 0x03C4, 0x03C5, 1 }, // Edge - Gangrel (WrestleMania 2000)
        { 0x0105, 0x0106, 1 }, // Hogan - Nash: Revenge's rivals.json (1998)
        { 0x001, 0x03A1, 0 },  // The Rock - WrestleMania 2000's Austin: no (each game's within its own)
        { 0x03A1, 0x03E9, 0 }, // Austin - Chyna (WrestleMania 2000): no
        { 0x0105, 0x0107, 0 }, // Hogan - Hall: allies in the port's ties, not rivals
    };
    for (u32 k = 0; k < sizeof probe / sizeof probe[0]; k++) {
        const int r = roster_rivals(probe[k][0], probe[k][1]);
        const int want = (int)probe[k][2];
        removal_s("tags: rivals? "); rt_qa_say_who(probe[k][0]); removal_s(" - "); rt_qa_say_who(probe[k][1]);
        removal_s(r ? ": yes" : ": no"); removal_s(r == want ? " (as expected)" : " UNEXPECTED"); removal_say();
        bad += r != want;
    }
    removal_s("tags: done, rival pairs in the field "); removal_num(pairs); removal_s(", bad "); removal_num(bad); removal_say();
}
void arcade_rr_finalize_post(void) {
    lumberjack_finalize_post();                  // (lumberjack2: ... and back as the player left it)
    { extern void survivor_finalize_post(void); survivor_finalize_post(); }   // (survivor: ... and back)
    if (gm_live == 2 && rr_mode == RR_OFF) {     // (W10: the game-menu Rumble -- see arcade_rr_finalize_pre, gm_start)
        if (plat_config("qa_tags", 0)) {          // (rumbleout, QA qa_tags: the game-menu Rumble's set-up as the field is made)
            extern void removal_s(const char* s); extern void removal_num(s32 v); extern void removal_say(void);
            removal_s("tags: game-menu Rumble, set-up bits "); removal_num((s32)RD32(NM_SEL_FLAGS)); removal_s(", entrants ");
            removal_num(RDS32(NM_RR_COUNT_SRC)); removal_s(" (NUMBER "); removal_num(RDS16(NM_SEL_COUNT)); removal_s("), picks' controllers ");
            for (u32 k = 0; k < 4; k++) { removal_num(RD8(NM_SEL_REC + k * NM_SEL_REC_SIZE + 3u)); removal_s(" "); }
            removal_say();
        }
        // (rumbleout, 2026-11-26: the players' report on 0.86.0 -- a Rumble they watched, the computer's men only, had a
        //  man drawn as the bare template, and crashed. The field's size is NUMBER, NM_SEL_COUNT: the game's own field
        //  (func_8013486C, just run) is made to it, and Multi Play's select finish (finish_select_and_pick_next_screen,
        //  context 1) copies it to the entrant count NM_RR_COUNT_SRC only AFTER this function returns. The count was read
        //  here, before the game set it -- 0 after a start, else the last match's -- so the redraw below never ran for a
        //  game-menu Rumble (and the W10b cut was written over): its field was the game's own, one Superstar from each
        //  page in turn, the women's, the announcers' and the officials' pages too, whatever NO WOMEN / ANNOUNCERS said
        //  (QA rumble_cpu_tags: "entrants 0" here; Jim Ross and The Kat in the Rumble). The arcade's own Rumble (context
        //  7) never had this: its select finish leaves the count to us. Now the count is NUMBER here, and what is
        //  written goes to NUMBER, which the game then copies.)
        int w = RDS16(NM_SEL_COUNT);
        if (w < 0 || w > 100) w = 0;
        // (sameperson, 2026-11-27, the rule: every random draw skips other versions or variants -- the Rumble's too: the field
        //  is drawn again whatever NO WOMEN / ANNOUNCERS and ONE OF EACH say, so the game's own one-a-page field, which may
        //  hold two of one man, never stands; the women's and announcers' pages are in it when NO WOMEN is off, as before)
        if ((RD32(NM_SEL_FLAGS) & 0x20000u) && w > 4) w = rr_draw_field_from(4, w);
        // (W10b: SUPERSTARS IN IT 2 or 3 with ORDER Random: the order the game made (four, its picks) cut to that many;
        //  the start below never keeps more in the ring than that)
        if ((RD32(NM_SEL_FLAGS) & 0x20000u) && gm_size >= NUMBER_MIN && gm_size < 4 && w > gm_size) w = gm_size;
        if (w > 0) {
            for (int i = w; i < 101; i++) RD16(NM_RR_LIST + 2u * (u32)i) = 0xFFFF;
            RDS16(NM_SEL_COUNT) = (s16)w;            // (the game copies it to the entrant count as the select finishes)
            RDS32(NM_RR_COUNT_SRC) = w;
        }
        rt_qa_field(w);                           // (rumbleout, QA qa_tags: the field as drawn, each entrant with his class)
        gm_fill_ring();
        gm_start();
        rr_rebuild = 0; rr_num_offset = 0;
        gm_live = 1;
        rr_mode = RR_START;
        return;
    }
    if (rr_mode != RR_SELECT) return;
    s32 n = RDS16(NM_SEL_COUNT);
    if (n < 1 || n > 100) n = 1;
    // the order without the empty picks' places
    int w = 0;
    for (int i = 0; i < n; i++) {
        u16 id = RD16(NM_RR_LIST + 2u * (u32)i);
        if (i < 4 && id == 0xFFFF) continue;
        RD16(NM_RR_LIST + 2u * (u32)w) = id;
        RD8(NM_RR_TABLE_A + (u32)w) = RD8(NM_RR_TABLE_A + (u32)i);
        RD8(NM_RR_TABLE_B + (u32)w) = RD8(NM_RR_TABLE_B + (u32)i);
        w++;
    }
    if (rr_rebuild) {
        // after a challenge: the winner, who was in the ring, then everyone still to come, in order
        w = 1 + rr_kept;
        for (int i = rr_kept; i < rr_rest_n && w < 100; i++, w++) {
            RD16(NM_RR_LIST + 2u * (u32)w) = rr_rest[i];
            RD8(NM_RR_TABLE_A + (u32)w) = rr_rest_a[i];
            RD8(NM_RR_TABLE_B + (u32)w) = rr_rest_b[i];
        }
        if (w < 2) w = 2;
        // (the entrants still to come keep their numbers: the list's first to come, 1 + rr_kept, is
        // the one who'd have come next)
        rr_num_offset = rr_next_cap - (1 + rr_kept);
    } else {
        rr_num_offset = 0;
        if (w > rumble_size) w = rumble_size;
        w = rr_draw_field(w);
    }
    for (int i = w; i < 101; i++) RD16(NM_RR_LIST + 2u * (u32)i) = 0xFFFF;
    RDS32(NM_RR_COUNT_SRC) = w;
    rm_rumble_field_say(w);          // (2026-11-13, removal2: the field said, with someone removed or QA)
    rt_qa_field(w);                  // (rostertags, 2026-11-21: QA qa_tags only)
    // Everyone's match record (moves, attributes, the AI's), from the list: the step a Multi Play
    // match takes on the loading screen (func_80111158), which skips it for a one-pick select.
    plat_game_call(GF_BUILD_RECORDS, 0, 0, 0);
    // the empty slots: nobody on the line-up (their entrances aren't played)
    for (u32 s = 0; s < 4; s++)
        if (RD16(NM_SEL_REC + s * NM_SEL_REC_SIZE) == 0xFFFF) RDS32(NM_SLOT_PAD + 4u * s) = -1;
#ifdef NM_SIX
    // six or more in the ring: the six-man engine's Rumble set-up (rw_rumble_fill) put entrants 4 on in slots 4 on;
    // the arcade's starts them empty like 2 and 3 (they come in on the clock). (Six or more since 2026-11-06, the
    // 32-slot work: it was six exactly.)
    if (RDS32(SIX_MATCH_COUNT) >= 6)
        for (u32 s = 4; s < (u32)RDS32(SIX_MATCH_COUNT) && s < NM_SLOTS_CAP; s++) { RDS32(NM_SLOT_WRESTLER + 4u * s) = -1; RDS32(NM_SLOT_PAD + 4u * s) = -1; }
#endif
    rr_mode = RR_START;
}

// The match's set-up is done (func_80115000; it puts four in the ring, the next entrant the fifth,
// and everyone facing the one across): the Rumble as it starts here.
void arcade_rr_match_setup(void) {
    { extern void match_slots_setup(void); match_slots_setup(); }   // (any32: the extra slots' roles, any match type -- slots.c)
    // (a game-menu Rumble whose start emptied slots -- gm_start, W10 -- always gets the empty slots' set-up below: the
    //  game's own HUD read an empty slot as a Superstar and crashed when it didn't, 2026-11-07)
    if (rr_mode != RR_START && !(gm_live == 1 && rr_mode == RR_OFF)) return;
    if (!(RD32(NM_MATCH_FLAGS) & NM_MATCH_FLAGS_RUMBLE)) { rr_mode = RR_OFF; return; }
    int in[NM_SLOTS_CAP], n = 0, slots = nm_slots();
    for (int s = 0; s < slots; s++) if (!rr_absent(s)) in[n++] = s;
    RDS32(NM_RR_NEXT) = n;
    for (int k = 0; k < n; k++) RDS32(W(in[k])) = in[(k + 1) % n];
    // Two at the bell stand as a one-on-one match has them: in corners diagonally across the ring.
    // The player keeps his Rumble corner (top left in the match camera); the first entrant takes
    // the one across from him, the Rumble's corner for the fourth slot (the lower right
    // turnbuckle). Each turns to face the other the way func_80115000 does (func_8012EA9C).
    if (n == 2 && in[0] == 0 && in[1] == 1) {
        *(volatile float*)(W(1) + 0xF4) = (float)RDS16(NM_RR_SPOTS + 3u * 4u);
        *(volatile float*)(W(1) + 0xFC) = (float)RDS16(NM_RR_SPOTS + 3u * 4u + 2u);
        for (int k = 0; k < 2; k++)
            RDS32(W(k) + 0x104) = plat_game_call(GF_FACING, W(k) + 0xF4, W(k ^ 1) + 0xF4, 0);
    }
    for (int s = 0; s < slots; s++) {
        if (!rr_absent(s)) continue;
        RD8(W(s) + 0xE1) &= (u8)~0x10;   // not in the Rumble yet
        RD16(W(s) + 0x8C) |= 1;          // (out, for the match-over count)
        // whoever comes is the CPU's: the slot's pad, the match's CPU bit for it and the wrestler's
        // CPU flag (func_80118368 runs the AI, func_800F03F0, only for a wrestler with it), as
        // func_80115000 gives a CPU slot that starts the match in the ring
        RDS32(NM_SLOT_PAD + 4u * (u32)s) = 0;
        if (s < 4) RD32(NM_MATCH_FLAGS) |= 1u << s;   // (slots 4, 5: the computer's always; bits 4.. are others')
        RD8(W(s) + 0xE1) |= 0x08;
        rr_model[s] = 1;                 // the engine's stand-in model for a slot nobody's in
    }
    RD8(NM_SEL_CTX) = CONTEXT_RUMBLE;    // (the match is the Multi Play Royal Rumble's from here)
    rr_called = 0; rr_due = 0;
    // (an entrant called comes out after his countdown: the first is called that much before the
    // entry time, so one comes out every entry time from the bell)
    rr_last_call = (rr_rebuild ? -rr_time0 : 0) - RR_COUNTDOWN;
    rr_rebuild = 0;
    rr_player_out = 0; rr_players_over = 0; rr_reelim_slot = -1;
    rr_restore_due = 0; rr_walk_in = 0; rr_walk_slot = -1; rr_walk_rule = 0;
    rr_mode = RR_LIVE;
}
#endif

// func_801199F0, the game's: who goes to a Royal Rumble slot next (an elimination asks it for
// the eliminated one's replacement). On PC, runs natively in exe/WWFNoMercyRecomp/src/main/native/native_rumble.cpp.
u32 dbg_rr_kept_out;   // tests: eliminated men kept out, no entrant for their slot
extern void plat_rumble_share(u32 ptrs);
static u32 rumble_share_ptrs[15] __attribute__((aligned(8)));
static int rumble_shared;
void rumble_share(void) {
    if (rumble_shared) return;
    rumble_shared = 1;
    nm_mode();
    rumble_share_ptrs[0]  = (u32)&rr_mode;
    rumble_share_ptrs[1]  = (u32)&rr_due;
    rumble_share_ptrs[2]  = (u32)&dbg_rr_kept_out;
    rumble_share_ptrs[3]  = (u32)&rr_cont_on;
    rumble_share_ptrs[4]  = (u32)&mode_running;
    rumble_share_ptrs[5]  = (u32)active;
    rumble_share_ptrs[6]  = (u32)&game_mode;
    rumble_share_ptrs[7]  = (u32)&sp_kind;
    rumble_share_ptrs[8]  = (u32)reg_cont;
    rumble_share_ptrs[9]  = (u32)&rr_reelim_slot;
    rumble_share_ptrs[10] = (u32)&rr_reelim_time;
    rumble_share_ptrs[11] = (u32)&rr_players_over;
    rumble_share_ptrs[12] = (u32)&flight_n;
    rumble_share_ptrs[13] = (u32)&frame_no;
    rumble_share_ptrs[14] = 0u;   // (arcade_rr_match_setup is native in native_logic_rumble.cpp)
    plat_rumble_share((u32)rumble_share_ptrs);
}
#ifdef ARCADE_TEST
s32 arcade_rr_entrant(s32 slot) {
    u32 flags = RD32(NM_MATCH_FLAGS);
    u32 w = W(slot);
    if (flags & 0x4000u) {
        int over = 0;
        if (((RD32(NM_RR_RULES) & 0x100000u) || (flags & 0x400000u)) && (RD16(W(0) + 0x8C) & 1)) over = 1;
        if (!over) {
            if (RD32(NM_MATCH_FLAGS) & 0x04000000u) {
                int i = RD8(w + 0xF0) + 1;
                int end = RD8(w + 0xF1);
                if (!(i < end)) return 0;
                if (i == end - 1) RD8(w + 0xE9) |= 4;
                RD8(w + 0xF0) = (u8)i;
                RD16(w + 0xD0) = RD16(NM_RR_LIST + 2u * (u32)i);
                RD8(w + 0xE0) = RD8(NM_RR_TABLE_A + (u32)i);
                RDS32(NM_RR_FIELD3DD8 + 0x1Cu * (u32)slot) = i;
                return 1;
            }
            s32 next = RDS32(NM_RR_NEXT);
            int arcade = rr_live();
            // (the arcade's: an entrant the clock has called, and never into the player's slot)
            if (next < RDS32(NM_RR_COUNT) && (!arcade || (rr_due > 0 && rr_cpu(slot)))) {
                RD8(w + 0xF0) = (u8)next;
                RD16(w + 0xD0) = RD16(NM_RR_LIST + 2u * (u32)next);
                RD8(w + 0xE0) = RD8(NM_RR_TABLE_A + (u32)next);
                RDS32(NM_RR_NEXT) = next + 1;
                RDS16(NM_RR_SLOT_B + 2u * (u32)slot) = (s16)RD8(NM_RR_TABLE_B + (u32)next);
                RDS32(NM_RR_FIELD3DD8 + 0x1Cu * (u32)slot) = next;
                if (arcade) {
                    rr_due--;
                    RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)slot) = -1;   // (in, not eliminated when the man he replaces was)
                }
                return 1;
            }
        }
    }
    RD8(w + 0xF0) = 0;
    RD16(w + 0xD0) = 0;
    RD8(w + 0xE0) = 0;
    // No entrant for an eliminated CPU Superstar's slot (none called yet, or none left): the game had already put the
    // slot back in the Rumble for the one to come -- with none, its eliminated man was back in the match, brawling on
    // with everyone (and, the field run out, for good: the Royal Rumble's "possessed" end, 2026-10-27). He's out again:
    // he leaves (arcade_rr_frame), and the slot takes the next entrant called.
    if (rr_live() && rr_cpu(slot) && RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)slot) >= 0) {
        RD8(w + 0xE1) &= (u8)~0x10u;
        RD16(w + 0x8C) |= 1u;
        dbg_rr_kept_out++;
    }
    return 0;
}
#endif

#ifdef ARCADE_TEST
// (an eliminated Superstar nobody has been sent to replace)
static int rr_out(int s) {
    u32 w = W(s);
    return !rr_absent(s) && !(RD8(w + 0xE1) & 0x10) && (RD16(w + 0x8C) & 1) && !(RD8(w + 0xE9) & 1);
}
// (... a CPU one: his slot takes the next entrant; the player's slot never does)
static int rr_out_cpu(int s) { return rr_out(s) && rr_cpu(s); }
// (in the ring: in the Rumble and not out)
static int rr_in(int s) {
    u32 w = W(s);
    return !rr_absent(s) && (RD8(w + 0xE1) & 0x10) && !(RD16(w + 0x8C) & 1);
}
#endif
// ---- a man left at the mat's height past the apron (2026-11-15, gameplayfix: the playtest's item 5) ----------------------
// The game keeps a man marked in the ring or on the apron (+0x82, here W + 0x7A: 1 / 2) at the mat's height, 90, wherever
// he is. A move that carries him past the ropes and the apron without the game's own fall leaves him standing on nothing
// at that height outside the ring: Chris Jericho's tornado DDT, done the wrong way round, left him and Lex Luger there,
// Luger stuck a while (playtest 2026-11-15, shot 6) -- as qa_rr_out's runaway walkers were, 2026-11-06. (Which Jericho's
// move does it -- No Mercy's, WrestleMania 2000's or Revenge's import -- is for the QA scenarios to say: gameplayfix
// STATE.md.) Here, every match step: a man so placed for 30 steps while free (standing, walking, running, down, rising)
// is put down on the floor where he is -- height 0 and marked outside (4), as qa_rr_out puts a man out; the game's own
// count-out and the brawl outside go on from there. A man on the table (0x40), a ladder or the cage is never so marked.
u32 dbg_void_drops;                      // tests: men put down
#ifndef ARCADE_TEST
void ring_void_guard(void) { logic_rt_share(); plat_logic_ring_void_guard(); }
#else
#define VOID_EDGE  300.0f   // (past the apron's edge, 280: the ring list's apron walls)
#define VOID_STEPS 30
static u8 void_steps[NM_SLOTS_CAP];
static int void_free_state(s32 st) { return st == 1 || st == 2 || st == 3 || st == 0x31 || st == 0x32; }
// QA (ljround9, qa_area_trace): every man's place bits (+0x82) as they change, any match -- the game's log, "areatr": the
// slot, the bits before and after, his state (+0x14) and the one before (+0x1C), his animation file (+0xA6) and frame (+0xA4),
// the file's end level (+0x2EE) and mark frame (+0x2FC: read_slot_controls sets the place from the end level there), his
// place, his grab flags (+0x78), and the same of his man (+0x08). With 2 also each step a man is at the mat's height (y > 60)
// past the apron (300 out) with the ring's or the apron's bits (the float). Reads only.
static u16 qa_area_was[NM_SLOTS_CAP];
static s16 qa_area_an[NM_SLOTS_CAP];
static void qa_area_trace_step(void) {
    extern void removal_s(const char* s); extern void removal_num(s32 v); extern void removal_say(void);
    extern int match_slots_count(void);
    if (!qa_area_trace || RD16(NM_MATCH_FRAMES) == 0xFFFFu) return;
    int n = match_slots_count(); if (n < nm_slots()) n = nm_slots(); if (n > NM_SLOTS_CAP) n = NM_SLOTS_CAP;
    for (int s = 0; s < n; s++) {
        u32 r = W(s) - 8u;
        if (RDS16(r + 0xA0) == -1) { qa_area_was[s] = 0xFFFFu; continue; }
        u16 a = RD16(r + 0x82);
        float x = *(volatile float*)(r + 0xFC), y = *(volatile float*)(r + 0x100), z = *(volatile float*)(r + 0x104);
        {   // (a grapple move's files as each starts: the attacker 85 / the man 86 -- the file, its end level and mark frame)
            s16 an = RDS16(r + 0xA6); s32 st = RDS32(r + 0x14);
            if (an != qa_area_an[s] && (st == 85 || st == 86)) {
                removal_s("areatr move f "); removal_num((s32)RD16(NM_MATCH_FRAMES)); removal_s(" s "); removal_num(s); removal_s(" st "); removal_num(st);
                removal_s(" an "); removal_num(an); removal_s(" el "); removal_num(RD8(r + 0x2EE)); removal_s(" mk "); removal_num(RD8(r + 0x2FC));
                removal_s(" mv "); removal_num(RDS16(r + 0x30A)); removal_s(" en "); removal_num(RDS16(r + 0x308)); removal_s(" ow "); removal_num(RDS8(r + 0x304));
                removal_s(" id "); removal_num(RDS16(r + 0xA0)); { extern u32 dbg_place_kept; removal_s(" kept "); removal_num((s32)dbg_place_kept); }
                removal_s(" a "); removal_num((s32)a); removal_s(" x "); removal_num((s32)x); removal_s(" y "); removal_num((s32)y); removal_s(" z "); removal_num((s32)z); removal_say();
            }
            qa_area_an[s] = an;
        }
        float ax = x < 0.0f ? -x : x, az = z < 0.0f ? -z : z, d = ax > az ? ax : az;
        int fl = (qa_area_trace & 2) && y > 60.0f && d > 300.0f && (a & 3);
        {   // (ringfall, with 4: a man at the floor's height (y < 45) inside the ropes (230) -- under the ring -- as it begins and
            //  every 30 steps while it lasts: his place bits, state and the one before, file, end level, his root bone's x / z)
            static u8 under_n[NM_SLOTS_CAP];
            int un = (qa_area_trace & 4) && y < 45.0f && d < 230.0f;
            if (!un) under_n[s] = 0;
            else if (under_n[s]++ % 30u == 0) {
                removal_s("areatr under f "); removal_num((s32)RD16(NM_MATCH_FRAMES)); removal_s(" s "); removal_num(s);
                removal_s(" a "); removal_num((s32)a); removal_s(" st "); removal_num(RDS32(r + 0x14)); removal_s(" pv "); removal_num(RDS32(r + 0x1C));
                removal_s(" an "); removal_num(RDS16(r + 0xA6)); removal_s(" fr "); removal_num(RDS16(r + 0xA4)); removal_s(" el "); removal_num(RD8(r + 0x2EE));
                removal_s(" x "); removal_num((s32)x); removal_s(" y "); removal_num((s32)y); removal_s(" z "); removal_num((s32)z);
                removal_s(" rx "); removal_num((s32)*(volatile float*)(r + 0x120)); removal_s(" rz "); removal_num((s32)*(volatile float*)(r + 0x128));
                removal_s(" mv "); removal_num(RDS16(r + 0x30A)); removal_s(" en "); removal_num(RDS16(r + 0x308)); removal_s(" id "); removal_num(RDS16(r + 0xA0));
                removal_say();
            }
        }
        if (a == qa_area_was[s] && !fl) continue;
        s32 t = RDS32(r + 0x08); u32 tr = (t >= 0 && t < NM_SLOTS_CAP) ? W(t) - 8u : r;
        removal_s(fl && a == qa_area_was[s] ? "areatr float f " : "areatr f "); removal_num((s32)RD16(NM_MATCH_FRAMES));
        removal_s(" s "); removal_num(s); removal_s(" a "); removal_num(qa_area_was[s] == 0xFFFFu ? -1 : (s32)qa_area_was[s]); removal_s(" > "); removal_num((s32)a);
        removal_s(" st "); removal_num(RDS32(r + 0x14)); removal_s(" pv "); removal_num(RDS32(r + 0x1C));
        removal_s(" an "); removal_num(RDS16(r + 0xA6)); removal_s(" fr "); removal_num(RDS16(r + 0xA4));
        removal_s(" el "); removal_num(RD8(r + 0x2EE)); removal_s(" mk "); removal_num(RD8(r + 0x2FC));
        removal_s(" x "); removal_num((s32)x); removal_s(" y "); removal_num((s32)y); removal_s(" z "); removal_num((s32)z);
        removal_s(" gf "); removal_num(RDS32(r + 0x78));
        removal_s(" | tg "); removal_num(t); removal_s(" st "); removal_num(RDS32(tr + 0x14)); removal_s(" an "); removal_num(RDS16(tr + 0xA6));
        removal_s(" el "); removal_num(RD8(tr + 0x2EE)); removal_s(" a "); removal_num((s32)RD16(tr + 0x82)); removal_s(" gf "); removal_num(RDS32(tr + 0x78));
        removal_s(" x "); removal_num((s32)*(volatile float*)(tr + 0xFC)); removal_s(" z "); removal_num((s32)*(volatile float*)(tr + 0x104));
        removal_say();
        qa_area_was[s] = a;
    }
}
// QA (ljround9, qa_outfight = a period in match frames): the same fight outside, in any match -- every period, with slots
// qa_of_a and qa_of_b both on their feet (standing / walking), the two are put on the floor at the next of six spots, 55
// apart along the way out from the ring, facing each other, their man each other: by the barricade (the man nearer it) and
// by the apron's edge (the man nearer it) on the south side, the aisle's foot, the same two on the west side, a corner.
// Their computer players fight from there (with qa_fslot, the attacker's grapple moves forced to one entry: the same move).
static u32 qa_of_n;
static void qa_outfight_step(void) {
    if (!qa_outfight || RD16(NM_MATCH_FRAMES) == 0xFFFFu || RDS32(0x801591FCu) != 2) return;
    u32 mf = RD16(NM_MATCH_FRAMES);
    static u32 last_p = 0xFFFFFFFFu;               // (the period last put: a step is more than one frame, so by period, not frame)
    u32 per = mf / (u32)qa_outfight;
    if (mf < 300u || per == last_p) return;
    u32 ra = W(qa_of_a) - 8u, rb = W(qa_of_b) - 8u;
    s32 sa = RDS32(ra + 0x14), sb = RDS32(rb + 0x14);
    if (RDS16(ra + 0xA0) == -1 || RDS16(rb + 0xA0) == -1 || (!qa_of_stage && sa != 1 && sa != 2) || (sb != 1 && sb != 2)) return;
    //                           A x,   A z,   B x,   B z, A faces, B faces
    static const s16 spot[6][6] = { {   40, -400,   40, -455, 2048,    0 },     // (south: the man by the barricade)
                                    {   40, -400,   40, -345,    0, 2048 },     // (south: the man by the apron's edge)
                                    {  150,  470,  150,  525,    0, 2048 },     // (the aisle's foot)
                                    { -400,   60, -455,   60, 3072, 1024 },     // (west: by the barricade)
                                    { -400,   60, -345,   60, 1024, 3072 },     // (west: by the apron's edge)
                                    {  400, -400,  439, -439, 1536, 3584 } };   // (a corner, the man farther out)
    // (wwe13scale, qa_of_wx: every period the west spot by the barricade alone, the man by it at x -qa_of_wx and the other 55
    // nearer the ring -- the same place relative to the side barricade in arenas whose barricades stand at other distances)
    const s16 west[6] = { (s16)(55 - qa_of_wx), 60, (s16)(-qa_of_wx), 60, 3072, 1024 };
    const s16* p = qa_of_wx > 0 ? west : spot[qa_of_n % 6u];
    if (qa_of_stage) {   // (ljround10: the second man alone, put on the ramp's middle or on the stage's front, by turns; facing the ring)
        extern int ringstage_front(void); extern float ringstage_ground_at(float x, float z);
        float front = (float)ringstage_front(), z = (qa_of_n & 1) ? front + 80.0f : 530.0f + 0.5f * (front - 530.0f), y = ringstage_ground_at(0.0f, z);
        *(volatile float*)(rb + 0xFC) = 0.0f; *(volatile float*)(rb + 0x100) = 0.0f; *(volatile float*)(rb + 0x104) = z;
        for (u32 q = 0x120; q + 8u <= 0x15C; q += 12u) { *(volatile float*)(rb + q) = 0.0f; *(volatile float*)(rb + q + 4u) = 0.0f; *(volatile float*)(rb + q + 8u) = z; }
        RD16(rb + 0x82) = (u16)((RD16(rb + 0x82) & 0xF800u) | 4u);
        RDS32(rb + 0x10C) = 2048;
        extern void removal_s(const char* s); extern void removal_num(s32 v); extern void removal_say(void);
        removal_s("areatr put f "); removal_num((s32)mf); removal_s(qa_of_n & 1 ? " the stage" : " the ramp"); removal_s(" z "); removal_num((s32)z);
        removal_s(" ground "); removal_num((s32)y); removal_s(" slot "); removal_num(qa_of_b); removal_say();
        qa_of_n++; last_p = per;
        return;
    }
    for (int k = 0; k < 2; k++) {
        u32 r = k ? rb : ra;
        float x = (float)p[k ? 2 : 0], z = (float)p[k ? 3 : 1];
        *(volatile float*)(r + 0xFC) = x; *(volatile float*)(r + 0x100) = 0.0f; *(volatile float*)(r + 0x104) = z;
        for (u32 q = 0x120; q + 8u <= 0x15C; q += 12u) { *(volatile float*)(r + q) = x; *(volatile float*)(r + q + 4u) = 0.0f; *(volatile float*)(r + q + 8u) = z; }
        RD16(r + 0x82) = (u16)((RD16(r + 0x82) & 0xF800u) | 4u);
        RDS32(r + 0x10C) = p[k ? 5 : 4];
        RDS32(r + 0x08) = k ? qa_of_a : qa_of_b;
    }
    extern void removal_s(const char* s); extern void removal_num(s32 v); extern void removal_say(void);
    removal_s("areatr put f "); removal_num((s32)mf); removal_s(" spot "); removal_num((s32)(qa_of_n % 6u)); removal_s(" slots "); removal_num(qa_of_a); removal_s(" "); removal_num(qa_of_b); removal_say();
    qa_of_n++; last_p = per;
}
void ring_void_guard(void) {
    qa_area_trace_step();
    qa_outfight_step();
    if (RD16(NM_MATCH_FRAMES) == 0xFFFFu || qa_void_off) return;
    for (int s = 0, n = nm_slots(); s < n; s++) {
        u32 w = W(s);
        float x = *(volatile float*)(w + 0xF4), y = *(volatile float*)(w + 0xF8), z = *(volatile float*)(w + 0xFC);
        u16 area = RD16(w + 0x7A) & 0x7FFu;
        int off = !rr_absent(s) && (area == 1 || area == 2) && y > 60.0f &&
                  (x > VOID_EDGE || x < -VOID_EDGE || z > VOID_EDGE || z < -VOID_EDGE) && void_free_state(RDS32(w + 0x0C));
        if (!off) { void_steps[s] = 0; continue; }
        if (++void_steps[s] < VOID_STEPS) continue;
        void_steps[s] = 0;
        *(volatile float*)(w + 0xF8) = 0.0f; *(volatile float*)(w + 0x11C) = 0.0f;
        for (u32 k = 0x124; k <= 0x154; k += 12) *(volatile float*)(w + k + 4) = 0.0f;
        RD16(w + 0x7A) = 4;
        dbg_void_drops++;
    }
}
#endif
u32 dbg_power_fills;                   // tests: Start's refills
u32 dbg_back_in;                       // tests: times he was put back
u32 qa_put_outs;                       // (QA, qa_reg 8192: times the driver gave the player his controller back, out)
static int rr_back_slot = -1;          // (Regular, phase 3: the player put back -- his own slot; -1: the first, as Arcade's)
#ifdef ARCADE_TEST
// The player's slot (the arcade's Rumble: the one slot a controller drives)
static int rr_player_slot(void) {
    for (int s = 0, slots = nm_slots(); s < slots; s++) if (!rr_absent(s) && !rr_cpu(s)) return s;
    return -1;
}
#endif
#ifndef ARCADE_TEST
s32 arcade_rr_co_call(u32 how, s32 forced) { logic_rumble_share(); return plat_logic_rr_co_call(how, forced); }
void arcade_rr_frame(void) { logic_rumble_share(); plat_logic_rr_frame(); }
#else
// He's gone: the slot is emptied as a singles match has it (no Superstar, the camera not on it,
// the engine not drawing the model); whoever faced him turns to someone else.
static void rr_leave(int s) {
    u32 w = W(s);
    rr_model[s] = RD16(w + 0x98);
    RDS16(w + 0x98) = -1;
    RDS16(NM_CAM_IDS + 2u * (u32)s) = -1;
    plat_game_call(GF_PLAYER_SHOW, (u32)s, 0, 0);
}
// Back to an empty slot: the entrant's (the game's entrance takes it from here: the Superstar
// waits outside like an eliminated one, func_8011D400 sees him on the way and starts the walk).
static void rr_return(int s) {
    u32 w = W(s);
    RD16(w + 0x98) = rr_model[s];
    RDS32(w + 0x0C) = 1; RDS32(w + 0x10) = 0;
    RD16(w + 0x7A) = 4;
    RD16(w + 0x8C) |= 1;
}

// Full power: the spirit meter full (SPECIAL, as func_8011D05C makes it at 100), stamina and its cap
// (+0xAA / +0xAC, real offsets) as a fresh entrant's, the five body parts' health (+0x2C4..) 50 each,
// the knock-down count (+0xBE, func_8013FEF4's) none. (W: the struct - 8)
static void full_power(int s) {
    u32 w = W(s);
    RDS16(w + 0xA2) = 255; RDS16(w + 0xA4) = 255;
    for (u32 k = 0; k < 5; k++) *(volatile float*)(w + 0x2BCu + 4u * k) = 50.0f;
    RDS16(w + 0xB6) = 0;
    RD8(w + 0xE6) &= (u8)~1u;                    // (DANGER over)
    if (RD8(w + 0xE1) & 1) RDS16(w + 0xA6) = 99;  // (as func_8011D05C: no SPECIAL for these)
    else { RDS16(w + 0xA6) = 100; RDS16(w + 0xA8) = 600; RD8(w + 0xE6) |= 2; }
}
// While the player is out with a continue to come (or free play's moment), his slot counts as in for
// the match's own "is it over?" (func_8011723C): the Rumble isn't over round him.
// (rumbleout, 2026-11-26: the players' report on 0.86.0 -- "when player is eliminated, the Royal Rumble continues with his
// character outside the ring indefinitely. He can walk around, pull people under the ropes from the ring, etc. The match
// should end (unless continues are set)".) A controller's slot is held out for a continue -- counted as in for the match's
// own "is it over?", kept in the match where he is, never given an entrant -- only while a continue is really on offer for
// it: RUMBLE CONTINUE on, and in Arcade the arcade's own Royal Rumble (the one watch_match puts on CONTINUE?, with credits,
// a coin in its countdown or free play), in Regular his CONTINUE? countdown not run out. It used to be held whenever the
// continue might come (in Regular with RUMBLE CONTINUE off, or after the countdown, too): his man stayed in the match,
// outside and on his controller, to the Rumble's end. Not held, he is out as the game has an eliminated man: he leaves
// (arcade_rr_frame) and, with no other player still in, the match ends for the players (rr_players_out_step).
static int rr_cont_held(int s) {
    if (!rr_cont_on || rr_absent(s) || rr_cpu(s)) return 0;
    if (nm_arcade()) return active_any() && game_mode == GM_STORY && sp_kind == SP_RUMBLE;
    return s < NM_SLOTS_CAP && reg_cont[s] >= 0;
}
// He's back: in the Rumble again (out of the match no more, the clock's elimination time gone, in
// the HUD's count), at full power. Down in the ring (pinned), he gets up the game's own way; outside,
// the computer takes him back in under the ropes (rr_walk_in_step) and hands him back.
#define WALK_IN_FRAMES (60 * 12)
static void rr_walk_in_step(void);
static void rr_back_in(void) {
    flight_event(FL_BACK_IN, (u32)rr_walk_slot, 0);
    int s = rr_back_slot >= 0 ? rr_back_slot : rr_player_slot();
    rr_back_slot = -1;
    rr_player_out = 0;
    for (int pl = 0; pl < 2; pl++) match_lost[pl] = 0;
    if (s < 0) return;
    u32 w = W(s);
    RD16(w + 0x8C) &= (u16)~0x33u;         // (out, out and standing, and any elimination still to be counted)
    RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)s) = -1;
    RD8(w + 0xE1) |= 0x10;
    full_power(s);
    dbg_back_in++;
    // Till he's on his feet in the ring (rr_walk_in_step): the Rumble's count-out rule -- 0x400:
    // standing outside is out, func_800E5EB8 -- off, or wherever he lands outside (where he is now,
    // or thrown out of a move he was in) would have him out again at once (over the top still is
    // out, a move's); and while outside, the computer drives him back in under the ropes.
    rr_walk_rule = RD32(NM_RR_RULES) & 0x400u;
    RD32(NM_RR_RULES) &= ~0x400u;
    rr_walk_slot = s; rr_walk_in = WALK_IN_FRAMES;
    rr_walk_in_step();
}
static void rr_walk_cpu(int s, int on) {
    u32 w = W(s);
    if (on) { RD8(w + 0xE1) |= 0x08; if (s < 4) RD32(NM_MATCH_FLAGS) |= 1u << s; }
    else { RD8(w + 0xE1) &= (u8)~0x08; if (s < 4) RD32(NM_MATCH_FLAGS) &= ~(1u << s); }
}
static void rr_walk_in_step(void) {
    if (rr_walk_slot < 0) return;
    u32 w = W(rr_walk_slot);
    int outside = (RD16(w + 0x7A) & 4) != 0;
    // on his feet in the ring, out again (over the top), or out of time: his controller, and the rule
    if (--rr_walk_in <= 0 || (RD16(w + 0x8C) & 1) || (!outside && RDS32(w + 0x0C) == 1)) {
        rr_walk_cpu(rr_walk_slot, 0);
        RD32(NM_RR_RULES) |= rr_walk_rule; rr_walk_rule = 0;
        rr_walk_slot = -1; rr_walk_in = 0;
        return;
    }
    rr_walk_cpu(rr_walk_slot, outside);
}
// func_8011723C (ovl_e), the game's: slot is eliminated (out of the match, +0x94 bit 0) -> 1: the
// match is over. Migrated natively to exe/WWFNoMercyRecomp/src/main/native/native_rumble.cpp (rumble_elim_check).
#ifdef ARCADE_TEST
s32 arcade_elim_check(s32 slot) {
    u32 flags = RD32(NM_MATCH_FLAGS);
    // (RUMBLE CONTINUE off, W9: nothing held -- the player's elimination is the game's own)
    // (Regular has no paying players: a human slot is held while his CONTINUE? countdown runs, W9/W10 -- rumbleout: it was
    //  held whenever the continue was on, the countdown run out too)
    // (rumbleout: a controller's slot is held only while a continue is on offer for it -- rr_cont_held, each slot its own)
    int slots = nm_slots(), live = rr_live(), hold = live && rr_cont_held(slot);
    RD16(W(slot) + 0x8C) |= 1;
    flight_event(FL_ELIM, (u32)slot, (u32)hold | (u32)RD16(W(slot) + 0x98) << 16);
    if (slot == rr_reelim_slot) {                // (rumbleout: marked out again for this check -- his elimination's time as it was)
        RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)slot) = rr_reelim_time;
        rr_reelim_slot = -1;
    }
    // (survivor, 2026-11-26: a Survivor Series elimination match -- the man's team has men left: the match goes on, teams.c)
    { extern int teams_elim_live(void); extern int teams_on_elim(s32 slot);
      if (teams_elim_live()) { int r = teams_on_elim(slot); if (r >= 0) return r; } }
    if (flags & 0x3B000u) return 1;
    if (!(flags & 0x4000u)) return 0;
    // (rumbleout) a controller's man out with no continue for him, and no other player in: the players' match is over --
    // 1, and the decision this check asks for next is forced (arcade_rr_co_call), as the game's Survival's for its player
    if (live && !rr_cpu(slot) && !rr_absent(slot) && !hold && !rr_players_over && !rr_players_in(slots, slot)) {
        rr_players_over = 1;
        flight_event(FL_MATCH_OVER, (u32)slot, 0xFFu);
        return 1;
    }
    int b = (RD32(NM_RR_RULES) & 0x100000u) || (flags & 0x400000u);
    if (b && slot == 0) return 1;
    int in = 0;
    if (!(flags & 0x04000000u)) {
        if (RDS32(NM_RR_NEXT) < RDS32(NM_RR_COUNT)) return 0;
        for (int s = 0; s < slots; s++) in += !(RD16(W(s) + 0x8C) & 1) || (live && rr_cont_held(s));
    } else {
        int k = 0;
        for (int s = 0; s < slots; s++) k += (RD8(W(s) + 0xE9) & 4) != 0;
        if (k < slots - 1) return 0;
        for (int s = 0; s < slots; s++)
            if (!(RD16(W(s) + 0x8C) & 1) || (RD8(W(s) + 0xE9) & 1) || RDS32(W(s) + 0x0C) == 0xA3 ||
                (live && rr_cont_held(s))) in++;
        if (!(RD8(W(slot) + 0xE9) & 4)) return 0;
    }
    if (in < 2) flight_event(FL_MATCH_OVER, (u32)slot, (u32)in);
    return in < 2;
}
#endif

// (rumbleout) The players' match is over -- a Rumble a controller plays in, every controller's man out (eliminated, or
// gone) and none held for a continue -- and it ends the game's own way, through the game's own end check, as the game ends
// its Survival when its player (slot 0, rule 0x100000) is eliminated: func_80116CDC, a man's out bit, eliminate_slot
// (arcade_elim_check: 1, the match is over) and the match's decision forced (story.c story_co_call -> arcade_rr_co_call:
// func_80117438(0x80000 count-out, 1) -- the men in the ring the winners, those out the losers), then the check's bell and
// its yes to the match step (func_80114514: the state on). The player's own elimination goes that way at once
// (arcade_elim_check). A player held for a continue had his elimination answered "not over": once his countdown runs out
// with no other player in, he is marked as the game's count-out marks a man out -- his result's lost bit 0x10 (+0x94, here
// W + 0x8C: the survivor branch's way, f9651eac) -- and the game's end check finds him at the end of this step. Once a
// match; never once the game's own end has come (the result up, 0x801594D0); never in a Rumble nobody plays.
#define NM_RESULT_UP_RR 0x801594D0u   // s16: the match's result is up (note_match_end_reason; story.c, commentary.c)
// any controller's man still in the Rumble but `not_this` -- in, coming in, or held for a continue
static int rr_players_in(int slots, int not_this) {
    for (int s = 0; s < slots; s++) {
        s32 pad = RDS32(NM_SLOT_PAD + 4u * (u32)s);
        if (s == not_this || pad < 1 || pad > 4 || rr_absent(s)) continue;   // (the computer's, an empty slot, or gone)
        if (!(RD16(W(s) + 0x8C) & 1) || (RD8(W(s) + 0xE9) & 1) || rr_cont_held(s)) return 1;
    }
    return 0;
}
// -> 1: a player's man marked out for the game's end check this step (he doesn't leave before it has seen him)
static int rr_players_out_step(int slots) {
    if (rr_players_over || rr_reelim_slot >= 0 || RD16(NM_RESULT_UP_RR) || RD8(NM_MATCH_DONE)) return 0;
    if (rr_players_in(slots, -1)) return 0;
    for (int s = 0; s < slots; s++) {
        s32 pad = RDS32(NM_SLOT_PAD + 4u * (u32)s);
        if (pad < 1 || pad > 4 || rr_absent(s) || !(RD16(W(s) + 0x8C) & 1)) continue;
        rr_reelim_slot = s; rr_reelim_time = RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)s);
        RD16(W(s) + 0x8C) |= 0x10u;                       // (the count-out lost bit: the end check's)
        flight_event(FL_MATCH_OVER, 0xFFu, (u32)s);
        return 1;
    }
    return 0;
}
// (rumbleout) story.c story_co_call -- the game's end check (func_80116CDC) asking for the match's decision once a slot's
// elimination said "over": the players' end (rr_players_over 1, arcade_elim_check) -> the decision forced, as the check
// forces it for its Survival's player: func_80117438(how, 1); its answer is the check's. -1: not ours.
extern s32 func_80117438(u32 how, s32 forced);
s32 arcade_rr_co_call(u32 how, s32 forced) {
    if (rr_players_over != 1 || !rr_live()) return -1;
    rr_players_over = 2;
    (void)forced;
    return func_80117438(how, 1);
}
// Each frame of the match, before the game's Rumble entrance manager (func_8011D400) runs.
void arcade_rr_frame(void) {
    if (!rr_live()) {
        if (rr_mode == RR_LIVE && RDS32(NM_MODE) != -2) rr_mode = RR_OFF;
        return;
    }
    // the player is out: where the Rumble stands, kept up to date for a continue
    if (rr_player_out) rumble_capture();
    s32 t = rr_clock();
    int in = 0, coming = 0, slots = nm_slots();
    for (int s = 0; s < slots; s++) { if (rr_in(s)) in++; if (!rr_absent(s) && (RD8(W(s) + 0xE9) & 1)) coming++; }
    // the clock calls the next entrant; and anyone left alone in the ring doesn't wait for him
    if (RDS32(NM_RR_NEXT) + rr_due < RDS32(NM_RR_COUNT) &&
        (t - rr_last_call >= rr_interval() || (in <= 1 && rr_due == 0 && coming == 0))) {
        rr_called++; rr_due++;
        rr_last_call = t;
    }
    // an entrant called goes to a free slot: one whose Superstar was eliminated, or an empty one
    while (rr_due > 0) {
        int pick = -1;
        for (int s = 0; s < slots && pick < 0; s++) if (rr_out_cpu(s)) pick = s;
        for (int s = 0; s < slots && pick < 0; s++) if (rr_absent(s) && rr_cpu(s)) pick = s;
        if (pick < 0) break;                        // (the ring full: the next elimination takes him)
        if (rr_absent(pick)) rr_return(pick);
        // (in the Rumble only if an entrant is given: a slot marked so with none -- the player out, his continue
        // still to come -- was its eliminated Superstar back in the match, the Rumble's end the eliminated
        // brawling on with everyone, 2026-10-27; and the entrant's in, not eliminated when the one he replaces was)
        u8 e1 = RD8(W(pick) + 0xE1);
        RD8(W(pick) + 0xE1) = e1 | 0x10;
        if (!plat_game_call(GF_RR_ENTRANT, (u32)pick, 0, 0)) { RD8(W(pick) + 0xE1) = e1; break; }
        RD8(W(pick) + 0xE9) |= 1;
        RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)pick) = -1;
    }
    // the player's continue (or free play's moment) is through: back in the Rumble where he is
    if (rr_restore_due > 0 && --rr_restore_due == 0) rr_back_in();
    rr_walk_in_step();
    const int marked = rr_players_out_step(slots);   // (rumbleout: a held player's countdown run out, nobody else in)
    // an eliminated Superstar who has landed outside, with nobody coming for his slot, leaves --
    // not a player whose continue is on offer: he stays where he is while his CONTINUE? countdown runs (his slot is held,
    // the Rumble goes on round him), and is back in it at full power with a continue. A player with none to come leaves as
    // the computer's men do (rumbleout: he stayed, on his controller, to the Rumble's end)
    for (int s = 0; s < slots; s++) {
        if (!rr_out(s) || rr_cont_held(s) || (marked && s == rr_reelim_slot)) continue;
        s32 ph = RDS32(W(s) + 0x0C);
        if ((ph == 1 || ph == 0x31) && (RD16(W(s) + 0x7A) & 4)) rr_leave(s);
    }
    // nobody faces an empty slot
    for (int s = 0; s < slots; s++) {
        if (rr_absent(s)) continue;
        s32 tg = RDS32(W(s));
        if (tg >= 0 && tg < slots && (tg == s || rr_absent(tg))) plat_game_call(GF_RETARGET, NM_TB + WRESTLER_SIZE * (u32)s, 1, 0);
    }
}
#endif

// The match HUD (func_800DEDE0) has updated: an empty slot has no panel (its frame, bar and name:
// three of the HUD's sprite objects, each pointing at its instance, whose flag 0x80 hides it), nor
// has a slot whose entrant is on the way but not loaded yet (it would show who was there before).
#ifndef ARCADE_TEST
void arcade_rr_hud(void) { logic_rt_share(); plat_logic_rr_hud(); }
#else
static const u32 rr_hud_obj[3] = { SIXA_80154668, SIXA_801556F0, SIXA_80155B50 };
#define HUD_OBJ_SIZE 0xDCu
static void rr_hud_meters(void);
void arcade_rr_hud(void) {
    { extern void match_slots_hud(void); match_slots_hud(); }   // (any32: an extra slot has no panel -- slots.c)
    rr_hud_meters();                              // (any Royal Rumble with more than six in the ring, both modes)
    if (!rr_live()) return;
    for (int s = 0, slots = nm_slots(); s < slots; s++) {
        u32 w = W(s);
        u16 who = RD16(w + 0xD0);
        int unloaded = ((RD8(w + 0xE9) & 1) || RDS32(w + 0x0C) == 0xA3) &&
                       (RD16(w + 0x98) != who || RD16(NM_CAM_IDS + 2u * (u32)s) != who);
        if (!rr_absent(s) && !unloaded) continue;
        for (int k = 0; k < 3; k++) {
            u32 inst = RD32(rr_hud_obj[k] + HUD_OBJ_SIZE * (u32)s + 0x14);
            if (GAME_PTR(inst)) RD32(inst) |= 0x80u;
        }
    }
}

// ---- The power meters of a Royal Rumble with more than six in the ring (2026-11-15, gameplayfix; the spec) ----
// The engine gives every slot a panel (meter, frame, name) at the place its HUD record's byte 0 names (& 7) in six-entry
// tables (six-engine rw/r_hud.c: 0 top left, 1 bottom left, 2 top right, 3 bottom right, 4 top centre, 5 bottom centre),
// and slot k's byte is k: past six they read past the tables -- the uneven grid of up to nine panels over the action, and
// slots 8 and 9 on top of 0 and 1 (playtest 2026-11-15, shots 6 and 8). The spec: at most 8 meters; the others in the ring
// get none; when a wrestler with a meter is eliminated, the next one in the queue (by entry order) takes it; never more
// over the action than before. Here: at most RR_METERS meters (6: the places the engine has -- two more need wider
// tables in the engine, see gameplayfix NOTES), each on a place of its own; a player's man always has one; the rest go
// by the Rumble's entry order (the order list's index, +0xF0). A meter given to a slot moves the slot's place (byte 0)
// and puts its three still parts there the way the HUD's set-up does (place_player_hud_parts, func_800DEAB0); the moving
// ones (the bar) follow byte 0 by themselves every frame. A slot without one has its panel hidden as arcade_rr_hud hides
// an empty slot's (its frame, bar and name: rr_hud_obj). Six or fewer in the match: untouched, the engine's own HUD.
#ifdef NM_SIX
#define RR_METERS        6
#define HUD_REC          0x8016B9F0u      // u8 place, ..., +8 / +0xA the place's x / y (0xC a slot; stock 0x80154638)
#define HUD_LAYOUT       0x8016DE70u      // u8 a slot: the panel's picture set (0x14: "pick again")
#define HUD_BONE_SIZE    0xDCu
#define HUD_PART_SIZE    0x34u
#define HUD_T_B78        0x807847D8u      // rw_hud_B78.. (s16 x 6 each; the blob's tables, place_player_hud_parts reads them)
#define HUD_T_BD0        0x807847F0u
#define HUD_T_BD8        0x807847FCu
#define HUD_T_BE0        0x80784808u
#define HUD_T_BE8        0x80784814u
extern void func_800DC85C(u32 bone, u32 part, u32 sprite);   // place_hud_quad_points (ovl_e)
static s8 rrm_place[NM_SLOTS_CAP];        // each slot's meter place (-1: none)
static u16 rrm_who[NM_SLOTS_CAP];         // ... and the Superstar it was given to (a new entrant in the slot: a new choice)
static int rrm_on;
static struct { s16 x, y; float ax, ay, sx, sy; u8 r, g, b, a; } rrm_sprite __attribute__((aligned(8)));
static s16 hud_t(u32 table, int place) { return RDS16(table + 2u * (u32)place); }
// (the blob's tables where this build expects them: rw/r_hud.c's values -- the left / right / centre x 48 / 335 / 192 and the
//  rows' y 20 / 203. A six-man engine whose blob has moved them: no meters of ours, the engine's HUD as it is.)
static int hud_tables_here(void) {
    static const s16 x[6] = { 48, 48, 335, 335, 192, 192 }, y[6] = { 20, 203, 20, 203, 20, 203 };
    for (int p = 0; p < 6; p++) if (hud_t(HUD_T_BD0, p) != x[p] || hud_t(HUD_T_BD8, p) != y[p]) return 0;
    return 1;
}
// the slot's three still parts at place p, as place_player_hud_parts puts slot p's
static void rrm_put(int s, int p) {
    u32 rec = HUD_REC + 0xCu * (u32)s, bone = HUD_BONE_SIZE * (u32)s, part = HUD_PART_SIZE * (u32)s;
    RD8(rec) = (u8)((RD8(rec) & 0xC0u) | (u32)p);
    RDS16(rec + 8) = hud_t(HUD_T_BD0, p);
    RDS16(rec + 0xA) = hud_t(HUD_T_BD8, p);
    rrm_sprite.ax = rrm_sprite.ay = 0.0f;
    rrm_sprite.r = rrm_sprite.g = rrm_sprite.b = rrm_sprite.a = 0xFF;
    rrm_sprite.x = hud_t(HUD_T_BD0, p); rrm_sprite.y = hud_t(HUD_T_BD8, p); rrm_sprite.sx = 1.0f; rrm_sprite.sy = 1.0f;
    func_800DC85C(SIXA_80154668 + bone, 0x8016D7F0u + part, (u32)&rrm_sprite);
    rrm_sprite.x = hud_t(HUD_T_BE0, p); rrm_sprite.y = hud_t(HUD_T_BE8, p); rrm_sprite.sx = 0.95f; rrm_sprite.sy = 0.6f;
    func_800DC85C(SIXA_80155B50 + bone, 0x80176F10u + part, (u32)&rrm_sprite);
    RD8(HUD_LAYOUT + (u32)s) = 0x14;      // (its pictures picked again: a right-hand place has its own)
    rrm_sprite.x = hud_t(HUD_T_B78, p); rrm_sprite.y = hud_t(HUD_T_BD8, p); rrm_sprite.sx = 2.0f; rrm_sprite.sy = 1.0f;
    func_800DC85C(0x80170E90u + bone, 0x80172A10u + part, (u32)&rrm_sprite);
}
// a slot that may have a meter: someone there, loaded, not eliminated
static int rrm_wants(int s) {
    u32 w = W(s);
    if (rr_absent(s) || rr_out(s)) return 0;
    u16 who = RD16(w + 0xD0);
    if (((RD8(w + 0xE9) & 1) || RDS32(w + 0x0C) == 0xA3) && (RD16(w + 0x98) != who || RD16(NM_CAM_IDS + 2u * (u32)s) != who)) return 0;
    return 1;
}
// who comes first for a free meter: a player's man, then the earliest in the Rumble's order
static int rrm_before(int a, int b) {
    int ha = !rr_cpu(a), hb = !rr_cpu(b);
    if (ha != hb) return ha;
    return RD8(W(a) + 0xF0) < RD8(W(b) + 0xF0);
}
static void rr_hud_meters(void) {
    int slots = nm_slots();
    int live = RDS32(NM_MODE) == -2 && (RD32(NM_MATCH_FLAGS) & NM_MATCH_FLAGS_RUMBLE) && RD16(NM_MATCH_FRAMES) != 0xFFFF &&
               slots > NM_SLOTS_MAX && hud_tables_here();
    if (!live) { rrm_on = 0; return; }
    if (!rrm_on) {                        // (a new match: the set-up has put slot k at place k)
        for (int s = 0; s < NM_SLOTS_CAP; s++) { rrm_place[s] = -1; rrm_who[s] = 0; }
        rrm_on = 1;
    }
    u8 used[RR_METERS] = { 0 };
    // a meter is given back when its man is eliminated or gone, or another man has the slot
    for (int s = 0; s < slots; s++) {
        int p = rrm_place[s];
        if (p < 0) continue;
        if (!rrm_wants(s) || RD16(W(s) + 0xD0) != rrm_who[s]) { rrm_place[s] = -1; continue; }
        used[p] = 1;
        if ((RD8(HUD_REC + 0xCu * (u32)s) & 7u) != (u32)p) rrm_put(s, p);   // (the HUD set up again: put back)
    }
    for (;;) {                            // free meters to those waiting, the first in the queue first
        int best = -1;
        for (int s = 0; s < slots; s++)
            if (rrm_place[s] < 0 && rrm_wants(s) && (best < 0 || rrm_before(s, best))) best = s;
        if (best < 0) break;
        int p = 0;
        while (p < RR_METERS && used[p]) p++;
        if (p == RR_METERS) {             // none free: a player's man takes the last-in CPU man's
            if (rr_cpu(best)) break;
            int last = -1;
            for (int s = 0; s < slots; s++)
                if (rrm_place[s] >= 0 && rr_cpu(s) && (last < 0 || rrm_before(last, s))) last = s;
            if (last < 0) break;
            p = rrm_place[last];
            rrm_place[last] = -1;
        }
        used[p] = 1;
        rrm_place[best] = (s8)p;
        rrm_who[best] = RD16(W(best) + 0xD0);
        rrm_put(best, p);
    }
    // the rest: no panel at all
    for (int s = 0; s < slots; s++) {
        if (rrm_place[s] >= 0) continue;
        for (int k = 0; k < 3; k++) {
            u32 inst = RD32(rr_hud_obj[k] + HUD_BONE_SIZE * (u32)s + 0x14);
            if (GAME_PTR(inst)) RD32(inst) |= 0x80u;
        }
    }
}
#else
static void rr_hud_meters(void) {}
#endif
#endif

// A challenge stops the Royal Rumble: what it stands at, for the winner to go on with
#ifndef ARCADE_TEST
#else
// (rr_open(1)): the CPU Superstars in the ring, then everyone still to come, in order.
static void rr_keep(int li, int n) {
    if (li < 0 || li >= n || rr_rest_n >= RR_MAX) return;
    u16 id = RD16(NM_RR_LIST + 2u * (u32)li);
    if (id == 0xFFFF || id == 0) return;
    rr_rest[rr_rest_n] = id;
    rr_rest_a[rr_rest_n] = RD8(NM_RR_TABLE_A + (u32)li);
    rr_rest_b[rr_rest_n] = RD8(NM_RR_TABLE_B + (u32)li);
    rr_rest_n++;
}
static void rumble_capture(void) {
    s32 n = RDS32(NM_RR_COUNT), next = RDS32(NM_RR_NEXT);
    if (n <= 0 || n > 100 || next < 0 || next > n) return;
    rr_rest_n = 0;
    for (int s = 0, slots = nm_slots(); s < slots; s++)
        if (rr_cpu(s) && (rr_in(s) || (!rr_absent(s) && (RD8(W(s) + 0xE9) & 1)))) {
            int li = (RD8(W(s) + 0xE9) & 1) ? RD8(W(s) + 0xF0) : RD8(W(s) + 0xF0);
            rr_keep(li, n);
        }
    rr_kept = rr_rest_n > 3 ? 3 : rr_rest_n;
    rr_next_cap = next;
    for (int i = next; i < n; i++) rr_keep(i, n);
    s32 waited = rr_clock() - rr_last_call;
    rr_time0 = waited < 0 ? 0 : waited;
}
#endif

// ---- Versus PLAYER page: two players, both in -----------------------------------------------------
// The page has eight rows; each carries the option it shows (+0x61, one numbering for every match
// type) and a hidden flag (+0x4B). Singles: 0 1P vs 2P, 1 1P vs CPU, 2 CPU vs 1P, 3 Watch.
// Triple Threat 4..10: 1P/2P/3P, 1P/2P/CPU, 1P/CPU/2P, 1P/CPU/CPU, CPU/1P/CPU, CPU/CPU/1P, Watch.
// Handicap 11..16: 1P&2P/3P, 1P&2P/CPU, 1P&CPU/2P, 1P&CPU/CPU, CPU&CPU/1P, Watch. Tag 17..24:
// 1P&2P/3P&4P, 1P&2P/3P&CPU, 1P&2P/CPU&CPU, CPU&CPU/1P&2P, 1P&CPU/2P&CPU, 1P&CPU/CPU&CPU,
// CPU&CPU/1P&CPU, Watch. The arcade keeps the ones with 1P and 2P and nobody else's controller:
// the rows are re-dealt with those, the rest hidden. When one line-up is all there is (1P vs 2P,
// 1P vs 2P vs CPU), the page chooses it itself and the menus go on to ARENA (going back from ARENA
// goes on to MATCH).
#define PLAYER_ROWS 8
#define ROW_SIZE    0x88
// (one of each line-up: a mirror or re-ordering of the same sides isn't offered twice)
int dbg_no_players;
#ifdef ARCADE_TEST
static int versus_option(int id) { return id == 0 || id == 5 || id == 12 || id == 13 || id == 19 || id == 21; }
// One player's Versus (the championship list's row): his against the CPU -- 1P vs CPU, 1P / CPU / CPU, 1P & CPU vs CPU,
// CPU & CPU vs 1P (the two sides of a handicap match), 1P & CPU vs CPU & CPU. (Watch, and the CPU-first mirrors, not.)
static int solo_option(int id) { return id == 1 || id == 7 || id == 14 || id == 15 || id == 22; }
static int vs_solo(void) { return sp_versus && game_mode == GM_STORY; }
static int players_from;          // the screen before the PLAYER page
static int players_done;
static int players_auto;          // (the page is one line-up: the arcade passes it, the players' A / B kept off it)
static void players_restore(void);
static void players_page(void) {
    if (dbg_no_players || !nm_arcade()) return;   // (Arcade only, 2026-11-07: Regular's PLAYER page keeps all its line-ups)
    if (!in_menus()) { players_done = 0; return; }
    s16 scr = RDS16(NM_SCREEN);
    if (scr != SCR_PLAYERS) { players_done = 0; players_auto = 0; players_from = scr; return; }
    u32 rec = menu_record(SCR_PLAYERS), items = RD32(rec + 0x14);
    if (!GAME_PTR(items)) return;
    int ids[PLAYER_ROWS], n = 0, keep[PLAYER_ROWS], k = 0;
    for (int i = 0; i < PLAYER_ROWS; i++) {
        u32 row = items + (u32)i * ROW_SIZE;
        if (RD8(row + 0x4B) || RD8(row + 0x61) == 0xFF) continue;
        ids[n++] = RD8(row + 0x61);
    }
    if (n == 0) return;
    int solo = vs_solo();
    for (int i = 0; i < n; i++) if (solo ? solo_option(ids[i]) : versus_option(ids[i])) keep[k++] = ids[i];
    if (k == 0) return;                               // (not a page this knows: left alone)
    if (k != n) {
        int cur = RD8(rec + 5), cur_id = cur < PLAYER_ROWS ? RD8(items + (u32)cur * ROW_SIZE + 0x61) : -1;
        for (int i = 0; i < PLAYER_ROWS; i++) {
            u32 row = items + (u32)i * ROW_SIZE;
            if (i < k) {
                RD8(row + 0x61) = (u8)keep[i];
            } else {
                RD8(row + 0x4B) = 1; RD8(row + 0x56) = 0; RD8(row + 0x60) = 0xFF; RD8(row + 0x61) = 0xFF;
            }
        }
        RD8(rec + 5) = 0;
        for (int i = 0; i < k; i++) if (keep[i] == cur_id) RD8(rec + 5) = (u8)i;
    }
    players_auto = k == 1;
    if (k == 1 && !players_done && scr_stable >= 2 && !menus_loading() && inject_frames == 0) {
        players_done = 1;
        if (players_from == SCR_ARENA) menu_change(SCR_EXHIBITION);   // (L from ARENA: on back to MATCH)
        else { players_restore(); menu_confirm(SCR_PLAYERS, -1); }     // 1P vs 2P: on to ARENA
        // (the page's own rows back first, the cursor on the line-up's: the game takes the choice by its row -- one
        // player's 1P vs CPU, re-dealt onto row 0, went as row 0's 1P vs 2P, and the select waited for player 2's pick)
    }
}

// The game takes the choice by its row (the cursor), so when a player confirms, the page gets its
// own rows back, the cursor on the row of the option chosen; the menus move on to the next page in
// the same frame, so the restored page is never drawn.
static const u8 option_first[4] = { 0, 4, 11, 17 }, option_last[4] = { 3, 10, 16, 24 };
static void players_restore(void) {
    if (!nm_arcade()) return;                      // (Arcade only: the page is re-dealt only there)
    u32 rec = menu_record(SCR_PLAYERS), items = RD32(rec + 0x14);
    if (!GAME_PTR(items)) return;
    int cur = RD8(rec + 5);
    if (cur >= PLAYER_ROWS) return;
    int id = RD8(items + (u32)cur * ROW_SIZE + 0x61);
    int g = -1;
    for (int i = 0; i < 4; i++) if (id >= option_first[i] && id <= option_last[i]) g = i;
    if (g < 0) return;
    for (int i = 0; i < PLAYER_ROWS; i++) {
        u32 row = items + (u32)i * ROW_SIZE;
        int o = option_first[g] + i;
        if (o <= option_last[g]) { RD8(row + 0x4B) = 0; RD8(row + 0x56) = 0xFF; RD8(row + 0x60) = 7; RD8(row + 0x61) = (u8)o; }
        else { RD8(row + 0x4B) = 1; RD8(row + 0x56) = 0; RD8(row + 0x60) = 0xFF; RD8(row + 0x61) = 0xFF; }
    }
    RD8(rec + 5) = (u8)(id - option_first[g]);
}
#endif

// ---- the Multi Play sub-header reads "versus" -----------------------------------------------------
// The red italic "exhibition" under MULTI PLAY is a CI4 texture the menus load into their heap. The
// same lettering re-cut from the game's other sub-headers ("pay per view", "guest referee") spells
// "versus"; it is written over the loaded texture, so the game draws its own header with it.
#include "versus_tex.h"
#ifdef ARCADE_TEST
#define HDR_WORDS (sizeof(hdr_versus) / 4)
static u32 hdr_word(const unsigned char* b, u32 i) {
    return ((u32)b[i * 4] << 24) | ((u32)b[i * 4 + 1] << 16) | ((u32)b[i * 4 + 2] << 8) | b[i * 4 + 3];
}
static int hdr_is(u32 a, const unsigned char* b) {
    if (RD32(a) != hdr_word(b, 0) || RD32(a + 0x40) != hdr_word(b, 0x10)) return 0;
    for (u32 i = 0; i < HDR_WORDS; i++) if (RD32(a + i * 4) != hdr_word(b, i)) return 0;
    return 1;
}
static u32 hdr_addr = 0x801C0800u;
static int hdr_scan_screen = -1;
static void header_versus(void) {
    if (!nm_arcade()) return;                      // (Arcade only, 2026-11-07: Regular's sub-header stays "exhibition")
    if (!title_loaded() || RDS32(NM_MODE) != 0) { hdr_scan_screen = -1; return; }
    int scr = RDS16(NM_SCREEN);
    if (!hdr_is(hdr_addr, hdr_exhibition)) {
        if (hdr_is(hdr_addr, hdr_versus) || scr == hdr_scan_screen) return;
        hdr_scan_screen = scr;                     // once per page: look for it in the menus' heap
        u32 a;
        for (a = 0x80180000u + SIX_HEAP_SHIFT; a < 0x80200000u + SIX_HEAP_SHIFT; a += 8)   // (in the heap: it moves with it)
            if (RD32(a) == hdr_word(hdr_exhibition, 0) && hdr_is(a, hdr_exhibition)) break;
        if (a >= 0x80200000u) return;
        hdr_addr = a;
    }
    for (u32 i = 0; i < HDR_WORDS; i++) RD32(hdr_addr + i * 4) = hdr_word(hdr_versus, i);
}
#endif

// ---- routing: taking the game where the players are going -----------------------------------------
u32 dbg_leave_retries, dbg_menu_cam;
#ifdef ARCADE_TEST
static void set_goal(int g, int wait) {
    flight_event(FL_GOAL, (u32)g, (u32)wait);
    if (banner_paused && match_running()) RDS16(NM_MATCH_PAUSED) = 0;
    banner_paused = 0;
    goal = g; goal_frames = 0; goal_wait = wait; leave_asked = 0; leave_fast = 0;
}

static int goal_return_screen(void) {
    return goal == G_TITLE ? SCR_TITLE : goal == G_STORY ? SCR_SINGLEPLAY : SCR_MULTIPLAY;
}

// The menus' camera (ovl_a: eye 0x80104490, looked at 0x8010449C, where it's going 0x801044A8, and the page's place
// 0x80104478 / 0x80104540; the page 0x801044D4): each page has its place, and the menus glide the camera there as
// pages change. From an attract demo (coin + Start) the menus come straight onto Single Play and the camera stays at
// its far place (0, 200, -1280): the page's 3D scene came out small (2026-10-28). On Single Play and the
// championship list, still there, it's put at the page's own (as from the title: (100, 50, 520), looking 500 on).
// And Versus's MATCH page, put up by the arcade from the championship list (a challenger), draws its rows at Multi
// Play's place (750, 0, 720), page 13: the camera left at the championship's (or the far place) showed the page with
// nothing on it -- after a story and a reset, when Multi Play's page wasn't built afresh on the way (2026-10-29).
#define MENU_CAM 0x80104478u
static void menu_cam_put(float x, float y, float z, u32 page) {
    static const u32 at[4] = { 0x80104478u, 0x80104490u, 0x801044A8u, 0x80104540u };
    for (int i = 0; i < 4; i++) {
        volatile float* p = (volatile float*)at[i];
        p[0] = x; p[1] = y; p[2] = z;
    }
    volatile float* l = (volatile float*)0x8010449Cu;
    l[0] = x; l[1] = y; l[2] = z + 500.0f;
    RD32(0x801044D4u) = page;
    dbg_menu_cam++;
}
static void menu_cam_fix(void) {
    if (!nm_arcade() || !in_menus()) return;      // (Arcade only: for the arcade's direct routing)
    s16 scr = RDS16(NM_SCREEN);
    volatile float* e = (volatile float*)0x80104490u;
    int far = e[0] == 0.0f && e[1] == 200.0f && e[2] == -1280.0f;
    int champ = e[0] == 100.0f && e[1] == 50.0f && e[2] == 520.0f;
    if ((scr == SCR_SINGLEPLAY || scr == SCR_CHAMPIONSHIP) && far) menu_cam_put(100.0f, 50.0f, 520.0f, 14);
    if (scr == SCR_EXHIBITION && !menus_loading() && (far || champ)) {
        menu_cam_put(750.0f, 0.0f, 720.0f, 13);
        if (exh_is_exhibition()) {                    // (its rows were put where the camera was: put again)
            plat_game_call(GF_EXH_INIT, 0, 0, 0);
            RD8(menu_record(SCR_EXHIBITION) + 5) = 0;
        }
    }
}
// (the arcade taking the menus to Versus: the camera at Multi Play's place first, where the page is built)
static void menu_cam_multiplay(void) {
    if (!nm_arcade()) return;                      // (Arcade only)
    volatile float* e = (volatile float*)0x80104490u;
    if (e[0] != 750.0f || e[1] != 0.0f || e[2] != 720.0f) menu_cam_put(750.0f, 0.0f, 720.0f, 13);
}
static void route(int dt) {
    menu_cam_fix();
    if (goal == G_NONE) return;
    goal_frames += dt;
    if (goal_wait > 0) goal_wait -= dt;
    if (leave_fast && !match_running()) goal_wait = 0;      // nothing to hold still: on at once
    if (goal_frames > 60 * 60) { goal = G_NONE; return; }   // never got there: leave it to the players
    s32 mode = RDS32(NM_MODE);

    if (mode == -6) {
        // a demo: its own fade-out (what Start does in a demo), once the match loop runs and its
        // opening fade-in is over (two fades at once never finish)
        u16 f = RD16(NM_MATCH_FRAMES);
        if (f != 0xFFFF && RD8(NM_MATCH_FADING_IN) == 0) RD8(NM_FADE_FLAGS) |= 0x80;
        return;
    }
    if (intro_running()) { RDS32(NM_MODE) = 1; return; }              // the intro movie: skipped
    if (!in_menus()) {
        // an entrance (the match is loaded, its entrance steps run first): straight to their end
        s32 step = RDS32(NM_SCENE_STEP);
        if (leave_fast && mode == 0 && RDS16(NM_SCREEN) == SCR_MATCH && step > 0 && step < 30)
            RDS32(NM_SCENE_STEP) = 30;                   // the entrances' last step: the match starts
        // in a match: it ends through its own exit, and the menus open where we're going
        if (match_running() && leave_fast && goal_wait <= 0 && !leave_asked && RD8(NM_MATCH_FADING_IN))
            RD8(NM_MATCH_FADING_IN) = 0;                 // a challenger doesn't wait for the fade-in
        // (the banner's hold let go first: asked while the game's pause flag was up, the quit was dropped as the pause
        // ended and the Rumble went on under HERE COMES A NEW CHALLENGER, 2026-10-29; and asked again if a second on
        // the match still runs, nothing leaving)
        if (goal_wait <= 0 && banner_paused) { if (match_running()) RDS16(NM_MATCH_PAUSED) = 0; banner_paused = 0; }
        if (leave_asked && match_running() && goal_frames - leave_asked_at > 60 && RDS16(NM_MATCH_LEAVE) == 0 &&
            RD8(NM_MATCH_DONE) == 0) { leave_asked = 0; dbg_leave_retries++; }
        if (match_running() && !leave_asked && goal_wait <= 0 && RDS16(NM_MATCH_LEAVE) == 0 &&
            RD8(NM_MATCH_DONE) == 0 && RD8(NM_MATCH_FADING_IN) == 0) {
            RD8(NM_MATCH_QUIT) = 1;
            RDS16(NM_MATCH_LEAVE) = leave_fast ? 1 : 60;
            leave_asked = 1; leave_asked_at = goal_frames;
        }
        if (leave_asked || mode != -2) RDS16(NM_RETURN_SCREEN) = (s16)goal_return_screen();
        return;
    }

    s16 scr = RDS16(NM_SCREEN);
    if (scr == SCR_TRANS_A || scr == SCR_TRANS_B || scr == SCR_MATCH) return;
    switch (goal) {
    case G_TITLE:
        if (scr == SCR_TITLE) { goal = G_NONE; return; }
        RDS16(NM_RETURN_SCREEN) = SCR_TITLE;      // the menus start over on their title
        RDS32(NM_MODE) = -1;
        return;
    case G_STORY:
        if (menus_loading()) return;                     // (a page is being loaded: wait for it)
        // (ABBREVIATED MENUS off, phase 3: a game starts on the game's own main menu -- its first page, Multi Play, as
        //  Start on the title opens it -- and the players go where they like from there; the arcade's routing stops)
        if (!short_menus) {
            if (scr == SCR_TITLE) { RDS16(NM_SCREEN_CHANGED) = 1; menu_change(SCR_MULTIPLAY); }
            else goal = G_NONE;
            return;
        }
        // from the title by way of the main menu's first page, the way Start on the title goes:
        // its set-up (GF_PAGE_INIT 2) is where the menus' wrestler models are readied (the
        // superstar select's model, the match card's torsos)
        int fresh = scr == SCR_TITLE;
        if (fresh) { RDS16(NM_SCREEN_CHANGED) = 1; menu_change(SCR_MULTIPLAY); scr = RDS16(NM_SCREEN); }
        // Story Mode starts on the championship list: the player picks the title to go for
        if (scr == SCR_CHAMPIONSHIP || is_select(scr)) { goal = G_NONE; return; }
        // (from anywhere else -- Multi Play's page, where a Royal Rumble's results' Next leaves the game -- the way from
        // the title: Multi Play's page and Single Play's built afresh where they stand, the camera at Single Play's
        // place. Single Play's page left as it was built before the match, the championship list came up with no
        // rows (a play test, after winning a Rumble, 2026-10-30; QA rumble_win_list) -- as Versus's MATCH page did)
        if (!fresh) {
            RDS16(NM_SCREEN_CHANGED) = 1; menu_change(SCR_MULTIPLAY);
            plat_game_call(GF_PAGE_INIT, SCR_SINGLEPLAY, 0, 0);
            menu_cam_put(100.0f, 50.0f, 520.0f, 14);
        }
        menu_choose(SCR_SINGLEPLAY, 0, ACT_CHAMPIONSHIP);
        return;
    case G_VERSUS:
        if (!short_menus) {                              // (ABBREVIATED MENUS off: as G_STORY's, the main menu)
            if (scr == SCR_TITLE) { RDS16(NM_SCREEN_CHANGED) = 1; menu_change(SCR_MULTIPLAY); }
            else goal = G_NONE;
            return;
        }
        // Versus is the Exhibition menu (match type, players, arena, rules, then the Superstar
        // Select), chosen the menus' own way; its announcer call ("Exhibition!") isn't wanted
        if (scr == SCR_EXHIBITION) { goal = G_NONE; return; }
        // (Multi Play's page built again where it stands, as the game builds it going there (menu_change): left as it
        // was built going by from the title to Story Mode, the camera at its far place then, the MATCH page's rows
        // were drawn behind the camera -- the page empty, after a reset or a game over, 2026-10-29)
        menu_cam_multiplay();
        if (scr != SCR_MULTIPLAY) { plat_game_call(GF_PAGE_INIT, SCR_MULTIPLAY, 0, 0); RD16(0x8015832Cu) = 0; }
        if (menu_choose(SCR_MULTIPLAY, 0, ACT_EXHIBITION) >= 0 && !dbg_keep_voice) RDS32(NM_MENU_SOUND) = -1;
        return;
    }
}

// One player's Versus (the championship list's row): Versus's menus are his. Opened the way the arcade takes two players
// to Versus (route G_VERSUS -- from the championship list as a challenger's is: QA versus_after_story_reset), left for
// the list by B on its MATCH page the way Story Mode is gone back to (route G_STORY: from anywhere but the title, Multi
// Play's and Single Play's pages built afresh and the camera at Single Play's place, then the championship).
static int versus_menus(void) { return game_mode == GM_VERSUS || vs_solo(); }
static void vs_open(void) {
    sp_versus = 1; sp_kind = SP_NONE;
    set_goal(G_VERSUS, 0);
    if (sfx_pending < 0) sfx_pending = SFX_MENU_CONFIRM;
}
static void vs_back(void) {
    sp_versus = 0;
    vs_cursor_pending = 1;
    set_goal(G_STORY, 0);
}

// ---- controllers --------------------------------------------------------------------------------
static void poll_keys(void) {
    for (unsigned k = 0; k < sizeof(watched_keys); k++) {
        int sc = watched_keys[k];
        int down = plat_key_down(sc);
        int idx = sc >> 3, bit = 1 << (sc & 7);
        int was = (key_prev[idx] & bit) != 0;
        if (down) key_prev[idx] |= (u8)bit; else key_prev[idx] &= (u8)~bit;
        if (down && !was) key_latch[idx] |= (u8)bit;
    }
}

static int key_edge(int sc) {
    int idx = sc >> 3, bit = 1 << (sc & 7);
    int hit = (key_latch[idx] & bit) != 0;
    key_latch[idx] &= (u8)~bit;
    return hit;
}

static u16 take_pressed(int i) { u16 v = pad_latch[i]; pad_latch[i] = 0; return v; }
#endif

// After the game read the controllers (NM_PADS): remember them and decide what the game sees. Both modes: the settings,
// the announcers, the game's lettering, the Titantron, QA's presses, the sounds asked for, the keys, F2 pausing a
// match. Then Regular (2026-11-07): every controller as it is (regular_pads). Arcade: the paying players'
// controllers (the player who started is the game's controller 1), nothing while the arcade's own things are up.
int dbg_sfx = -1;
int dbg_inject, dbg_inject_frames;
int dbg_passive;                  // tests: the plain game (the mod does nothing)
u32 dbg_call_addr, dbg_call_args[4];
s32 dbg_call_ret;
#ifdef ARCADE_TEST
static void pads_out(u16* ob, u8* ox, u8* oy);
static void regular_pads(const u16* raw, const u16* edge);
void arcade_pad_hook(void) {
    if (!settings_loaded) load_settings();
    draw_gtext_service();
    tron_main();
#ifdef ARCADE_TEST
    if (dbg_call_addr) { u32 a = dbg_call_addr; dbg_call_addr = 0;
        dbg_call_ret = ((s32 (*)(u32, u32, u32, u32))a)(dbg_call_args[0], dbg_call_args[1], dbg_call_args[2], dbg_call_args[3]); }
#endif
    if (dbg_passive) return;
    // (W10b: the NUMBER page's limits held before the menus' loop steps it this frame -- the controller read comes first)
    number_page_frame(1);
    // (QA, qa_versus: a press on player 1's controller, as the controller read it -- the arcade's handling and the game's
    // both see it as a player's)
    for (int q = 0; q < 2; q++)
        if (qa_pad_frames[q] > 0) { RD16(NM_PADS + 6u * (u32)port_player[q]) |= qa_pad_bits[q]; qa_pad_frames[q]--; }
    if (qa_stick_frames > 0) { RD8(NM_PADS + 2u) = (u8)qa_stick_x; qa_stick_frames--; }   // (QA: controller 1's stick)
    if (qa_pspecial) qa_pspecial_pad();   // (QA: player 1's controller pressed as a player would -- a grab, his special)
    if (qa_lj_p1) lumberjack_qa_pad(NM_PADS + 6u * (u32)port_player[0]);   // (QA: player 1 in a Lumberjack match, lumberjack.c)
    if (qa_gr_p1) guestref_qa_pad(NM_PADS + 6u * (u32)port_player[0]);     // (QA: player 1 in a Guest Referee match, guestref.c)
    { extern int qa_sv_p1; extern void teams_qa_pad(u32 pad); if (qa_sv_p1) teams_qa_pad(NM_PADS + 6u * (u32)port_player[0]); }   // (QA: player 1 in a team match, teams.c)
    { extern int qa_apron; extern void apron_audit_pad(u32 pad, int q); if (qa_apron & 2) for (int q = 0; q < 2; q++) apron_audit_pad(NM_PADS + 6u * (u32)port_player[q], q); }   // (QA apronaudit: the players' legal men whip and run, teams.c)
    if (qa_ringstage & 4) qa_ringstage_pad();   // (QA: slot 0's player walks up to the stage, fights there, whips)
    if (dbg_sfx >= 0) { plat_sound((u32)dbg_sfx); dbg_sfx = -1; }
    if (sfx_pending >= 0) { plat_sound((u32)sfx_pending); sfx_pending = -1; }
    // a challenger stops the match where it is: the match loop's own pause state (no pause menu:
    // nobody paused) holds every wrestler, the clock and the camera
    if (goal == G_VERSUS && leave_fast && goal_wait > 0 && match_running()) { RDS16(NM_MATCH_PAUSED) = 1; banner_paused = 1; }
    poll_keys();
    u16 raw[4], edge[4];
    for (int i = 0; i < 4; i++) {
        u32 p = NM_PADS + 6u * (u32)i;
        raw[i] = RD16(p);
        edge[i] = (u16)(raw[i] & ~pad_prev[i]);
        pad_latch[i] |= edge[i];
        pad_prev[i] = raw[i];
        if (i < 2) { pad_stick[i][0] = RDS8(p + 2); pad_stick[i][1] = RDS8(p + 3); }
    }
    // (W11: anything newly pressed, on any controller -- the keyboard is controller 1 -- and the menus aren't idle)
    if (edge[0] | edge[1] | edge[2] | edge[3]) { menu_idle_frames = 0; reg_pressed = 1; }
    // the controllers' BACK / SELECT: the player's coin
    for (int i = 0; i < 2; i++) {
        int c = (plat_pad_buttons(i) & 1) != 0;
        // (not while a control is being set in F2: a press then teaches the controller or binds a row, it's no coin --
        //  CONTROLLER SETUP's COIN step, 2026-11-26)
        if (c && !pad_coin_prev[i] && !wiz_player && !bind_on) pad_coin_latch[i] = 1;
        pad_coin_prev[i] = (u8)c;
    }
    // the operator menu holds a match where it is (the match loop's own pause state, no pause menu)
    if (op_open && match_running()) { RDS16(NM_MATCH_PAUSED) = 1; op_paused = 1; }
    // Regular (2026-11-07): the game sees every controller as it is -- its own Start, pause menu and players 1-4 --
    // and none of the arcade's filtering below (paid players only, Start held back, the arcade's rows)
    if (!nm_arcade()) { regular_pads(raw, edge); return; }
    int pass = (phase == PLAY || qa_on) && !op_open && cont_player < 0 && goal == G_NONE;
    u16 ob[4] = { 0, 0, 0, 0 }, oe[4] = { 0, 0, 0, 0 };
    u8 ox[4] = { 0, 0, 0, 0 }, oy[4] = { 0, 0, 0, 0 };
    if (pass) {
        for (int port = 0; port < 2; port++) {
            int pl = port_player[port];
            if (!active[pl]) continue;
            u32 src = NM_PADS + 6u * (u32)pl;
            ob[port] = raw[pl]; oe[port] = edge[pl]; ox[port] = RD8(src + 2); oy[port] = RD8(src + 3);
            held_back[port] &= raw[pl];
            // No pause in the arcade: in a match the game never sees Start (its pause menu). Start
            // is the arcade's there -- a credit's power refill, a continue, a challenger joining.
            if (match_running()) held_back[port] |= (u16)(raw[pl] & BTN_START);
            ob[port] &= (u16)~held_back[port];
            // ARCADE controls: the six buttons -> the game's (arcctl.c)
            if (arc_controls && match_running() && !RDS16(NM_MATCH_PAUSED))
                arcctl_port(port, ob[port], (s8)ox[port], (s8)oy[port], &ob[port], &ox[port], &oy[port]);
        }
    }
    if (pass && in_menus()) {
        s16 scr = RDS16(NM_SCREEN);
        // no backing out past where the arcade put them: the championship list in Story Mode,
        // the Exhibition menu in Versus (Ladder Match's MATCH page goes back to it: route)
        // (... also while the Versus MATCH page is still coming up -- its rows not in yet, it isn't known for
        // Exhibition's: a second B then went on out to the main menu and the page came back empty, 2026-10-28)
        // (ABBREVIATED MENUS off: B goes back the game's own way -- the players came in by the main menu)
        if (short_menus && ((game_mode == GM_STORY && scr == SCR_CHAMPIONSHIP) ||
            (versus_menus() && scr == SCR_EXHIBITION && (exh_is_exhibition() || menus_loading() || !exh_rows_in()))))
            for (int i = 0; i < 4; i++) ob[i] &= (u16)~BTN_B;
        // (one player's Versus: B there takes him back to the championship list, the cursor on its row -- vs_back)
        if (vs_solo() && scr == SCR_EXHIBITION && exh_is_exhibition() && !menus_loading() && exh_rows_in() && (oe[0] & BTN_B)) {
            held_back[0] |= BTN_B;
            RD16(NM_PRESSED) &= (u16)~BTN_B;
            vs_back_pending = 1;
        }
        // Versus's pages after MATCH (PLAYER, ARENA, RULES): B goes back a page -- the tab before, L. (The game's B
        // there leaves the Exhibition menu for the main menu: the arcade put them back on MATCH, which came up with
        // nothing on it -- back, back and pick again made the menu disappear, a play-test report, 2026-10-28.)
        // Inside an ARENA game sub-menu, keep BTN_B untouched so arena_page_pad backs out to the game picker first.
        { extern int arena_page_in_sub(void);
        if (versus_menus() && (scr == SCR_PLAYERS || (scr == SCR_ARENA && !arena_page_in_sub()) || scr == SCR_RULES)) {
            int was = 0;
            for (int i = 0; i < 4; i++) {
                if (ob[i] & BTN_B) ob[i] = (u16)((ob[i] & ~BTN_B) | BTN_L);
                if (oe[i] & BTN_B) was = 1;
            }
            if (was || (RD16(NM_PRESSED) & BTN_B)) RD16(NM_PRESSED) = (u16)((RD16(NM_PRESSED) & ~BTN_B) | BTN_L);
        } }
        // any ARENA page (Versus's, Survival's, the Rumble's ... -- W6, 2026-11-07; Versus's only before): its window of
        // ten rows on the arenas (arena.c)
        if (scr == SCR_ARENA && !menus_loading()) { extern void arena_page_pad(u16* ob, u16* oe, int ports); arena_page_pad(ob, oe, 2); }
        // the Versus PLAYER page with one line-up goes by by itself (players_page): no presses of theirs on it
        if (versus_menus() && scr == SCR_PLAYERS && players_auto)
            for (int i = 0; i < 4; i++) ob[i] &= (u16)~(BTN_A | BTN_B | BTN_START);
        // Survival's ARENA / RULES pages go by by themselves: no backing out of them
        if (game_mode == GM_STORY && sv_setup && (scr == SCR_ARENA || scr == SCR_RULES))
            for (int i = 0; i < 4; i++) ob[i] &= (u16)~BTN_B;
        // the Survival row of the championship list
        if (game_mode == GM_STORY && scr == SCR_CHAMPIONSHIP && !challenge_on && !menus_loading() &&
            RD8(menu_record(SCR_CHAMPIONSHIP) + 5) == CHAMP_SURV_ROW && RD16(CHAMP_SURV_DEF + 0xA) == LABEL_SURVIVAL &&
            (oe[0] & (BTN_A | BTN_START))) {
            ob[0] &= (u16)~(BTN_A | BTN_START); held_back[0] |= ob_taken(oe[0]);
            sv_open_pending = 1;
        }
        // the Versus row of the championship list: one player's own Versus (vs_open, between frames)
        if (game_mode == GM_STORY && scr == SCR_CHAMPIONSHIP && !challenge_on && !menus_loading() && !list_on && !custom_launch &&
            RD8(menu_record(SCR_CHAMPIONSHIP) + 5) == CHAMP_VERSUS_ROW && champ_versus_on() && (oe[0] & (BTN_A | BTN_START))) {
            ob[0] &= (u16)~(BTN_A | BTN_START); held_back[0] |= ob_taken(oe[0]);
            RD16(NM_PRESSED) &= (u16)~(BTN_A | BTN_START);
            vs_open_pending = 1;
        }
        // a story of ours: its row of the championship list (while its championship's row is taken, no presses)
        if (scr == SCR_CHAMPIONSHIP && custom_launch) for (int i = 0; i < 4; i++) ob[i] = 0;
        if (game_mode == GM_STORY && scr == SCR_CHAMPIONSHIP && !challenge_on && !menus_loading() && !custom_launch &&
            RD8(menu_record(SCR_CHAMPIONSHIP) + 5) == CHAMP_CUSTOM_ROW && custom_row_on() &&
            (oe[0] & (BTN_A | BTN_START))) {
            ob[0] &= (u16)~(BTN_A | BTN_START); held_back[0] |= ob_taken(oe[0]);
            custom_open_pending = 1;
        }
        // (Versus's MATCH page: its Ladder Match, Lumberjack Match and Survivor Series rows are the menu system's -- native_menus.cpp)
        // the stories' list (list_open, on the championship page): the arcade answers its rows and B
        if (game_mode == GM_STORY && scr == SCR_CHAMPIONSHIP && list_on && !menus_loading()) {
            int cur = RD8(menu_record(SCR_CHAMPIONSHIP) + 5);
            if (oe[0] & (BTN_A | BTN_START)) { list_pick_pending = list_top + cur; }
            else if (oe[0] & BTN_B) list_back_pending = 1;
            else if ((oe[0] & BTN_R) && list_top + LIST_ROWS < list_count()) { list_top += LIST_ROWS; RD8(menu_record(SCR_CHAMPIONSHIP) + 5) = 0; list_fade_in(); }
            else if ((oe[0] & BTN_L) && list_top > 0) { list_top -= LIST_ROWS; RD8(menu_record(SCR_CHAMPIONSHIP) + 5) = 0; list_fade_in(); }
            held_back[0] |= (u16)(oe[0] & (BTN_A | BTN_START | BTN_B | BTN_L | BTN_R));
            for (int i = 0; i < 4; i++) ob[i] &= (u16)~(BTN_A | BTN_START | BTN_B | BTN_L | BTN_R | BTN_Z);
            oe[0] &= (u16)~(BTN_A | BTN_START | BTN_B | BTN_L | BTN_R);   // (the championship rows' own answers: not now)
        }
        // the Royal Rumble row of the championship list: the arcade's Rumble (rr_open, between frames)
        if (game_mode == GM_STORY && scr == SCR_CHAMPIONSHIP && !challenge_on && !menus_loading() &&
            RD8(menu_record(SCR_CHAMPIONSHIP) + 5) == CHAMP_FREE_ROW && RD16(CHAMP_FREE_DEF + 0xA) == LABEL_ROYAL_RUMBLE &&
            (oe[0] & (BTN_A | BTN_START))) {
            ob[0] &= (u16)~(BTN_A | BTN_START); held_back[0] |= ob_taken(oe[0]);
            rr_open_pending = 1;
        }
        // single player's Superstar (Story Mode, or the Royal Rumble)
        // (not one player's Versus: nothing of single player's to carry on with after a challenge but its menus)
        if (game_mode == GM_STORY && is_select(scr) && (oe[0] & BTN_A) && !challenge_on && !sp_versus) {
            u16 h = sel_hover();
            if (h && h < 0x1000) sp_pick = h;
            sp_kind = rr_mode == RR_SELECT ? SP_RUMBLE : (sp_kind == SP_SURVIVAL && sv_setup) ? SP_SURVIVAL : SP_STORY;
            sv_setup = 0;
            if (sp_kind == SP_STORY) sp_belt = RD8(menu_record(SCR_CHAMPIONSHIP) + 5);
        }
        // the Rumble's select: no backing out (there's nothing behind it but the list)
        if (game_mode == GM_STORY && is_select(scr) && rr_mode == RR_SELECT)
            for (int i = 0; i < 4; i++) ob[i] &= (u16)~BTN_B;
        // Versus PLAYER page: the option confirmed is the one on the row (see players_page)
        if (scr == SCR_PLAYERS && ((oe[0] | oe[1]) & (BTN_A | BTN_START))) players_restore();
    }
    pads_out(ob, ox, oy);
}

// The end of the controller read, both modes (moved out of arcade_pad_hook as it was, 2026-11-07): the presses the
// mod makes for the game's controller 1 (a test's, dbg_inject; the arcade's or a QA driver's answer to a page,
// inject_press) joined to what controller 1 has, the controllers written back as the game will read them, and the
// entrances' full-screen video skipped when FULL SCREEN TITANTRONS is off (the wrestler walks out to his music).
static void pads_out(u16* ob, u8* ox, u8* oy) {
    if (dbg_inject_frames > 0) { if (dbg_inject_frames == 4) RD16(NM_PRESSED) |= (u16)dbg_inject; dbg_inject_frames--; ob[0] |= (u16)dbg_inject; }
    // the arcade's answer to a page (single-player Royal Rumble set-up): one press, controller 1
    if (inject_frames > 0) { if (inject_frames == 3) RD16(NM_PRESSED) |= inject_bits; inject_frames--; ob[0] |= inject_bits; }
    for (int i = 0; i < 4; i++) {
        u32 p = NM_PADS + 6u * (u32)i;
        RD16(p) = ob[i]; RD8(p + 2) = ox[i]; RD8(p + 3) = oy[i];
    }
    // entrances: with Titantron videos off, skip the full-screen video (the wrestler walks out to
    // their music)
    // (2026-11-18, valetfix: since then the game skips the video step itself -- the entrance's step picker's test of it,
    //  the exe's since wwe13crowd step 11: src/main/native/native_entrance.cpp -- and the stage step that follows is set
    //  up by the game's own code. This is left for a video step reached with the option on
    //  and turned off while it plays: the step is written over, as before -- its walk paths are not set up then.)
    if (!titantron && RDS32(NM_MODE) == 0 && RDS16(NM_SCREEN) == SCR_MATCH) {
        s32 st = RDS32(NM_ENTRANCE_STEP);
        if (st == 4 || st == 10) {
            // (the step skipped is where the game picks the entering Superstar's video: picked here for
            // the arena's Titantron -- func_8000BBD0(id, costume), the entrant 0x80133B94's)
            s32 who = RDS32(0x80133B94u);
            if (who >= 0 && who < 4) tron_video_picked((s32)entrance_video(RD32(SIXA_800A4038 + 4u * (u32)who), RD32(SIXA_800A8958 + 4u * (u32)who)));
            RDS32(NM_ENTRANCE_STEP) = st + 1;
        }
    }
}

// Regular mode's controllers (2026-11-07): the game reads all four as they are -- no paying players, its own Start
// (and so its pause menu), the keyboard as controller 1 (the exe's default profile: Return is Start). The mod still
// has: F2 open takes every controller from the game (the menu is driven with them, nothing reaches the match or
// the menus underneath); ARCADE controls (F2 CONTROL MODE) turn controllers 1 and 2's six buttons into the game's
// in a match, as in Arcade; and the presses the mod makes for controller 1 (QA, pads_out).
// Also, on the championship list (W5): A / Start on the Custom Story row opens the stories' list instead of the row's
// own action (the GBC link-up's), and while the list is up its rows, B and L / R are the mod's -- as in Arcade; the
// buttons taken are kept from the game until let go (reg_held: a held A would otherwise reach the game as a new press
// the frame after). And any ARENA page (W6): its window past ten rows (arena.c).
static u16 reg_held[4];
static void regular_pads(const u16* raw, const u16* edge) {
    u16 ob[4], oe[4]; u8 ox[4], oy[4];
    for (int i = 0; i < 4; i++) {
        u32 p = NM_PADS + 6u * (u32)i;
        ob[i] = raw[i]; oe[i] = edge[i]; ox[i] = RD8(p + 2); oy[i] = RD8(p + 3);
        reg_held[i] &= raw[i];
        if (op_open) { ob[i] = 0; oe[i] = 0; ox[i] = 0; oy[i] = 0; }
    }
    if (!op_open && in_menus() && !menus_loading()) {
        s16 scr = RDS16(NM_SCREEN);
        u32 champ = menu_record(SCR_CHAMPIONSHIP);
        u16 any = (u16)(oe[0] | oe[1] | oe[2] | oe[3]);
        if (scr == SCR_CHAMPIONSHIP && custom_launch) for (int i = 0; i < 4; i++) ob[i] = 0;
        else if (scr == SCR_CHAMPIONSHIP && list_on) {
            int cur = RD8(champ + 5);
            if (any & (BTN_A | BTN_START)) list_pick_pending = list_top + cur;
            else if (any & BTN_B) list_back_pending = 1;
            else if ((any & BTN_R) && list_top + LIST_ROWS < list_count()) { list_top += LIST_ROWS; RD8(champ + 5) = 0; list_fade_in(); }
            else if ((any & BTN_L) && list_top > 0) { list_top -= LIST_ROWS; RD8(champ + 5) = 0; list_fade_in(); }
            for (int i = 0; i < 4; i++) { reg_held[i] |= (u16)(oe[i] & (BTN_A | BTN_START | BTN_B | BTN_L | BTN_R | BTN_Z)); ob[i] &= (u16)~(BTN_A | BTN_START | BTN_B | BTN_L | BTN_R | BTN_Z); }
            RD16(NM_PRESSED) &= (u16)~(BTN_A | BTN_START | BTN_B | BTN_L | BTN_R);
        } else if (scr == SCR_CHAMPIONSHIP && RD8(champ + 5) == CHAMP_CUSTOM_ROW && custom_row_on() && (any & (BTN_A | BTN_START))) {
            for (int i = 0; i < 4; i++) { reg_held[i] |= (u16)(oe[i] & (BTN_A | BTN_START)); ob[i] &= (u16)~(BTN_A | BTN_START); }
            RD16(NM_PRESSED) &= (u16)~(BTN_A | BTN_START);
            custom_open_pending = 1;
        }
        if (scr == SCR_ARENA) { extern void arena_page_pad(u16* ob, u16* oe, int ports); arena_page_pad(ob, oe, 4); }
        // (Multi Play's Lumberjack Match / Survivor Series rows and their MATCH pages: the menu system's -- native_menus.cpp)
    }
    for (int i = 0; i < 4; i++) ob[i] &= (u16)~reg_held[i];
    if (!op_open && arc_controls && match_running() && !RDS16(NM_MATCH_PAUSED))
        for (int port = 0; port < 2; port++)
            arcctl_port(port, ob[port], (s8)ox[port], (s8)oy[port], &ob[port], &ox[port], &oy[port]);
    pads_out(ob, ox, oy);
}
#endif

// the Superstar entering now's Titantron video (the entrant 0x80133B94's, func_8000BBD0(id, costume)); -1 none --
// tron.c picks it as his music starts (2026-10-27: picked at the entrance's video step, the screen played the one
// before him with the next one's music)
#ifndef ARCADE_TEST
s32 arcade_entrant_video(void) { logic_core_share(); return plat_logic_entrant_video(); }
#else
s32 arcade_entrant_video(void) {
    s32 who = RDS32(0x80133B94u);
    if (who < 0 || who >= 4) return -1;
    return (s32)entrance_video(RD32(SIXA_800A4038 + 4u * (u32)who), RD32(SIXA_800A8958 + 4u * (u32)who));
}
#endif

#ifdef ARCADE_TEST
// ---- title / attract -------------------------------------------------------------------------
// ---- the intro movie: no disclaimer --------------------------------------------------------------
// The intro is a script (ovl_b func_80118390: *0x8016CDB8 the entry playing, 0x1C bytes each, timed
// by the frames since the entry began, (0x8015CCE0 - 0x8015CD10) / 2). Its first entry shows the
// legal page, then crossfades into THQ, JAKKS, Asmik Ace, AKI and the WWF logo by that time. The
// legal page is a 480x240 IA4 picture decompressed into 0x801BB7F0: it is cleared, and the entry's
// time starts just before the THQ logo fades in -- out of black, as the legal page did.
#define NM_INTRO_ENTRY      0x8016CDB8u
#define NM_INTRO_FIRST      0x8013046Cu
#define NM_INTRO_CLOCK      0x8015CCE0u
#define NM_INTRO_START      0x8015CD10u
#define NM_LEGAL_PAGE       0x801BB7F0u
#define LEGAL_PAGE_WORDS    (480u * 240u / 2u / 4u)
#define LEGAL_PAGE_HASH     0xB53E5BCFu
#define INTRO_THQ_FADE      96          // (entry time when the legal page starts fading out)
static int intro_legal_done;
static u32 legal_page_hash(void) {
    u32 h = 0;
    for (u32 i = 0; i < LEGAL_PAGE_WORDS; i += 57) h = h * 31u + RD32(NM_LEGAL_PAGE + i * 4u);
    return h;
}
static void intro_service(void) {
    if (RD32(SIG_INTRO_ADDR) != SIG_INTRO || RD32(NM_INTRO_ENTRY) != NM_INTRO_FIRST ||
        RD32(NM_INTRO_FIRST) != 0x00000000u || RD32(NM_INTRO_FIRST + 4) != 0x01860101u) {
        intro_legal_done = 0;
        return;
    }
    s32 t = (RDS32(NM_INTRO_CLOCK) - RDS32(NM_INTRO_START)) / 2;
    if (t < 0 || t >= INTRO_THQ_FADE) return;
    if (!intro_legal_done) {
        if (legal_page_hash() != LEGAL_PAGE_HASH) return;      // (not decompressed yet)
        for (u32 i = 0; i < LEGAL_PAGE_WORDS; i++) RD32(NM_LEGAL_PAGE + i * 4u) = 0;
        intro_legal_done = 1;
    }
    // a moment of black first: longer at power-on, while the screen comes up
    s32 from = booted ? INTRO_THQ_FADE - 24 : INTRO_THQ_FADE - 56;
    if (t < from) RDS32(NM_INTRO_START) = RDS32(NM_INTRO_CLOCK) - 2 * from;
}

static void patch_demo_table(u16 w0, u16 w1) {
    for (int r = NM_DEMO_SINGLES_FIRST; r < NM_DEMO_SINGLES_END; r++) {
        u32 a = NM_DEMO_TABLE + 10u * (u32)r;
        RD16(a) = w0; RD16(a + 2) = w1; RD16(a + 4) = 0; RD16(a + 6) = 0;
    }
}

static int demo_a, demo_b;
// (2026-11-13, removal) Regular's attract plays the game's own demo table (33 records of four men, The Rock in some): a
// removed man -- his folder deleted, roster.c -- is in none of them; his stand-in (roster.c roster_stand_in, one not already
// in that record) takes his place, his costume kept. Done while the menus are loaded (the table is theirs, loaded again
// from the ROM with them); nobody removed, nothing done.
#define NM_DEMO_RECORDS 33
static void demo_table_removed(void) {
    extern int roster_removed_n(void); extern int roster_id_removed(u32 id); extern u16 roster_stand_in(u32 id, int nth);
    if (roster_removed_n() <= 0 || !title_loaded()) return;
    for (u32 r = 0; r < NM_DEMO_RECORDS; r++) {
        const u32 a = NM_DEMO_TABLE + 10u * r;
        for (u32 k = 0; k < 4; k++) {
            const u16 v = RD16(a + 2u * k), id = v & 0x0FFFu;
            if (!id || !roster_id_removed(id)) continue;
            u16 s = 0;
            for (int nth = 0; nth < 8 && !s; nth++) {
                const u16 c = roster_stand_in(id, nth);
                if (!c) break;
                int there = 0;
                for (u32 j = 0; j < 4; j++) if ((RD16(a + 2u * j) & 0x0FFFu) == c) there = 1;
                if (!there) s = c;
            }
            if (s) RD16(a + 2u * k) = (u16)((v & 0xF000u) | s);
        }
    }
}
static void drive_title(void) {
    if (!nm_arcade()) return;                      // (Arcade only: Regular's attract is the game's own)
    if (!attract_on) return;                       // (ATTRACT off, W9: the title waits -- attract_hold)
    if (!on_title() || phase != ATTRACT || goal != G_NONE) return;
    s32 idle = RDS32(NM_TITLE_IDLE);
    if (idle >= 0 && idle < 20) {
        demo_a = (int)(rng() % ROSTER_N);
        int r = (int)(rng() % (ROSTER_N - 1));
        demo_b = r >= demo_a ? r + 1 : r;
        // (2026-11-13, removal: a removed man -- his folder deleted, roster.c -- is in no demo: the next on the list instead)
        extern int roster_removed_n(void); extern int roster_id_removed(u32 id);
        if (roster_removed_n() > 0)
            for (int t = 0; t < ROSTER_N && (roster_id_removed(roster_id[demo_a]) || roster_id_removed(roster_id[demo_b]) || demo_a == demo_b); t++) {
                if (roster_id_removed(roster_id[demo_a])) demo_a = (demo_a + 1) % ROSTER_N;
                else demo_b = (demo_b + 1) % ROSTER_N;
            }
    }
    patch_demo_table(roster_id[demo_a], roster_id[demo_b]);
    // the game's attract counter alternates: odd the intro movie, even a demo match (always a
    // singles match here); without demos, always the movie
    u8 counter = RD8(NM_ATTRACT_COUNTER);
    if (!(counter & 1)) RD8(NM_ATTRACT_COUNTER) = attract_demos ? (u8)(NM_DEMO_SET_SINGLES * 2) : (u8)(counter | 1);
    if (idle >= 0 && idle < NM_TITLE_IDLE_LIMIT - 300) RDS32(NM_TITLE_IDLE) = NM_TITLE_IDLE_LIMIT - 300;
}
#endif

u32 dbg_demo_venue = 0xFF;   // tests: the attract demo's venue
#ifndef ARCADE_TEST
void arcade_demo_setup_done(void) { logic_core_share(); plat_logic_demo_setup_done(); }
#else
static void qa_demo_setup(void);
void arcade_demo_setup_done(void) {
    if (qa_on == 1) { qa_demo_setup(); return; }
    // (any arena, ours too: arena.c)
    if (phase == ATTRACT) {
        int a = dbg_demo_venue < 0xFF ? (int)dbg_demo_venue : arena_random(rng());   // (firstrun: any arena there is -- arena.c)
        arena_choose(a); RD8(NM_VENUE) = (u8)arena_venue(a);
    }
}
#endif

// ---- attract demo matches: no DEMO label ---------------------------------------------------------
// The match HUD's mode label (REPLAY in a match's replays) is built at the start of a match as a
// small display list (HUD object 0x801556B8: +0x10 its quad, +0x1C the list that draws it); an
// attract demo loads the DEMO picture into it and shows it all along. INSERT COIN says it's a demo:
// the label's list ends before it draws anything.
#define NM_HUD_LABEL       0x801556B8u
#define NM_HUD_TABLE_DEMO  0x80144B70u   // u16[4]: the HUD pictures a demo loads (label: 0x38C)
#ifndef ARCADE_TEST
#else
static void demo_label_off(void) {
    if (!nm_arcade()) return;                      // (Arcade only: Regular's demos say DEMO, as the game's)
    if (RDS32(NM_MODE) != -6 || !(RD32(NM_MATCH_FLAGS) & NM_FLAG_ATTRACT)) return;
    if (RD32(NM_HUD_TABLE_DEMO) != 0x038E038Cu || RD16(NM_MATCH_FRAMES) == 0xFFFF) return;
    u32 quad = RD32(NM_HUD_LABEL + 0x10), list = RD32(NM_HUD_LABEL + 0x1C);
    if (!GAME_PTR(quad) || !GAME_PTR(list)) return;
    // the label's own list: ... G_VTX (its quad) ... G_TRI2 ... G_ENDDL
    if (RD32(list) == 0xDF000000u) return;                              // (done already)
    int found = 0;
    for (int i = 0; i < 8; i++)
        if ((RD32(list + 8u * (u32)i) >> 24) == 0x01 && (RD32(list + 8u * (u32)i + 4) & 0xFFFFFF) == (quad & 0xFFFFFF)) found = 1;
    if (!found) return;
    RD32(list) = 0xDF000000u;
    RD32(list + 4) = 0;
}
#endif

static int quiet_over;                // (declared again below with the operator menu: a GAME OVER with no words)
u32 dbg_menu_idle;                    // tests: games ended so
#ifdef ARCADE_TEST
static void rr_continue(int wait) {
    rr_restore_due = wait > 0 ? wait : 1;
}
// A player has lost when every match slot their controller drives has been eliminated. Who drives
// which slot is taken when the match starts (everyone in).
static void watch_match(void) {
    if (!match_running() || RD16(NM_MATCH_FRAMES) < 10) { match_armed = 0; return; }
    if (!match_armed) {
        int all_in = 1;
        for (int s = 0; s < 4; s++) if (RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)s) >= 0) all_in = 0;
        if (!all_in) return;
        match_armed = 1; match_lost[0] = match_lost[1] = 0;
        // (not the match the challenger stopped: a Rumble's slots fill again as it goes on -- everyone in, armed again --
        // and the Rumble being left counted as the challenge played, player 2 out at once, 2026-10-29)
        if (challenge_on && game_mode == GM_VERSUS && !challenge_old) challenge_played = 1;
        for (int s = 0; s < 4; s++) {
            s32 pad = RDS32(NM_SLOT_PAD + 4u * (u32)s);
            slot_owner[s] = (s8)((pad == 1 || pad == 2) && RD8(NM_SLOT_HUMAN + (u32)s) != 0 ? port_player[pad - 1] : -1);
        }
        return;
    }
    for (int pl = 0; pl < 2; pl++) {
        if (!active[pl] || match_lost[pl]) continue;
        int owns = 0, out = 1;
        for (int s = 0; s < 4; s++) {
            if (slot_owner[s] != pl) continue;
            owns = 1;
            if (RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)s) < 0) out = 0;
        }
        if (owns && out) {
            match_lost[pl] = 1;
            if (challenge_on) { challenge_decided(pl); return; }
            if (rr_cont_on && game_mode == GM_STORY && sp_kind == SP_RUMBLE && rr_mode == RR_LIVE) {   // (W9: RUMBLE CONTINUE; off: a normal loss)
                rr_player_out = 1;
                flight_event(FL_PLAYER_OUT, (u32)pl, (u32)free_play);
                rumble_capture();
                if (free_play) { rr_continue(90); continue; }     // (no countdown: back in after a moment)
            }
            if (!free_play) lost_pending[pl] = 1;
        }
    }
}

// The player's slots still in the match (all of them while held out for a continue are not)
static int power_start_ok(int pl) {
    if (free_play || credits <= 0 || !active[pl] || cont_player == pl || challenger_frames > 0 || goal != G_NONE) return 0;
    if (!match_running() || !match_armed || match_lost[pl] || RD8(NM_MATCH_DONE) || RDS16(NM_MATCH_PAUSED)) return 0;
    for (int s = 0; s < 4; s++)
        if (slot_owner[s] == pl && RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)s) < 0) return 1;
    return 0;
}
static void power_fill(int pl) {
    for (int s = 0; s < 4; s++)
        if (slot_owner[s] == pl && RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)s) < 0) full_power(s);
    dbg_power_fills++;
}

// Arcade (W11, 2026-11-07, the spec: back to the attract loop after a while idle at a menu, cabinet
// behaviour): in a game (PLAY), at a menu -- not in a match or its entrances, not a page loading, not with F2 open, not
// while CONTINUE? or a challenger's banner runs, not while the arcade is taking the game somewhere -- nobody touching
// anything for MENU IDLE seconds (0: never) ends the game quietly, credits kept, as RESET TO TITLE does: back to the
// attract loop.
static void start_game_over(void);
static void menu_idle(int dt) {
    int menus = in_menus() && !menus_loading() && RDS16(NM_SCREEN) != SCR_MATCH;
    if (!menus || menu_idle_secs <= 0 || op_open || cont_player >= 0 || challenger_frames > 0 || goal != G_NONE || challenge_on) {
        menu_idle_frames = 0; return;
    }
    menu_idle_frames += dt;
    if (menu_idle_frames < menu_idle_secs * 60) return;
    menu_idle_frames = 0;
    dbg_menu_idle++;
    challenge_on = challenge_played = 0; challenger = -1; resume_pending = 0;
    sp_kind = SP_NONE; sp_custom = 0; custom_launch = 0;
    rr_player_out = 0; rr_restore_due = 0;
    start_game_over();
    quiet_over = 1;
}
static void start_game_over(void) {
    game_mode = GM_NONE;
    sp_versus = 0; vs_cursor_pending = 0;
    active[0] = active[1] = 0;
    cont_player = -1;
    lost_pending[0] = lost_pending[1] = 0;
    challenger_frames = 0;
    set_goal(G_TITLE, 0);
    set_phase(GAMEOVER);
}

static const char* const credit_words[10] = {
    "CREDITS 0", "CREDIT 1", "CREDITS 2", "CREDITS 3", "CREDITS 4",
    "CREDITS 5", "CREDITS 6", "CREDITS 7", "CREDITS 8", "CREDITS 9",
};
static const char* credits_word(void) { return free_play ? "FREE PLAY" : credit_words[credits < 0 ? 0 : credits > 9 ? 9 : credits]; }
static const char* const number_words[31] = {
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12", "13", "14", "15",
    "16", "17", "18", "19", "20", "21", "22", "23", "24", "25", "26", "27", "28", "29", "30",
};
#endif

// The arcade's words in the game's lettering. On the title they go into the menus' own sprite queue
// (arcade_menu_sprites hands them over just before the menus draw it): the title's frame builds
// more than one picture, and drawing after it doesn't hold still there. Elsewhere they're drawn
// on top of the frame (draw_gtext). (cx: centre; y: top)
#define MAX_SAY 6
typedef struct { const char* s; u32 style; s16 x, y; } Say;
static Say says[MAX_SAY];
static int n_says;
#ifdef ARCADE_TEST
static int says_on_title(void) { return title_loaded() && RDS32(NM_MODE) == 0 && RDS16(NM_SCREEN) == SCR_TITLE; }
static void say_text(const char* s, u32 style, int cx, int y, u32 rgba) {
    if (says_on_title()) {
        if (n_says < MAX_SAY) {
            int h = ((style & GT_BIG) ? 25 : 15) + ((style & GT_GLOW) ? 16 : 0);
            Say* t = &says[n_says++];
            t->s = s; t->style = style; t->x = (s16)cx; t->y = (s16)(y + h / 2 - 5);
        }
        return;
    }
    draw_gtext(s, style, cx, y, rgba);
}

// over the game: the credits, top centre (the match clock is at the bottom). With more than four in
// the ring the top strip has the entrant count and the clock (the six-man HUD): the credits go
// under the top row's centre panel then, or below the CONTINUE? countdown while it runs.
static void draw_credits(int row) {
    (void)row;
    int y = 4;
    if (match_running() && nm_slots() > 4) y = cont_player >= 0 ? 182 : 50;
    say_text(credits_word(), GT_GLOW, 240, y, 0xFFFFFFFFu);
}

static void continue_screen(u16 pr[2], int start[2]) {
    if (cont_player < 0) {
        for (int pl = 0; pl < 2; pl++)
            if (lost_pending[pl]) { lost_pending[pl] = 0; cont_player = pl; cont_frames = 0; break; }
        if (cont_player < 0) return;
    }
    int pl = cont_player;
    int secs = continue_secs - cont_frames / 60;
    if (pr[pl] & (BTN_A | BTN_B)) cont_frames += 20;
    if (start[pl] && pay()) {
        flight_event(FL_CONTINUE, (u32)pl, (u32)rr_player_out);
        cont_player = -1;
        if (rr_player_out && sp_kind == SP_RUMBLE) rr_continue(0);
        return;
    }
    if (secs < 0) {
        active[pl] = 0;
        cont_player = -1;
        if (nobody_playing() && !lost_pending[0] && !lost_pending[1]) start_game_over();
        return;
    }
    // in the game's lettering, over the game
    draw_gtext(pl == 0 ? "PLAYER 1" : "PLAYER 2", GT_GLOW, 240, 52, pl == 0 ? 0xFF5040FFu : 0x60D0FFFFu);
    draw_gtext("CONTINUE?", GT_BIG | GT_GLOW, 240, 70, 0xFFE040FFu);
    draw_gtext(number_words[secs > 30 ? 30 : secs], GT_BIG | GT_GLOW, 240, 104, 0xFFFFFFFFu);
    if (can_start() || coin_lit()) draw_gtext(can_start() ? "PRESS START" : "INSERT COIN", GT_BIG | GT_GLOW, 240, 146, COL_PROMPT);
    draw_credits(28);
}
#endif

// ---- operator menu (F2) -----------------------------------------------------------------------------
// Laid out as the other arcade ports have theirs (Terrordrome's): a page of its own (the game's frame
// replaced, draw_menu_frame), the main list leading to the pages of settings; UP / DOWN choose,
// LEFT / RIGHT (or RETURN) change, ESC goes back; the controllers' d-pad, A and B work too. F2 again,
// or SAVE AND EXIT, keeps the settings; EXIT WITHOUT SAVING puts them back as they were.
enum { MI_VAL, MI_PAGE, MI_ACT, MI_INFO_PAD, MI_BIND };
enum { ACT_SAVE_EXIT, ACT_EXIT, ACT_DEFAULTS, ACT_QUIT, ACT_BACK, ACT_PADSETUP1, ACT_PADSETUP2,
       ACT_QUIT_MATCH, ACT_RESET, ACT_BIND_RESET, ACT_PADSETUP3, ACT_PADSETUP4 };   // (ctrlfix 2026-11-28: P3 / P4 setups)
static int quiet_over;           // GAME OVER from RESET GAME: no "GAME OVER" words
// (2026-11-19: PG_KEYS / PG_PADKEYS / PG_P1KEYS..PG_P4KEYS, every N64 input bindable: the keyboard, the controllers'
//  default, each player's own -- reached from the CONTROLS page, not the main list)
enum { PG_MAIN, PG_GAME, PG_COIN, PG_RUMBLE, PG_WRESTLERS, PG_CONTROLS, PG_TEST, PG_COMM, PG_PICTURE, PG_SOUND,
       PG_KEYS, PG_PADKEYS, PG_P1KEYS, PG_P2KEYS, PG_P3KEYS, PG_P4KEYS, PG_LUMBERJACK, PG_SURVIVOR, PG_COUNT };
enum { VF_PLAIN, VF_SEC, VF_SPEED };   // how a number shows: 10, 10 SEC, +15% / OFF
static int menu_page, menu_sel, menu_top, speed_pct;
static int wiz_player, wiz_step, wiz_sub, wiz_starts, wiz_result;
static int bind_on, bind_dev, bind_row, bind_last, bind_drain, bind_begins, bind_sets;
static int reg_goal;
#define SC_SPACE 44
#define SC_ESC 41
#define SC_BACKSPACE 42
#define SC_DELETE 76
#define BIND_ROWS 19
#define BIND_STICK_UP 14
#define BIND_STICK 19
#define BIND_LIST (BIND_ROWS + 1)
#ifndef ARCADE_TEST
#else
typedef struct { const char* label; u8 type, fmt; int* p; s16 min, max, step; const char* const* names; s16 arg; } MI;
static const char* const off_on[] = { "OFF", "ON" };
static const char* const coin_sound_names[] = { "OFF", "1", "2", "3", "4" };
static const char* const comm_talk_names[] = { "LIGHT", "NORMAL", "HEAVY", "NONSTOP" };
static const char* const pic_window_names[] = { "WINDOW", "FULL SCREEN" };
static const char* const pic_shape_names[] = { "4:3", "16:9", "16:10", "ULTRA WIDE", "3:4", "9:16" };
static const char* const pic_limit_names[] = { "THE SCREEN'S", "NO LIMIT" };
static const char* const pic_crt_names[] = { "OFF", "SCANLINES", "FULL" };
static const char* const control_names[] = { "N64", "6-BUTTON" };
static const char* const mode_names[] = { "REGULAR", "ARCADE" };
static const char* const lj_pick_names[] = { "RANDOM", "SELECT" };
static const char* const lj_variant_names[] = { "ONE ON ONE", "TRIPLE THREAT", "TORNADO TAG" };
static const char* const entrant_cam_names[] = { "ZOOM", "MATCH VIEW" };
static const char* const ring_cam_names[] = { "ALL MEN", "FOLLOW PLAYERS" };
static const char* const start_names[] = { "2 (1 ON 1)", "4" };
static const char* const page_title[PG_COUNT] = { "OPERATOR MENU", "GAME SETTINGS", "COIN / CREDIT SETTINGS",
    "ROYAL RUMBLE", "WRESTLER OPTIONS", "CONTROLS", "INPUT TEST", "COMMENTARY", "PICTURE", "SOUND & FEEL",
    "KEYBOARD MANUAL MAPPING", "DEFAULT MAPPING", "P1 MANUAL BUTTON MAPPING", "P2 MANUAL BUTTON MAPPING",
    "P3 MANUAL BUTTON MAPPING", "P4 MANUAL BUTTON MAPPING", "LUMBERJACK MATCH", "SURVIVOR SERIES" };
static int nav_last, nav_repeat;
static int menu_note_frames;
static const char* menu_note;
#define WIZ_N 18
#define WIZ_SLOTS 22
#define WIZ_STICK 15
#define WIZ_SPECIAL 19
#define WIZ_MOVE 20
#define WIZ_STICK_AXES 8
static int wiz_released, wiz_space_last;
static s8 wiz_ax[4], wiz_ax_ways[4];
static char wiz[WIZ_SLOTS][16] __attribute__((aligned(4)));
static const s8 wiz_n64_at[WIZ_N] = { 0, 1, 2, 3, WIZ_MOVE, WIZ_STICK, 4, 5, 6, 7, 8, 9, 10, 11, 12, WIZ_SPECIAL, 13, 14 };
static const char* const wiz_name[WIZ_SLOTS] = { "UP", "DOWN", "LEFT", "RIGHT", "A", "B", "Z", "L", "R",
    "C-UP", "C-DOWN", "C-LEFT", "C-RIGHT", "START", "COIN",
    "ANALOG STICK", "STICK DOWN", "STICK LEFT", "STICK RIGHT", "SPECIAL", "LEFT STICK", "" };
static const char* const wiz_hint[WIZ_SLOTS] = {
    "THE D-PAD (OR THE JOYSTICK THAT MOVES YOU) UP", "THE D-PAD (OR THE JOYSTICK THAT MOVES YOU) DOWN",
    "THE D-PAD (OR THE JOYSTICK THAT MOVES YOU) LEFT", "THE D-PAD (OR THE JOYSTICK THAT MOVES YOU) RIGHT",
    "THE N64 PAD'S A BUTTON", "THE N64 PAD'S B BUTTON", "THE N64 PAD'S Z TRIGGER", "THE N64 PAD'S L BUTTON",
    "THE N64 PAD'S R BUTTON", "THE N64 PAD'S C-UP BUTTON", "THE N64 PAD'S C-DOWN BUTTON",
    "THE N64 PAD'S C-LEFT BUTTON", "THE N64 PAD'S C-RIGHT BUTTON", "START BUTTON  (JOIN / START GAME)",
    "COIN / SELECT BUTTON  (INSERT CREDIT)",
    "THE N64 STICK (TAUNTS, SPECIALS): MOVE IT ROUND  (OF BUTTONS: PUSH IT UP)",
    "THE STICK'S DOWN", "THE STICK'S LEFT", "THE STICK'S RIGHT",
    "HELD: THE STICK PUSHED THE D-PAD'S WAY  (TAUNTS; SPECIAL LIT: FINISHER)",
    "MOVES YOU TOO, WITH THE D-PAD: MOVE IT ROUND  (NONE: SPACE)", "" };
#define WIZ_ARC_N 12
static const s8 wiz_arc_at[WIZ_ARC_N] = { 0, 1, 2, 3, 5, 4, 10, 8, 11, 12, 13, 14 };
static const char* const wiz_arc_name[WIZ_ARC_N] = { "UP", "DOWN", "LEFT", "RIGHT", "STRIKE", "GRAPPLE", "RUN",
    "DEFEND", "ACTION", "SPECIAL", "START", "COIN" };
static const char* const wiz_arc_hint[WIZ_ARC_N] = {
    "JOYSTICK UP", "JOYSTICK DOWN", "JOYSTICK LEFT", "JOYSTICK RIGHT",
    "PUNCHES AND KICKS", "TIE-UPS AND THROWS", "RUN / CLIMB / SLIDE IN",
    "BLOCK STRIKES, REVERSE GRAPPLES  (WITH ACTION: FOCUS)", "PIN / PICK UP / ROPES / WEAPON  (WITH DEFEND: FOCUS)", "TAUNT  (SPECIAL LIT, IN A GRAPPLE: FINISHER)",
    "START BUTTON  (JOIN / START GAME)", "COIN / SELECT BUTTON  (INSERT CREDIT)" };
static int wiz_logical;
static int wiz_steps(void) { return (arc_controls ? WIZ_ARC_N : WIZ_N) - (wiz_logical ? 1 : 0); }
static int wiz_slot(int step) { return arc_controls ? wiz_arc_at[step] : wiz_n64_at[step]; }
static const char* wiz_step_name(int step) { return arc_controls ? wiz_arc_name[step] : wiz_name[wiz_n64_at[step]]; }
static const char* wiz_step_hint(int step) { return arc_controls ? wiz_arc_hint[step] : wiz_hint[wiz_n64_at[step]]; }
static const char* const bind_label[BIND_ROWS + 1] = { "A", "B", "Z", "L", "R", "START", "C-UP", "C-DOWN", "C-LEFT", "C-RIGHT",
    "D-PAD UP (MOVE)", "D-PAD DOWN (MOVE)", "D-PAD LEFT (MOVE)", "D-PAD RIGHT (MOVE)", "ANALOG STICK UP", "ANALOG STICK DOWN",
    "ANALOG STICK LEFT", "ANALOG STICK RIGHT", "SPECIAL (STICK PUSH)", "ANALOG STICK" };
static const s8 bind_order[BIND_LIST] = { BIND_STICK, 14, 15, 16, 17, 18, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 };
static int bind_pos(int row) { for (int i = 0; i < BIND_LIST; i++) if (bind_order[i] == row) return i; return 0; }
static int bind_del_last;
static int bind_chain;
static int bind_page(int page) { return page >= PG_KEYS && page <= PG_P4KEYS; }
static int bind_page_dev(void) { return menu_page - PG_KEYS; }

static int page_items(int page, MI* a) {
    int n = 0;
#define V(l, ptr, mn, mx, st, nm, f) a[n++] = (MI){ l, MI_VAL, f, ptr, mn, mx, st, nm, 0 }
#define PG(l, pg) a[n++] = (MI){ l, MI_PAGE, 0, 0, 0, 0, 0, 0, pg }
#define ACT(l, id) a[n++] = (MI){ l, MI_ACT, 0, 0, 0, 0, 0, 0, id }
    // (2026-11-07, the two modes: the menu is the same in both, but in Regular the coin-op's own settings and actions
    // are left out -- the credits page, the continue timer, the attract demos' option, the arcade's pace and FAST GET UP
    // (both Arcade-only until their Regular toggles come, the plan's W9), QUIT MATCH and RESET TO TITLE (they route the
    // arcade's way: Regular's are the plan's W8). The GAME MODE row is on top of GAME SETTINGS in both.)
    int arc = nm_arcade();
    switch (page) {
    case PG_MAIN:
        PG("GAME SETTINGS", PG_GAME);
        PG("COMMENTARY", PG_COMM);
        PG("PICTURE", PG_PICTURE);
        PG("SOUND & FEEL", PG_SOUND);
        if (arc) PG("COIN / CREDIT SETTINGS", PG_COIN);
        PG("ROYAL RUMBLE", PG_RUMBLE);
        PG("LUMBERJACK MATCH", PG_LUMBERJACK);      // (New feature (Ultimate No Mercy) -- lumberjack, 2026-11-21: lumberjack.c)
        PG("SURVIVOR SERIES", PG_SURVIVOR);         // (New feature (Ultimate No Mercy) -- survivor, 2026-11-27: teams.c)
        // (2026-11-14, revfix: no WRESTLER OPTIONS page -- the wrestlers are their folders and families.json; its last line,
        //  NO WOMEN / ANNOUNCERS IN RUMBLE, is on the ROYAL RUMBLE page)
        PG("CONTROLS", PG_CONTROLS);
        PG("INPUT TEST", PG_TEST);
        ACT("QUIT MATCH", ACT_QUIT_MATCH);          // (Regular's: W8, regular_route)
        ACT("RESET TO TITLE", ACT_RESET);
        ACT("RESTORE FACTORY SETTINGS", ACT_DEFAULTS);
        ACT("SAVE AND EXIT", ACT_SAVE_EXIT);
        ACT("EXIT WITHOUT SAVING", ACT_EXIT);
        ACT("QUIT GAME", ACT_QUIT);
        return n;
    case PG_GAME:
        V("GAME MODE", &mode_next, MODE_REGULAR, MODE_ARCADE, 1, mode_names, VF_PLAIN);   // (from the next start-up: menu_draw's note)
        // (the CONTINUE TIMER: Arcade's continues; in Regular the Rumble's continue counts down too, when it's on)
        if (arc || rr_cont_on) V("CONTINUE TIMER", &continue_secs, 5, 30, 5, 0, VF_SEC);
        // (W9: these are the running mode's values -- each mode keeps its own)
        V("GAME SPEED", &speed_pct, 0, 30, 5, 0, VF_SPEED);
        V("FAST GET UP", &fast_getup, 0, 1, 1, off_on, VF_PLAIN);
        V("ABBREVIATED MENUS", &short_menus, 0, 1, 1, off_on, VF_PLAIN);
        V("SPLASH SCREENS", &splash_on, 0, 1, 1, off_on, VF_PLAIN);
        V("ATTRACT", &attract_on, 0, 1, 1, off_on, VF_PLAIN);
        if (arc) V("ATTRACT DEMOS", &attract_demos, 0, 1, 1, off_on, VF_PLAIN);
        if (arc) V("MENU IDLE (0: NEVER)", &menu_idle_secs, 0, 300, 30, 0, VF_SEC);   // (W11: idle at a menu -> the attract)
        V("UNLOCK EVERYTHING", &unlock_all, 0, 1, 1, off_on, VF_PLAIN);
        V("FULL ENTRANCES", &full_entrances, 0, 1, 1, off_on, VF_PLAIN);
        V("FULL SCREEN TITANTRONS", &titantron, 0, 1, 1, off_on, VF_PLAIN);
        V("TITANTRON VIDEOS", &tron_screens, 0, 1, 1, off_on, VF_PLAIN);
        V("TITANTRON LIVE CAMERA", &tron_live, 0, 1, 1, off_on, VF_PLAIN);
        V("NO MERCY PLUS THEMES/VIDEOS", &roster_opt[RO_MEDIA], 0, 1, 1, off_on, VF_PLAIN);
        V("CUSTOM STORIES", &custom_story, 0, 1, 1, off_on, VF_PLAIN);
        V("MERGE SAME WRESTLERS", &merge_next, 0, 1, 1, off_on, VF_PLAIN);   // (automerge: from the next start-up: menu_draw's note)
        break;
    case PG_SOUND:
        V("MAIN VOLUME", &host_volume, 0, 100, 5, 0, VF_PLAIN);
        V("RUMBLE STRENGTH", &host_rumble, 0, 100, 5, 0, VF_PLAIN);
        V("STICK DEAD ZONE", &host_deadzone, 0, 30, 1, 0, VF_PLAIN);
        break;
    case PG_PICTURE:
        V("DISPLAY", &pic_window, 0, 1, 1, pic_window_names, VF_PLAIN);
        V("SHAPE", &pic_shape, 0, 5, 1, pic_shape_names, VF_PLAIN);
        V("SMOOTH MOTION", &pic_smooth, 0, 1, 1, off_on, VF_PLAIN);
        V("FRAME RATE", &pic_limit, 0, 1, 1, pic_limit_names, VF_PLAIN);
        V("CRT", &pic_crt, 0, 2, 1, pic_crt_names, VF_PLAIN);
        V("HDR", &pic_hdr, 0, 1, 1, off_on, VF_PLAIN);
        break;
    case PG_COMM:
        V("COMMENTARY (JR & KING)", &comm_on, 0, 1, 1, off_on, VF_PLAIN);
        V("VOLUME", &comm_volume, 0, 100, 10, 0, VF_PLAIN);
        V("AMOUNT", &comm_talk, 0, 3, 1, comm_talk_names, VF_PLAIN);
        V("NEW SPLICED COMMENTARY", &comm_splice, 0, 1, 1, off_on, VF_PLAIN);
        V("JR & KING AT THE TABLE", &ann_on, 0, 1, 1, off_on, VF_PLAIN);
        break;
    case PG_COIN:
        V("FREE PLAY", &free_play, 0, 1, 1, off_on, VF_PLAIN);
        V("COIN SOUND", &coin_sound, 0, COIN_SOUNDS, 1, coin_sound_names, VF_PLAIN);
        break;
    case PG_RUMBLE:
        V("SUPERSTARS IN IT", &rumble_size, 2, 40, 1, 0, VF_PLAIN);
        V("TIME BETWEEN ENTRANTS", &rumble_interval, 10, 120, 5, 0, VF_SEC);
        V("IN THE RING AT ONCE", &rumble_ring, NM_SLOTS_CAP < 4 ? NM_SLOTS_CAP : 4, NM_SLOTS_CAP, 1, 0, VF_PLAIN);
        V("STARTS WITH", &rumble_start4, 0, 1, 1, start_names, VF_PLAIN);   // (W10: a game-menu Rumble: 2 at the bell, or 4)
        V("CPU GOES FOR ELIMINATIONS", &rumble_ai, 0, 1, 1, off_on, VF_PLAIN);
        V("RUMBLE CONTINUE", &rr_cont_on, 0, 1, 1, off_on, VF_PLAIN);                  // (W9: per mode)
        V("OVER THE TOP ONLY (RULES)", &rules_preset_on, 0, 1, 1, off_on, VF_PLAIN);   // (W9: per mode -- the RULES page's preset)
        V("NO WOMEN / ANNOUNCERS", &rumble_no_women, 0, 1, 1, off_on, VF_PLAIN);
        V("ENTRANT CAMERA", &rumble_entrant_cam, 0, 1, 1, entrant_cam_names, VF_PLAIN);   // (rrcam: the exe's native_rrcam.cpp)
        V("RING CAMERA", &rumble_ring_cam, 0, 1, 1, ring_cam_names, VF_PLAIN);            // (rrcam: the same)
        break;
    case PG_WRESTLERS:     // (2026-11-14, revfix: the page is gone from the menu -- see PG("ROYAL RUMBLE") above)
        break;
    case PG_LUMBERJACK:    // (lumberjack: how many stand round the ring -- drawn at random from the Superstar Select's pages)
        V("LUMBERJACKS", &lj_count, 2, NM_SLOTS_CAP - 2, 1, 0, VF_PLAIN);
        V("PICKED", &lj_pick, 0, 1, 1, lj_pick_names, VF_PLAIN);              // (lumberjack2: at random, or on the select)
        V("MATCH", &lj_variant, 0, 2, 1, lj_variant_names, VF_PLAIN);         // (lumberjack2: the Lumberjack Match row's match)
        break;
    case PG_SURVIVOR:      // (survivor: men a side, and how the men past the first two a side are chosen)
        { extern int sv_size, sv_pick, sv_pick_b;
          V("MEN A SIDE", &sv_size, 2, 8, 1, 0, VF_PLAIN);
          V("TEAM 1 PICKED", &sv_pick, 0, 1, 1, lj_pick_names, VF_PLAIN);     // (round 6: each team its own)
          V("TEAM 2 PICKED", &sv_pick_b, 0, 1, 1, lj_pick_names, VF_PLAIN); }
        break;
    case PG_CONTROLS:
        V("CONTROL MODE", &arc_controls, 0, 1, 1, control_names, VF_PLAIN);
        a[n++] = (MI){ "P1 CONTROLLER", MI_INFO_PAD, 0, 0, 0, 0, 0, 0, 0 };
        a[n++] = (MI){ "P2 CONTROLLER", MI_INFO_PAD, 0, 0, 0, 0, 0, 0, 1 };
        // (ctrlfix 2026-11-28 -- a play-test report: BUTTONS & STICK was unclear; the rows are to be Manual Button
        //  Mapping and Mapping Wizard: the rows were "P1 CONTROLLER SETUP" and "P1 CONTROLLER: BUTTONS & STICK")
        ACT("P1 MAPPING WIZARD", ACT_PADSETUP1);
        ACT("P2 MAPPING WIZARD", ACT_PADSETUP2);
        ACT("P3 MAPPING WIZARD", ACT_PADSETUP3);   // (ctrlfix 2026-11-28 -- wizards for players 3 and 4 too)
        ACT("P4 MAPPING WIZARD", ACT_PADSETUP4);
        V("SWAP CONTROLLERS 1/2", &pad_swap, 0, 1, 1, off_on, VF_PLAIN);
        // (the chosen style, shorter and full size: every row at the menu's size)
        PG("KEYBOARD MANUAL MAPPING", PG_KEYS);       // (2026-11-19: every N64 input, both control modes; player 1's keys)
        PG("DEFAULT MAPPING (ALL PLAYERS)", PG_PADKEYS);   // (the base every player starts from: the rows a player hasn't set)
        PG("P1 MANUAL MAPPING", PG_P1KEYS);
        PG("P2 MANUAL MAPPING", PG_P2KEYS);
        PG("P3 MANUAL MAPPING", PG_P3KEYS);
        PG("P4 MANUAL MAPPING", PG_P4KEYS);
        break;
    case PG_KEYS:
    case PG_PADKEYS:
        for (int i = 0; i < BIND_LIST; i++) a[n++] = (MI){ bind_label[bind_order[i]], MI_BIND, 0, 0, 0, 0, 0, 0, bind_order[i] };
        ACT("RESET TO DEFAULTS", ACT_BIND_RESET);
        break;
    case PG_P1KEYS:
    case PG_P2KEYS:
    case PG_P3KEYS:
    case PG_P4KEYS:
        for (int i = 0; i < BIND_LIST; i++) a[n++] = (MI){ bind_label[bind_order[i]], MI_BIND, 0, 0, 0, 0, 0, 0, bind_order[i] };
        ACT("USE THE DEFAULT (ALL ROWS)", ACT_BIND_RESET);
        break;
    case PG_TEST:
        break;
    }
    ACT("BACK", ACT_BACK);
    return n;
#undef V
#undef PG
#undef ACT
}

// navigation: bit 0 up, 1 down, 2 left, 3 right, 4 ok, 5 back
static int menu_nav_raw(void) {
    int n = 0;
    if (plat_key_down(SC_UP)) n |= 1;
    if (plat_key_down(SC_DOWN)) n |= 2;
    if (plat_key_down(SC_LEFT)) n |= 4;
    if (plat_key_down(SC_RIGHT)) n |= 8;
    if (plat_key_down(SC_RETURN)) n |= 16;
    if (plat_key_down(SC_ESC) || plat_key_down(SC_BACKSPACE)) n |= 32;
    for (int pl = 0; pl < 2; pl++) {
        u16 b = pad_prev[pl];
        if ((b & BTN_DU) || pad_stick[pl][1] > 40) n |= 1;
        if ((b & BTN_DD) || pad_stick[pl][1] < -40) n |= 2;
        if ((b & BTN_DL) || pad_stick[pl][0] < -40) n |= 4;
        if ((b & BTN_DR) || pad_stick[pl][0] > 40) n |= 8;
        if (b & (BTN_A | BTN_START)) n |= 16;
        if (b & BTN_B) n |= 32;
    }
    return n;
}
static int menu_nav(void) {
    int n = menu_nav_raw(), e = n & ~nav_last;
    if (n && n == nav_last) {
        if (++nav_repeat > 30 && nav_repeat % 6 == 0) e |= n & 15;    // (the directions repeat when held)
    } else nav_repeat = 0;
    nav_last = n;
    return e;
}

// controller setup ended with nothing to put on the controller (ESC, all skipped, the menu left): the exe told -- it holds
// the game's N64 pads while a setup is on (arcade_pads.cpp arcade_pads_capture_hold); an all-empty layout changes nothing
static void wiz_abandon(void) {
    if (!wiz_player) return;
    for (int k = 0; k < WIZ_SLOTS; k++) wiz[k][0] = 0;
    plat_pad_learn_apply(wiz_player - 1, &wiz[0][0]);
    wiz_player = 0;
}
// a binding's capture or a setup left unfinished (the menu opened or closed): ended, the exe's side too (bind_start's row -1)
static void controls_left(void) {
    wiz_abandon();
    if (bind_on) plat_bind_start(0, -1);
    bind_on = 0; bind_drain = 0; bind_chain = 0;
}

static int op_pause_was;          // (Regular: the match's pause flag as it was when F2 opened -- the game's pause menu)
static void menu_open(void) {
    op_open = 1;
    op_pause_was = match_running() ? RDS16(NM_MATCH_PAUSED) : 0;
    menu_page = PG_MAIN; menu_sel = 0; menu_top = 0;
    controls_left();                    // (a capture or a setup left when the menu closed: not picked up again)
    if (!roster_opt_loaded) roster_opts_load();
    speed_pct = arcade_speed ? speed_boost : 0;
    nav_last = menu_nav_raw();          // (what's held now doesn't count)
}
static void menu_close(void) {
    op_open = 0;
    controls_left();
    // (the match let go: in Arcade, which has no pause menu, always; in Regular, put back as it was -- if the player
    //  had the game's own pause menu up when F2 opened, it is still up, 2026-11-07 -- the plan's risk 6)
    if (op_paused) { RDS16(NM_MATCH_PAUSED) = nm_arcade() ? 0 : (s16)op_pause_was; op_paused = 0; }
}
static void menu_note_show(const char* s) { menu_note = s; menu_note_frames = 120; }

// QUIT MATCH (the operator menu, 2026-10-28 evening, request): a match on, or its entrances, not ending already and
// nothing else routing the game -- left the way a challenger leaves one (route(): the entrance skipped, the match
// ended the game's own way, the menus: the championship list, or Versus's Exhibition menu)
static int reg_goal;                     // (Regular, W8: 1 the match left, the game's own way back; 2 the title; 3 a story's match
                                         //  left for Single Play, the story let go -- not a loss, no retry; 4 the title, watched)
static int match_quittable(void) {
    if (!nm_arcade()) {                  // (Regular: any match on, or its entrances, the mod not leaving one already)
        if (reg_goal) return 0;
        if (match_running()) return RD8(NM_MATCH_DONE) == 0;
        s32 st = RDS32(NM_SCENE_STEP);
        return !in_menus() && RDS32(NM_MODE) == 0 && RDS16(NM_SCREEN) == SCR_MATCH && st > 0 && st < 30;
    }
    if (phase != PLAY || goal != G_NONE) return 0;
    if (match_running()) return RD8(NM_MATCH_DONE) == 0;
    s32 step = RDS32(NM_SCENE_STEP);
    return !in_menus() && RDS32(NM_MODE) == 0 && RDS16(NM_SCREEN) == SCR_MATCH && step > 0 && step < 30;
}
static void menu_action(int act) {
    switch (act) {
    case ACT_QUIT_MATCH:
        if (!nm_arcade()) {             // (Regular, W8: the match's own exit; the menus open where the game itself goes)
            if (!match_quittable()) { menu_note_show("NO MATCH TO QUIT"); break; }
            save_settings();
            op_pause_was = 0;           // (the match let go unpaused: a quit asked while paused is dropped as it ends)
            menu_close();
            // (a story's match -- the game's Story Mode, context 8, or a story of ours: the game's own way back goes through
            //  the results and the chapter card, where it's a lost match and a retry; QUIT MATCH leaves the story instead:
            //  Single Play's page, the story of ours let go there -- phase 2 run 190019 saw the story go on to a retry)
            reg_goal = (RD8(NM_CHAMP_CONTEXT) == CONTEXT_CHAMPIONSHIP || story_active()) ? 3 : 1;
            dbg_op_done++;
            break;
        }
        if (!match_quittable()) {
            if (phase == ATTRACT && RDS32(NM_MODE) == -6) { menu_action(ACT_RESET); break; }   // (a demo: the title)
            menu_note_show("NO MATCH TO QUIT");
            break;
        }
        save_settings();
        menu_close();                   // (the match let go first)
        rr_player_out = 0; rr_restore_due = 0;   // (a Rumble's continue mustn't put him back in a match that's gone)
        set_goal(versus_menus() ? G_VERSUS : G_STORY, 0);   // (one player's Versus: its menus again)
        leave_fast = 1;                 // (after set_goal, which clears it): the entrances skipped, no wait
        dbg_op_done++;
        break;
    case ACT_RESET:                     // RESET TO TITLE: as a cabinet's reset (the credits kept)
        if (!nm_arcade()) {             // (Regular, W8: the menus start over on their title; a match left first)
            save_settings();
            op_pause_was = 0;
            menu_close();
            sp_custom = 0; custom_launch = 0;
            story_stop();               // (a story of ours let go at once -- not left running on under the menus' restart)
            reg_goal = 2; reg_pressed = 0;
            dbg_op_done++;
            break;
        }
        save_settings();
        menu_close();
        challenge_on = challenge_played = 0; challenger = -1; resume_pending = 0;
        sp_kind = SP_NONE; sp_custom = 0; custom_launch = 0;
        rr_player_out = 0; rr_restore_due = 0;
        start_game_over();
        quiet_over = 1;
        dbg_op_done++;
        break;
    case ACT_BACK:
        if (menu_page == PG_MAIN) { menu_action(ACT_EXIT); break; }
        if (bind_page(menu_page)) {     // (the buttons' pages: back to their lines on CONTROLS, from 6 on)
            menu_sel = 8 + menu_page - PG_KEYS;    // (ctrlfix: P3 / P4 MAPPING WIZARD above them)
            menu_page = PG_CONTROLS; menu_top = 0;
            break;
        }
        menu_sel = menu_page - 1;       // (back to the page's line in the main list)
        menu_page = PG_MAIN; menu_top = 0;
        break;
    case ACT_SAVE_EXIT:
        save_settings();
        menu_close();
        break;
    case ACT_EXIT:
        load_settings();                // (the settings as they were)
        roster_opts_load();
        menu_close();
        break;
    case ACT_DEFAULTS:
        factory_settings();
        speed_pct = arcade_speed ? speed_boost : 0;
        menu_note_show("FACTORY SETTINGS: SAVE AND EXIT TO KEEP THEM");
        break;
    case ACT_QUIT:
        save_settings();
        plat_quit();
        break;
    case ACT_BIND_RESET:                // (the buttons' pages: that device's factory bindings, saved at once)
        plat_bind_reset(bind_page_dev());
        menu_note_show(bind_page_dev() >= 2 ? "THE DEFAULT'S BUTTONS, EVERY ROW (SAVED)" : "THE FACTORY BUTTONS (SAVED)");
        break;
    case ACT_PADSETUP1:
    case ACT_PADSETUP2:
    case ACT_PADSETUP3:
    case ACT_PADSETUP4: {
        int pl = act == ACT_PADSETUP1 ? 0 : act == ACT_PADSETUP2 ? 1 : act == ACT_PADSETUP3 ? 2 : 3;
        static const char* const none[4] = { "NO CONTROLLER FOR PLAYER 1", "NO CONTROLLER FOR PLAYER 2",
                                             "NO CONTROLLER FOR PLAYER 3", "NO CONTROLLER FOR PLAYER 4" };
        char nm[4];
        if (!plat_pad_name(pl, nm, sizeof nm)) { menu_note_show(none[pl]); break; }
        for (int k = 0; k < WIZ_SLOTS; k++) wiz[k][0] = 0;
        wiz_player = pl + 1; wiz_step = 0; wiz_released = 0; wiz_space_last = 1; wiz_sub = 0;
        wiz_starts++;
        wiz_logical = plat_pad_learn_start(pl) == 2;   // (2: a controller with a layout -- the exe binds his rows)
        break;
    }
    }
}

// a binding asked for (A / ENTER on a row of the buttons' pages): the exe waits for the next key, or button / stick
static void bind_begin(int dev, int row) {
    bind_chain = 0;
    if (row == BIND_STICK && dev == 0) { bind_chain = 1; row = BIND_STICK_UP; }   // (the keyboard's whole stick: key by key)
    int r = plat_bind_start(dev, row);
    if (r == 1) { bind_on = 1; bind_drain = 0; bind_dev = dev; bind_row = row; bind_begins++; return; }
    menu_note_show(r == 2 ? "THAT CONTROLLER HAS NO LAYOUT: ITS MAPPING WIZARD FIRST"
                          : dev >= 2 ? "NO CONTROLLER FOR THIS PLAYER" : "NO CONTROLLER PLUGGED IN");
}

// controller setup: one control's element (the exe's name for it: "B3", "H0.1", "+A2") into its slot
static void wiz_copy(int at, const char* el) {
    int i = 0;
    for (; el[i] && i < 15; i++) wiz[at][i] = el[i];
    wiz[at][i] = 0;
}
// controller setup, the N64 analog stick's step. The first thing moved says what the stick is: a centred axis ("+A3" / "-A3")
// a stick that moves -- taken once two axes have each gone both ways (moved round: all four), the lower numbered its
// left / right, the higher its up / down (SDL's, and the controllers': x first, y down). Anything else (a button, a hat:
// an encoder's stick of buttons) is its UP, then its DOWN, LEFT and RIGHT are asked for, a press each.
static int wiz_axis_of(const char* el) {   // a centred axis' number, else -1
    if ((el[0] != '+' && el[0] != '-') || el[1] != 'A' || el[2] < '0' || el[2] > '9') return -1;
    int n = el[2] - '0';
    if (el[3] >= '0' && el[3] <= '9') n = n * 10 + el[3] - '0';
    return n;
}
static void wiz_stick_axis(int at, int axis) {
    char* d = wiz[at];
    d[0] = '*'; d[1] = 'A';
    if (axis >= 10) { d[2] = (char)('0' + axis / 10); d[3] = (char)('0' + axis % 10); d[4] = 0; }
    else { d[2] = (char)('0' + axis); d[3] = 0; }
}
// (a stick moved's axis given to the LEFT STICK step already: not the N64 stick's too)
static int wiz_move_axis(int axis) {
    for (int k = WIZ_MOVE; k <= WIZ_MOVE + 1; k++)
        if (wiz[k][0] == '*') {          // ("*A<n>")
            int n = wiz[k][2] - '0';
            if (wiz[k][3] >= '0' && wiz[k][3] <= '9') n = n * 10 + wiz[k][3] - '0';
            if (n == axis) return 1;
        }
    return 0;
}
// at: WIZ_STICK (the N64 stick: a stick moved or one of buttons) or WIZ_MOVE (the left stick: a stick moved only)
static void wiz_stick_take(int at, const char* el) {
    int axis = wiz_axis_of(el);
    if (axis >= 0 && at == WIZ_STICK && wiz_move_axis(axis)) return;
    if (at == WIZ_MOVE && axis < 0) return;
    if (wiz_sub == 0 && axis >= 0) {     // (a stick that moves: no letting go between, it goes round)
        for (int i = 0; i < 4; i++) { wiz_ax[i] = -1; wiz_ax_ways[i] = 0; }
        wiz_sub = WIZ_STICK_AXES;
    }
    if (wiz_sub == WIZ_STICK_AXES) {
        if (axis < 0) return;
        int i = 0;
        while (i < 4 && wiz_ax[i] != axis && wiz_ax[i] >= 0) i++;
        if (i == 4) return;              // (four other axes already: this one is noise)
        wiz_ax[i] = (s8)axis;
        wiz_ax_ways[i] |= (s8)(el[0] == '+' ? 1 : 2);
        int x = -1, y = -1;              // (the first two axes to have gone both ways)
        for (int k = 0; k < 4; k++)
            if (wiz_ax[k] >= 0 && wiz_ax_ways[k] == 3) { if (x < 0) x = wiz_ax[k]; else if (y < 0) y = wiz_ax[k]; }
        if (y < 0) return;
        if (y < x) { int t = x; x = y; y = t; }
        if (at == WIZ_MOVE) { wiz_stick_axis(WIZ_MOVE, x); wiz_stick_axis(WIZ_MOVE + 1, y); }
        else {
            wiz_stick_axis(WIZ_STICK + 2, x);   // (left / right)
            wiz_stick_axis(WIZ_STICK, y);       // (up / down)
            wiz[WIZ_STICK + 1][0] = 0; wiz[WIZ_STICK + 3][0] = 0;
        }
        wiz_sub = 0; wiz_step++; wiz_released = 0;
        return;
    }
    wiz_copy(WIZ_STICK + wiz_sub, el);  // (a stick of buttons: up, down, left, right)
    if (++wiz_sub == 4) { wiz_sub = 0; wiz_step++; }
    wiz_released = 0;
}

// one frame of the menu (the arcade's game logic waits)
static void menu_tick(void) {
    MI a[48];
    int n = page_items(menu_page, a);
    if (menu_note_frames > 0) menu_note_frames--;
    if (bind_on) {                      // (a capture: no navigation till it's done; what's held then doesn't count)
        int r = plat_bind_poll();
        // (3: set and saved, the press that set it still held -- the capture goes on till it's let go, so the menu never reads
        //  that press as its own A / ENTER: the exe's bind_poll, 2026-11-26)
        // (round 2: and the page is drawn again from that moment, its row showing what it is now -- the capture's own page
        //  staying up while the button was still held looked like the binding asked for again)
        if (r == 3) {
            if (!bind_drain && !(bind_chain && bind_row < BIND_STICK_UP + 3)) menu_note_show("SET AND SAVED");
            bind_drain = 1;
            return;
        }
        bind_drain = 0;
        if (r == 1) bind_sets++;
        if (r == 1 && bind_chain && bind_row < BIND_STICK_UP + 3 && plat_bind_start(bind_dev, bind_row + 1) == 1) {
            bind_row++;                 // (the keyboard's whole stick: the next way's key)
            return;
        }
        if (r) {
            bind_on = 0; bind_last = r; bind_chain = 0;
            menu_note_show(r == 1 ? "SET AND SAVED" : "NOT CHANGED");
            nav_last = menu_nav_raw();
        }
        return;
    }
    if (wiz_player) {
        int pl = wiz_player - 1;
        char el[16];
        int held = plat_pad_learn_read(pl, el, sizeof el), space = plat_key_down(SC_SPACE);
        if (plat_key_down(SC_ESC)) { wiz_abandon(); wiz_result = 4; nav_last = menu_nav_raw(); return; }
        if (!wiz_released) { wiz_released = !held && !space; wiz_space_last = space; return; }
        if (wiz_step >= wiz_steps()) {  // (every control asked for, the last one's press let go: only now the layout)
            int any = 0;
            for (int k = 0; k < WIZ_SLOTS; k++) if (wiz[k][0]) any = 1;
            if (any) {
                wiz_result = plat_pad_learn_apply(pl, &wiz[0][0]) ? 1 : 2;
                menu_note_show(wiz_result == 1 ? "CONTROLLER SET UP" : "THE CONTROLLER DIDN'T TAKE IT");
            } else { wiz_abandon(); wiz_result = 3; menu_note_show("NOTHING PRESSED: THE CONTROLLER IS AS IT WAS"); }
            wiz_player = 0;
            nav_last = menu_nav_raw();
            return;
        }
        int at = wiz_slot(wiz_step);
        if (space && !wiz_space_last) { // (SPACE: this one skipped -- the stick's: the whole stick)
            for (int k = at; k <= (at == WIZ_STICK ? WIZ_STICK + 3 : at == WIZ_MOVE ? WIZ_MOVE + 1 : at); k++) wiz[k][0] = 0;
            wiz_step++; wiz_sub = 0; wiz_released = 0;
        } else if (held && el[0]) {
            if (at == WIZ_STICK || at == WIZ_MOVE) wiz_stick_take(at, el);
            else { wiz_copy(at, el); wiz_step++; wiz_released = 0; }
        }
        wiz_space_last = space;
        return;
    }
    int nav = menu_nav();
    if (menu_page == PG_TEST) {
        // every control is being tested: ESC, or 1P and 2P START together, goes back
        int st1 = plat_key_down(SC_1) || (pad_prev[0] & BTN_START), st2 = plat_key_down(SC_2) || (pad_prev[1] & BTN_START);
        if (plat_key_down(SC_ESC) || (st1 && st2)) { if (!(nav_last & 0x80)) menu_action(ACT_BACK); nav_last |= 0x80; }
        return;
    }
    if (menu_sel >= n) menu_sel = n - 1;
    if (nav & 1) menu_sel = (menu_sel + n - 1) % n;
    if (nav & 2) menu_sel = (menu_sel + 1) % n;
    if (nav & 32) { menu_action(ACT_BACK); return; }
    MI* it = &a[menu_sel];
    {   // DELETE: the selected button's binding cleared (the buttons' pages)
        int del = plat_key_down(SC_DELETE);
        if (del && !bind_del_last && it->type == MI_BIND) { plat_bind_clear(bind_page_dev(), it->arg); menu_note_show("CLEARED (SAVED)"); }
        bind_del_last = del;
    }
    if (it->type == MI_BIND && (nav & 16)) { bind_begin(bind_page_dev(), it->arg); return; }
    if (it->type == MI_BIND && it->arg == BIND_STICK && bind_page_dev() >= 1 && (nav & (4 | 8))) {   // (LEFT / RIGHT: which stick)
        if (plat_bind_stick(bind_page_dev(), (nav & 8) ? 1 : 0)) menu_note_show((nav & 8) ? "THE RIGHT STICK (SAVED)" : "THE LEFT STICK (SAVED)");
        return;
    }
    if (it->type == MI_VAL && (nav & (4 | 8 | 16))) {
        int v = *it->p + ((nav & 4) ? -it->step : it->step);
        if (v < it->min) v = (nav & 16) ? it->min : it->max;
        if (v > it->max) v = it->min;
        *it->p = v;
        if (it->p == &speed_pct) { arcade_speed = v > 0; if (v > 0) speed_boost = v; }
        if (it->p == &pad_swap) plat_pad_swap();
        if (it->p == &coin_sound && coin_sound > 0) sfx_pending = coin_sfx[coin_sound];   // heard as it's picked
    } else if (nav & 16) {
        if (it->type == MI_PAGE) { menu_page = it->arg; menu_sel = 0; menu_top = 0; }
        else if (it->type == MI_ACT) menu_action(it->arg);
    }
}

// colours: the 5-bit ones of the other ports' menus
#define MC(r, g, b) ((u32)((r) * 255 / 31) << 24 | (u32)((g) * 255 / 31) << 16 | (u32)((b) * 255 / 31) << 8 | 0xFFu)
static void num_text(char* out, int v, int fmt) {
    if (fmt == VF_SPEED && v <= 0) { out[0] = 'O'; out[1] = 'F'; out[2] = 'F'; out[3] = 0; return; }
    int k = 0;
    if (fmt == VF_SPEED) out[k++] = '+';
    str_num(out + k, v);
    k = str_len(out);
    const char* tail = fmt == VF_SEC ? " SEC" : fmt == VF_SPEED ? "%" : "";
    for (int i = 0; tail[i]; i++) out[k++] = tail[i];
    out[k] = 0;
}
static void str_cat(char* d, const char* s, int max) {
    int k = str_len(d);
    for (int i = 0; s[i] && k < max - 1; i++) d[k++] = s[i];
    d[k] = 0;
}

static void menu_draw_test(void) {
    // (the controls lit when held: the N64 pad's buttons, START and COIN -- slots 0-14 of the controller setup's)
    enum { TEST_N = 15 };
    static const char* const lab[TEST_N] = { "UP", "DOWN", "LEFT", "RIGHT", "A", "B", "Z", "L", "R",
        "C-U", "C-D", "C-L", "C-R", "START", "COIN" };
    static const u16 bit[13] = { BTN_DU, BTN_DD, BTN_DL, BTN_DR, BTN_A, BTN_B, BTN_Z, BTN_L, BTN_R,
        BTN_CU, BTN_CD, BTN_CL, BTN_CR };
    char sz[64];
    for (int pl = 0; pl < 2; pl++) {
        u16 b = pad_prev[pl];
        int st[TEST_N];
        for (int k = 0; k < 13; k++) st[k] = (b & bit[k]) != 0;
        st[0] |= pad_stick[pl][1] > 40; st[1] |= pad_stick[pl][1] < -40;
        st[2] |= pad_stick[pl][0] < -40; st[3] |= pad_stick[pl][0] > 40;
        st[13] = (b & BTN_START) || plat_key_down(pl ? SC_2 : SC_1);
        st[14] = (plat_pad_buttons(pl) & 1) || plat_key_down(pl ? SC_6 : SC_5);
        int y = 70 + pl * 170;
        draw_ptext(pl ? "PLAYER 2" : "PLAYER 1", 40, y, 2, MC(31, 31, 31));
        sz[0] = 0; str_cat(sz, "PAD: ", 64);
        char nm[40];
        plat_pad_name(pl, nm, sizeof nm);
        str_cat(sz, nm, 46);
        draw_ptext(sz, 40, y + 24, 1, MC(20, 20, 20));
        for (int j = 0; j < (arc_controls ? WIZ_ARC_N : TEST_N); j++) {   // (ARCADE controls: the cabinet's names)
            int k = arc_controls ? wiz_arc_at[j] : j;
            const char* l = arc_controls ? wiz_arc_name[j] : lab[k];
            int x = 40 + (j % 8) * 72, yy = y + 46 + (j / 8) * 34;
            draw_fill(x - 4, yy - 6, 66, 28, st[k] ? MC(31, 24, 0) : MC(4, 4, 6));
            int sz2 = str_len(l) > 3 ? 1 : 2;
            int c = st[k] ? 0 : 20;
            draw_ptext(l, x + (58 - ptext_width(l, sz2)) / 2, yy + (sz2 == 1 ? 4 : 0), sz2, MC(c, c, c));
        }
    }
    draw_ptext("KEYBOARD: 5 / 6 COIN   1 / 2 START   F2 OPERATOR MENU", -1, 420, 1, MC(20, 20, 20));
    draw_ptext("ESC OR 1P+2P START: BACK", -1, 450, 2, MC(31, 31, 31));
}

static void menu_draw(void) {
    MI a[48];
    int n = page_items(menu_page, a), rows = 16;
    char val[64];
    draw_fill(0, 0, 640, 480, MC(0, 0, 3));
    // (a binding asked for: what to press -- not once it's set, its press not let go yet: the page then, the row as it is now;
    //  the keyboard's whole stick keeps this page between its four keys)
    if (bind_on && !(bind_drain && !(bind_chain && bind_row < BIND_STICK_UP + 3))) {
        draw_ptext(page_title[PG_KEYS + bind_dev], -1, 30, 2, MC(31, 24, 0));
        if (bind_dev >= 2) draw_ptext("ON THIS PLAYER'S OWN CONTROLLER", -1, 236, 1, MC(24, 28, 31));
        draw_ptext(bind_drain ? "SET AND SAVED: NOW LET GO OF IT" : bind_row == BIND_STICK ? "MOVE THE STICK TO USE AS"
                   : bind_dev ? "PRESS A BUTTON OR MOVE A STICK FOR" : "PRESS A KEY FOR", -1, 130, 2, MC(24, 24, 24));
        draw_ptext(bind_row == BIND_STICK ? "THE N64 ANALOG STICK" : bind_label[bind_row], -1, 172, 3, MC(31, 31, 0));
        if (bind_chain) {
            char sz[32];
            sz[0] = 0; str_cat(sz, "THE STICK'S KEYS: ", 32);
            int k = str_len(sz);
            sz[k++] = (char)('1' + bind_row - BIND_STICK_UP); sz[k] = 0;
            str_cat(sz, " OF 4", 32);
            draw_ptext(sz, -1, 210, 1, MC(24, 28, 31));
        }
        plat_bind_name(bind_dev, bind_row, val, 48);
        draw_ptext("NOW:", -1, 260, 1, MC(20, 20, 20));
        draw_ptext(val, -1, 276, 1, MC(20, 28, 20));
        if (bind_row == BIND_ROWS - 1) draw_ptext("HELD: THE STICK PUSHED THE D-PAD'S WAY (UP WITH NONE)", -1, 310, 1, MC(24, 28, 31));
        if (bind_row == BIND_STICK) draw_ptext("THE LEFT STICK OR THE RIGHT: ITS FOUR WAYS AT ONCE", -1, 310, 1, MC(24, 28, 31));
        draw_ptext("ESC: CANCEL", -1, 440, 2, MC(24, 24, 24));
        return;
    }
    if (bind_page(menu_page)) rows = 14;   // (room for the page's notes under the list)
    if (wiz_player) {
        char sz[64];
        sz[0] = 0; str_cat(sz, "PLAYER ", 64);
        { int k = str_len(sz); sz[k] = (char)('0' + wiz_player); sz[k + 1] = 0; }
        str_cat(sz, " MAPPING WIZARD", 64);
        draw_ptext(sz, -1, 30, 2, MC(31, 24, 0));
        plat_pad_name(wiz_player - 1, val, 45);
        draw_ptext(val, -1, 70, 1, MC(20, 20, 20));
        {   // (where it is: "STEP 6 OF 18")
            char st[24];
            st[0] = 0; str_cat(st, "STEP ", 24);
            int k = str_len(st), v = (wiz_step < wiz_steps() ? wiz_step : wiz_steps() - 1) + 1;
            if (v >= 10) st[k++] = (char)('0' + v / 10);
            st[k++] = (char)('0' + v % 10); st[k] = 0;
            str_cat(st, " OF ", 24);
            k = str_len(st); v = wiz_steps();
            if (v >= 10) st[k++] = (char)('0' + v / 10);
            st[k++] = (char)('0' + v % 10); st[k] = 0;
            draw_ptext(st, -1, 96, 1, MC(24, 28, 31));
        }
        if (wiz_step >= wiz_steps()) draw_ptext("ALL DONE: LET GO TO FINISH", -1, 168, 3, MC(31, 31, 0));
        else {
            const char* nm = wiz_step_name(wiz_step);
            const char* hint = wiz_step_hint(wiz_step);
            int at = wiz_slot(wiz_step), stick = at == WIZ_MOVE || (at == WIZ_STICK && (wiz_sub == 0 || wiz_sub == WIZ_STICK_AXES));
            if (at == WIZ_STICK && wiz_sub >= 1 && wiz_sub <= 3) { nm = wiz_name[WIZ_STICK + wiz_sub]; hint = wiz_hint[WIZ_STICK + wiz_sub]; }
            if ((at == WIZ_STICK || at == WIZ_MOVE) && wiz_sub == WIZ_STICK_AXES) hint = "KEEP GOING ROUND: UP, DOWN, LEFT AND RIGHT";
            draw_ptext(stick ? "MOVE" : "PRESS", -1, 130, 3, MC(24, 24, 24));
            draw_ptext(nm, -1, 168, 5, MC(31, 31, 0));
            draw_ptext(hint, -1, 226, 1, MC(24, 28, 31));
        }
        for (int j = 0; j < wiz_step && j < wiz_steps(); j++) {   // (what's set so far: three columns of six)
            int at = wiz_slot(j);
            sz[0] = 0; str_cat(sz, wiz_step_name(j), 64); str_cat(sz, ":", 64);
            if (at == WIZ_STICK || at == WIZ_MOVE) {   // (a stick: its two axes, or its four buttons)
                int any = 0;
                for (int q = at; q < at + (at == WIZ_MOVE ? 2 : 4); q++)
                    if (wiz[q][0]) { str_cat(sz, " ", 64); str_cat(sz, wiz[q][0] == '*' ? wiz[q] + 1 : wiz[q], 64); any = 1; }
                if (!any) str_cat(sz, " -", 64);
            } else { str_cat(sz, " ", 64); str_cat(sz, wiz[at][0] ? wiz[at] : "-", 64); }
            draw_ptext(sz, 40 + (j / 6) * 195, 270 + (j % 6) * 20, 1, MC(20, 28, 20));
        }
        draw_ptext("SPACE: SKIP THIS ONE   ESC: CANCEL", -1, 440, 2, MC(24, 24, 24));
        return;
    }
    draw_ptext(page_title[menu_page], -1, 14, 3, MC(31, 24, 0));
    draw_fill(40, 44, 560, 2, MC(31, 24, 0));
    if (menu_page == PG_TEST) { menu_draw_test(); return; }
    if (menu_sel < menu_top) menu_top = menu_sel;
    if (menu_sel >= menu_top + rows) menu_top = menu_sel - rows + 1;
    for (int i = menu_top; i < n && i < menu_top + rows; i++) {
        MI* it = &a[i];
        int sel = i == menu_sel, y = 58 + (i - menu_top) * 22, bflags = 0;
        if (sel) draw_fill(24, y - 3, 592, 20, MC(6, 4, 0));
        int g = sel ? 31 : 22;
        val[0] = 0;
        if (it->type == MI_VAL) {
            if (it->names && *it->p >= it->min && *it->p <= it->max) str_cat(val, it->names[*it->p], 64);
            else num_text(val, *it->p, it->fmt);
        } else if (it->type == MI_INFO_PAD) {
            plat_pad_name(it->arg, val, 23);
        } else if (it->type == MI_BIND) {
            bflags = plat_bind_name(bind_page_dev(), it->arg, val, 48);
        }
        int lsize = 2;
        if (it->type == MI_INFO_PAD || it->type == MI_BIND) {   // (a long controller name / two bindings: the value small)
            draw_ptext(it->label, 40, y, 2, MC(g, g, g));
            // (a player's page: his own rows yellow as everywhere, the default's grey)
            if (it->type == MI_BIND && bind_page_dev() >= 2 && !(bflags & 2)) { if (val[0]) draw_ptext(val, 600 - ptext_width(val, 1), y + 4, 1, MC(15, 18, 22)); }
            else if (val[0]) draw_ptext(val, 600 - ptext_width(val, 1), y + 4, 1, MC(31, sel ? 31 : 24, sel ? 10 : 0));
            continue;
        }
        draw_ptext(it->label, 40, y, lsize, MC(g, g, g));
        if (val[0]) draw_ptext(val, 600 - ptext_width(val, 2), y, 2, MC(31, sel ? 31 : 24, sel ? 10 : 0));
    }
    // (2026-11-20: a page longer than the screen says so -- the stick's rows were missed under the 14 shown)
    if (menu_top > 0) draw_ptext("MORE ABOVE", 600 - ptext_width("MORE ABOVE", 1), 48, 1, MC(31, 24, 0));
    if (menu_top + rows < n) draw_ptext("MORE BELOW", 600 - ptext_width("MORE BELOW", 1), 58 + rows * 22 - 2, 1, MC(31, 24, 0));
    // (GAME MODE: latched at start-up -- a change is saved for the next one; said brighter while it differs)
    if (menu_page == PG_RUMBLE)
        draw_ptext("THE GAME'S OWN ROYAL RUMBLE OPENS WITH THESE (A MATCH'S CHANGES STAY ITS OWN)", -1, 388, 1, MC(16, 16, 16));
    if (menu_page == PG_GAME || menu_page == PG_RUMBLE)
        draw_ptext(nm_arcade() ? "THESE ARE ARCADE MODE'S VALUES" : "THESE ARE REGULAR MODE'S VALUES", -1, 404, 1, MC(16, 16, 16));
    if (menu_page == PG_GAME) {
        // (automerge: MERGE SAME WRESTLERS is read at the start-up too -- the same note, brighter while either differs)
        const int mode_changed = mode_next != nm_mode(), merge_changed = merge_running >= 0 && merge_next != merge_running;
        draw_ptext(mode_changed && merge_changed ? "GAME MODE, MERGE SAME WRESTLERS CHANGED: TAKE EFFECT AT THE NEXT START-UP"
                   : mode_changed ? "GAME MODE CHANGED: TAKES EFFECT AT THE NEXT START-UP"
                   : merge_changed ? "MERGE SAME WRESTLERS CHANGED: TAKES EFFECT AT THE NEXT START-UP"
                   : "GAME MODE, MERGE SAME WRESTLERS: TAKE EFFECT AT THE NEXT START-UP", -1, 420, 1,
                   mode_changed || merge_changed ? MC(31, 31, 10) : MC(16, 16, 16));
        // (and what the row does, while it is the one chosen)
        if (menu_sel >= 0 && menu_sel < n && a[menu_sel].p == &merge_next)
            draw_ptext("SAME WRESTLER FROM EACH GAME IN ONE BOX: THE TYPE ARROWS STEP TO HIS VARIANTS", -1, 436, 1, MC(20, 20, 20));
    }
    if (menu_page == PG_CONTROLS) {
        // (below the page's 16 rows -- the last ends at 404 since P3 / P4 MAPPING WIZARD came -- each within the menu's 64
        //  letters; the page's note goes under them, at 446)
        draw_ptext("MAPPING WIZARD: PRESS EACH CONTROL AS ASKED.", -1, 406, 1, MC(16, 16, 16));
        draw_ptext("MANUAL MAPPING: SEE OR CHANGE ANY ONE BY HAND.", -1, 416, 1, MC(16, 16, 16));
        draw_ptext("DEFAULT MAPPING: EVERY PLAYER'S BASE. P1-P4: THEIR OWN CHANGES.", -1, 426, 1, MC(16, 16, 16));
        draw_ptext("KNOWN CONTROLLERS WORK AS THEY ARE (GAMECONTROLLERDB.TXT).", -1, 436, 1, MC(16, 16, 16));
    }
    if (bind_page(menu_page)) {
        draw_ptext(menu_page == PG_KEYS ? "PLAYER 1'S KEYS. SAVED AS SOON AS SET (CONTROLS_N64.JSON)."
                   : menu_page == PG_PADKEYS ? "THE BASE FOR EVERY PLAYER'S PAD. SAVED AS SOON AS SET."
                   : "THIS PLAYER'S PAD. YELLOW: THEIR ROWS, GREY: DEFAULT MAPPING'S.", -1, 380, 1, MC(16, 16, 16));
        draw_ptext("SPECIAL: HELD, THE STICK PUSHED THE D-PAD'S WAY (UP WITH NONE)", -1, 394, 1, MC(16, 16, 16));
        if (arc_controls) draw_ptext("6-BUTTON: THE STICK MOVES YOU; CABINET SPECIAL = C-RIGHT", -1, 408, 1, MC(16, 16, 16));
        if (menu_note_frames > 0 && menu_note) draw_ptext(menu_note, -1, 434, 1, MC(31, 31, 10));
        int whole = menu_sel < n && a[menu_sel].type == MI_BIND && a[menu_sel].arg == BIND_STICK;
        draw_ptext(whole && bind_page_dev() >= 1 ? "LEFT/RIGHT: LEFT OR RIGHT STICK  ENTER: MOVE ONE  ESC: BACK"
                   : whole ? "ENTER: ITS FOUR KEYS IN TURN  DELETE: CLEAR  ESC: BACK"
                   : "UP/DOWN: SELECT  ENTER: SET  DELETE: CLEAR  ESC: BACK", -1, 456, 1, MC(24, 24, 24));
        return;
    }
    if (menu_note_frames > 0 && menu_note) draw_ptext(menu_note, -1, menu_page == PG_CONTROLS ? 446 : 434, 1, MC(31, 31, 10));
    draw_ptext("UP/DOWN: SELECT  LEFT/RIGHT: CHANGE  ESC: BACK", -1, 456, 1, MC(24, 24, 24));
}
#endif

// The chapter card (championship, money, Continue / Save) skipped -- the abbreviated menus' Story shortcut, both modes
// (Arcade's own since 0.2; Regular's with its ABBREVIATED MENUS on, phase 3). While the screen is fully black between
// the superstar select fading out and the card fading in: its Continue, the sequencer step Continue leads to (41), and
// that step's exit as the step makes it after its fade-out (ovl_a func_800EA774): on to the story scene, the card never
// drawn. After a match the card comes up with the engine at phase 7 (0x80097ED6): the money won being counted up
// (func_800EF190, A finishes it), then phase 8 plays the scene after the match (0x80097EE8). Skipped at phase 7, the
// step went to the scene the last one loaded (the one before the match) and back round to the results, for ever: a story
// of ours waits for the count (A, as a player's), then goes on as from any card. (Seen in a story of ours, QA
// 2026-10-28.) Called each frame the card is up; card_confirmed is cleared by the caller off the card.
// (champloss, 2026-11-28: the game's own stories too -- a player lost the WWF title story's first two matches and
// "it just kept repeating the cutscene Chapter 2: Rebellion". A loss on a node with retries left puts the card up at phase
// 6, out of retries at phase 10 (func_800EECE0); the game goes on from there by the player's press (func_800EEFE0: 6 the
// match again -- phase 4, the RULES page --, 10 the game over, front_end_sequence 0x2A). Skipped, the Continue and step 41
// sent the sequencer to the scene the last one loaded instead, with nothing changed, and back to the card at phase 5:
// that scene round and round, the retry and the game over never reached. Those phases wait for the press now, as phase 7
// does for a story of ours; the other phases -- the Continue before a node -- are skipped as before.)
// (storyloop, 2026-11-28, on champloss's finding: phase 6 is the game's Retry? -- Yes / No on the card, UP / DOWN flipping
// text_box_state 0x801066D8, run_story_page_frame -- a decision, the player's: nothing is pressed or confirmed for him
// there, the card is his as in the stock game (Yes: the retry's match; No: front_end_sequence 0x2A, the game over).
// Phases 7 (the money counted) and 10 (the game over) are screens to get past: A, as for a story of ours at 7. And phase
// 11, the end of a won story (finish_story 0x800EEBAC: the card again, the story's money banked; story_result_screen
// on A starts sequence 0x6D, the game's ending): A too -- skipped like a node's Continue, Continue does nothing at 11 and
// step 41 played the scene loaded last and back to the card, round and round, the ending never reached.)
#define CARD_SKIP    0   // the card's Continue taken, the sequencer on to the scene (the Continue before a node)
#define CARD_PRESS_A 1   // A every 20 frames, as a player's: the game's own press handling goes on
#define CARD_PLAYER  2   // nothing: the player's own answer
#ifndef ARCADE_TEST
#else
static int story_card_waits(void) {
    u16 ph = RD16(0x80097ED6u);
    if (story_active()) return ph == 7 ? CARD_PRESS_A : CARD_SKIP;
    if (ph == 6) return CARD_PLAYER;
    return (ph == 7 || ph == 10 || ph == 11) ? CARD_PRESS_A : CARD_SKIP;
}
static void story_card_skip(s16 scr, s32 step) {
    int w = story_card_waits();
    if (!card_confirmed && scr_stable >= 4 && w == CARD_PLAYER) {
        return;
    } else if (!card_confirmed && scr_stable >= 4 && w == CARD_PRESS_A) {
        if (inject_frames == 0 && ++card_tally % 20 == 0) inject_press(BTN_A);
    } else if (!card_confirmed && scr_stable >= 4) {
        dbg_card_next = menu_confirm(scr, 0);
        card_confirmed = 1;
        if (step != 44) RDS32(NM_SCENE_STEP) = 41;   // where Continue takes the sequencer
        RDS32(NM_MODE) = -8;
        RDS16(NM_RETURN_SCREEN) = SCR_STORY_CARD;
        RD32(0x800A9444u) = 0;
        scr_stable = 0;
    }
}
#endif

// ---- the match's pace ---------------------------------------------------------------------------------
// The match loop (func_800D9AB0) reads the controllers, runs one step of the match's logic
// (func_80114514) and draws, once a frame: 30 frames a second at most (the graphics thread waits for
// two retraces a frame). Everything in a match is timed in those steps -- moves, the AI, the clock,
// the Rumble's countdown -- so the game is as fast as its frames. The arcade's pace gives a match
// more steps than frames: every 100 / boost frames the match takes a second step before the frame is
// drawn (+15%: about one frame in seven). The pictures and their pace stay the game's: the logic
// works out the wrestlers' bones itself (func_80012130), and the graphics thread takes the frame's
// matrices as it receives the frame (func_80002730), before the match loop goes on. The music and
// the crowd play at their own pace.
#define NM_MATCH_STATE  0x801591FCu   // s32: func_80114514's state (2: the match is on)
#define NM_MATCH_SCENE  0x80162A7Cu   // bit 1: a scene runs in the match's place (func_8013140C)
#define NM_PAD_STATE    SIXA_8009EDA0   // per controller, 0xC each: +4 held, +6 newly pressed, +8 let go (func_80005818)
int arcade_fast_getup(void) { return fast_getup; }
int arcade_rumble_ai_on(void) { return rumble_ai; }
u32 dbg_match_steps, dbg_match_extra; // tests: the match loop's steps, and the extra ones
static int qa_press_start_ok;
static u32 qa_ps_shown;
#define SPR_PRESS_START 0x1000000Fu
#define NM_SPRITE_FADES 0x8010581Cu
#ifndef ARCADE_TEST
#else
static int step_acc;                  // percent of a step owed
static int step_extra;                // (the extra step is running)
static int match_on(void) {
    s32 m = RDS32(NM_MODE);
    return (m == -2 || m == -6) && RDS32(NM_MATCH_STATE) == 2 && !(RD32(NM_MATCH_SCENE) & 2) &&
           RD8(NM_MATCH_DONE) == 0 && RDS16(NM_MATCH_PAUSED) == 0;
}
void arcade_match_step(void) {
    if (match_on()) { extern void movex_chain_step(void); movex_chain_step(); }   // (after every step, the extra ones too)
    { extern int ms_live; extern void match_slots_step(void); if (ms_live) match_slots_step(); }   // (any32: slots.c)
    { extern void apron_audit_step(void); apron_audit_step(); }   // (QA apronaudit: the apron men and the ropes, teams.c)
    { extern void teams_taunt_measure(void); teams_taunt_measure(); }   // (svfix: the taunts outside the legal pair, the log's "taunts:" lines)
    if (step_extra) return;
    if (!match_on()) { step_acc = 0; return; }
    dbg_match_steps++;
    // (GAME SPEED: the running mode's -- W9: on by default in Arcade, off in Regular)
    if (!arcade_speed) { step_acc = 0; return; }
    step_acc += speed_boost;
    if (step_acc < 100) return;
    step_acc -= 100;
    u16 edges[4][2];
    for (u32 i = 0; i < 4; i++) {
        edges[i][0] = RD16(NM_PAD_STATE + 0xCu * i + 6u); RD16(NM_PAD_STATE + 0xCu * i + 6u) = 0;
        edges[i][1] = RD16(NM_PAD_STATE + 0xCu * i + 8u); RD16(NM_PAD_STATE + 0xCu * i + 8u) = 0;
    }
    step_extra = 1;
    dbg_match_extra++;
    plat_game_call(GF_MATCH_STEP, 0, 0, 0);
    step_extra = 0;
    for (u32 i = 0; i < 4; i++) {
        RD16(NM_PAD_STATE + 0xCu * i + 6u) = edges[i][0];
        RD16(NM_PAD_STATE + 0xCu * i + 8u) = edges[i][1];
    }
}

static u32 page_last;
static int page_frames;
int arcade_story_page(void) {
    if (dbg_passive) return 0;
    if (RDS32(NM_MODE) == 0 && RDS16(NM_SCREEN) == SCR_MATCH) return 0;     // never auto-skip match entrances
    if (nm_arcade()) {
        if (goal == G_VERSUS && leave_fast && goal_wait <= 0) return 1;     // a challenger: on, at once
        if (!short_menus) return 0;                                         // (ABBREVIATED MENUS off: the player's A, W9)
        if (phase != PLAY || game_mode != GM_STORY || cont_player >= 0 || goal != G_NONE) return 0;
    } else if (!short_menus) return 0;             // (Regular: the pages wait for the player unless ABBREVIATED MENUS, W9)
    if (frame_no - page_last > 6) page_frames = 0;
    page_last = frame_no;
    if (++page_frames < 330) return 0;
    page_frames = 0;
    return 1;
}

#define SPR_PRESS_START 0x1000000Fu
#define SPR_CENTER      0x0C00u        // centred on x, y
#define SPR_FADE_SOFT   0x0002u        // fades in and out over about half a second
#define SPR_FADE_NONE   0x0001u
#define NM_SPRITE_FADES 0x8010581Cu    // -> 0x60 x { request*, s16 alpha, u16 flags, s32 requested }

static void sprite_hide(u32 id) {
    u32 t = RD32(NM_SPRITE_FADES);
    if (!GAME_PTR(t)) return;
    for (int i = 0; i < 0x60; i++) {
        u32 e = t + (u32)i * 12u;
        u32 req = RD32(e);
        if (!GAME_PTR(req)) continue;
        if (RD32(req + 8) != id) continue;
        RDS16(e + 4) = 0;     // alpha
        RD32(e + 8) = 0;      // not requested this frame
    }
}

static u32 qa_ps_req, qa_ps_draws, qa_ps_alpha, qa_ps_frame;
static u32 qa_ps_cmin = 0xFFFFFFFFu, qa_ps_cmax;
void arcade_qa_sprite_request(u32 id) { if (qa_modes && (id == 0xF || id == SPR_PRESS_START)) qa_ps_req++; }
void arcade_qa_sprite_draw(u32 req, s32 alpha) {
    if (!qa_modes || !GAME_PTR(req) || RD32(req + 8) != SPR_PRESS_START) return;
    qa_ps_draws++;
    if ((u32)alpha > qa_ps_alpha) qa_ps_alpha = (u32)alpha & 0xFFu;
    u32 c = RD32(0x8014A5ACu);
    if (c < qa_ps_cmin) qa_ps_cmin = c;
    if (c > qa_ps_cmax) qa_ps_cmax = c;
}
static void qa_press_start_second(void) {
    if (!qa_modes) return;
    if (frame_no - qa_ps_frame < 60) return;
    qa_ps_frame = frame_no;
    u32 free_n = 0, pic = 0;
    for (u32 e = 0x80104D30u; e < 0x80104D30u + 128u * 0x10u; e += 0x10u) {
        u32 id = RD32(e);
        if (id == 0xFFFFFFFFu) free_n++;
        else if (id == 0x458Bu) pic = 1u | (RD32(e + 0xC) & 1u) << 1 | (u32)(RD32(e + 4) != 0) << 2 | (RD32(e + 8) > 31u ? 31u : RD32(e + 8)) << 3;
    }
    qa_ps_shown = (free_n & 0xFFu) | pic << 8 | (qa_ps_draws & 0xFFu) << 16 | (qa_ps_cmax & 0xFFu) << 24;
    qa_press_start_ok = 1;
    qa_ps_req = qa_ps_draws = qa_ps_alpha = 0; qa_ps_cmin = 0xFFFFFFFFu; qa_ps_cmax = 0;
}

extern int dbg_passive;
void arcade_menu_sprites(void) {
    if (dbg_passive || !nm_arcade()) return;
    if (!title_loaded() || RDS32(NM_MODE) != 0) return;
    if (phase == ATTRACT && RDS16(NM_SCREEN) == SCR_TITLE) sprite_hide(SPR_PRESS_START);
    if (RDS16(NM_SCREEN) == SCR_TITLE)
        for (int i = 0; i < n_says; i++)
            plat_sprite_request((u32)says[i].s, says[i].x, says[i].y, says[i].style, SPR_CENTER | SPR_FADE_NONE);
}

#define NM_UNLOCKS      0x800BD910u
#define NM_UNLOCK_BYTES 25u
#define SAVE_IMAGE_PTR  0x80062C20u
#define SAVE_UNLOCKS    0x6B67u
static void unlock_everything(void) {
    if (!unlock_all) return;
    for (u32 i = 0; i < NM_UNLOCK_BYTES; i++) RD8(NM_UNLOCKS + i) = 0xFF;
    if (!in_menus()) return;
    u32 img = RD32(SAVE_IMAGE_PTR);
    if (GAME_PTR(img))
        for (u32 i = 0; i < NM_UNLOCK_BYTES; i++) RD8(img + SAVE_UNLOCKS + i) = 0xFF;
}
#endif

// ---- QA scenarios (Development\qa.ps1) ------------------------------------------------------------------
// With the hidden option qa_mode on, the arcade is a test bench: no coins, no attract loop. The title's demo
// match is set up as asked -- qa_w1 / qa_w2 the Superstars (0: anyone), qa_c1 / qa_c2 their costumes,
// qa_arena (1..10; 0: any) -- and made a real match the way the first arcade did it: qa_ctl1 / qa_ctl2 the
// controller on each slot (0: the CPU), the HUD, no time limit. qa_special (bit per slot) fills SPECIAL at
// the bell. After qa_matches matches (0: no end) the game quits. What it's doing goes into QA_STATE every
// frame; the exe writes it out (WCW_QA_STATE).
#define QA_STATE 0x807F3000u   // 'QAST', then the state (u32s); per slot 0x40 bytes from +0x40
enum { QA_TITLE, QA_DEMO, QA_MATCH };
static int qa_stage, qa_done;
#ifdef ARCADE_TEST
static int qa_special_done, qa_last_frames, qa_quit_in, qa_over_frames;
__attribute__((unused)) static int qa_ring(void) {
    int n = (qa_done == 0 && qa_rr_ring_first) ? qa_rr_ring_first : qa_rr_ring;
    return (n >= 4 && n <= NM_SLOTS_CAP) ? n : 0;
}
static u16 qa_a, qa_b;           // this match's Superstars (the first two)
// The demo sets (func_800EF478, by NM_ATTRACT_COUNTER / 2): their records in the demo table (0x80102AE4) and the
// format's men -- 0 tag (0x42), 1 singles, 2 singles 0x11, 3 singles, 4 handicap 0x48, 5 the Rumble (not one of
// these), 6 tag (0x2), 7 triple threat (0x4), 8 handicap (0x8)
static const u8 qa_set_first[9] = { 0, 3, 11, 16, 17, 18, 19, 27, 30 }, qa_set_end[9] = { 3, 11, 16, 17, 18, 19, 27, 30, 33 };
static const u8 qa_set_men[9] = { 4, 2, 2, 2, 3, 0, 4, 3, 3 };
static u16 qa_men[4];            // this match's Superstars, every one of the format's
static u16 qa_pick(int k, u16 other) {
    if (qa_w[k] > 0 && qa_w[k] < 0x1000) return (u16)qa_w[k];
    u16 id;
    do id = roster_id[rng() % ROSTER_N]; while (id == other);
    return id;
}
#endif
// The game's load_rules_preset, func_800E2B44(e, dst) -- e's 12 bytes from 0x800F5E78 + 12e (the title overlay's data) to
// dst, or from e 0x4B on a save slot's rules. The hook's start notes which and where; its return:
//  - a new save's Royal Rumble slot (e 13 into rows that are not the RULES page's: fill_save_with_defaults' own) gets the
//    mod's Rumble defaults (rr_rules_default, above -- rumblemenu 2026-11-25);
//  - a QA match's rules (qa_rules, the scenario's "rules"): the demo puts a preset of its own into the RULES page's rows;
//    when a scenario asked for rules, the scenario's preset goes there in their place (the same table, the same step).
#ifdef LOGIC_HOOKS
#ifdef ARCADE_TEST
static u32 qa_preset_dst;
static s32 rules_preset_e;
void qa_preset_pre(s32 e, u32 dst) {
    qa_preset_dst = dst; rules_preset_e = e;
    { extern void survivor_rules_load_pre(s32 e, u32 dst); survivor_rules_load_pre(e, dst); }   // (svfix: a Survivor Series' own RULES, teams.c)
}
void qa_preset_post(void) {
    { extern void survivor_rules_load_post(void); survivor_rules_load_post(); }
    if (rules_preset_e == RULES_SLOT_RUMBLE && (qa_preset_dst | 0x80000000u) != NM_RULE_ROWS && GAME_PTR(qa_preset_dst)) {
        for (u32 i = 0; i < 12; i++) RD8(qa_preset_dst + i) = rr_rules_default[i];
        dbg_rumble_rules_default++;
        return;
    }
    if (qa_on != 1 || qa_rules <= 0 || (qa_preset_dst | 0x80000000u) != NM_RULE_ROWS) return;
    for (u32 i = 0; i < 12; i++) RD8(NM_RULE_ROWS + i) = RD8(0x800F5E78u + 12u * (u32)qa_rules + i);
}
#endif
// (func_800EF478 QA demo flags moved native: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp)
#ifdef ARCADE_TEST
void qa_hook_demo_flags(void) {
    if (qa_on == 1 && qa_setup_flags) RD32(0x800A957Cu) = qa_setup_flags;
    // (guestref, 2026-11-22: a Guest Referee kind -- 0x80 with 1 single, 4 triple threat, 8 handicap, as the menus' MATCH rows
    //  give it -- needs the match's flags the menus' match start builds from the kind (set_match_flags_from_kind,
    //  func_80135EE8): the demo routine built them already, from its own set's kind. Its format bits are put right here
    //  the way that function makes them for a 0x80 kind -- 0x80000 the referee match, with 0x1400 / 0x8800 / 0x20840 by
    //  the format -- the computer-player bits (0xF) and the demo's own (the top byte) kept. The rules are the same as the
    //  demo set's: the function's rules part treats these kinds alike. QA only: nothing here outside a QA match.)
    if (qa_on == 1 && (qa_setup_flags & 0x80u)) {
        u32 f = RD32(NM_MATCH_FLAGS) & 0xFF00000Fu;
        f |= 0x80000u | ((qa_setup_flags & 1u) ? 0x1400u : (qa_setup_flags & 4u) ? 0x8800u : (qa_setup_flags & 8u) ? 0x20840u : 0u);
        RD32(NM_MATCH_FLAGS) = f;
    }
    // (ringfall, 2026-11-28: a Single or Triple Threat Ladder Match -- the kind 0x40 with 1 / 4, as Multi Play's Ladder Match
    //  gives it -- the same way: set_match_flags_from_kind makes 0x100000 the ladder match, with 0x1000 / 0x8000 by the
    //  format. The tag and handicap ladders are the demo's own sets, 0 and 4. QA only.)
    else if (qa_on == 1 && (qa_setup_flags & 0x40u) && (qa_setup_flags & 5u)) {
        u32 f = RD32(NM_MATCH_FLAGS) & 0xFF00000Fu;
        f |= 0x100000u | ((qa_setup_flags & 1u) ? 0x1000u : 0x8000u);
        RD32(NM_MATCH_FLAGS) = f;
    }
}
#endif
#endif
#ifdef ARCADE_TEST
static void qa_demo_setup(void) {
    // (as logic_v1's: the demo becomes a real match)
    // (guestref, 2026-11-22: every one of the format's slots' computer bit cleared first, not only the first two's -- a
    //  controller on slot 2 or 3 (a guest referee, a triple threat's third) was left the computer's: its bit stayed set)
    u32 flags = RD32(NM_MATCH_FLAGS) & ~(NM_FLAG_DEMO | ((1u << qa_set_men[qa_demo_set]) - 1u) | 3u);
    for (int s = 0; s < qa_set_men[qa_demo_set]; s++) {   // (the format's slots: 2, 3 or 4)
        int c = qa_ctl[s] == 1 || qa_ctl[s] == 2 ? qa_ctl[s] : 0;
        RDS32(NM_SLOT_PAD + 4u * (u32)s) = c;
        if (!c) flags |= 1u << s;
    }
    RD32(NM_MATCH_FLAGS) = flags;
    int qa_ar_n = qa_done >= 1 && qa_arena2 >= 1 ? qa_arena2 : qa_arena;   // (the second match on: qa_arena2's)
    if (qa_ar_n >= 1 && qa_ar_n <= arena_count()) { arena_choose(qa_ar_n - 1); RD8(NM_VENUE) = (u8)arena_venue(qa_ar_n - 1); }
    else { int a = arena_random(rng()); arena_choose(a); RD8(NM_VENUE) = (u8)arena_venue(a); }   // (firstrun: arena.c arena_random)
    // the controllers reach the game as a player's would (the controller hook's pass)
    active[0] = qa_ctl[0] == 1 || qa_ctl[1] == 1 || qa_ctl[2] == 1 || qa_ctl[3] == 1;
    active[1] = qa_ctl[0] == 2 || qa_ctl[1] == 2 || qa_ctl[2] == 2 || qa_ctl[3] == 2;
    port_player[0] = 0; port_player[1] = 1;
    qa_stage = QA_MATCH; qa_special_done = 0;
    // Changed for new features (Ultimate No Mercy) -- any32, 2026-11-18: QA extra wrestlers present in this match
    // (slots.c match_slots_add): the core roster in turn, past the four the demo set has, then again in their second look
    if (qa_extras > 0) {
        u16 ids[NM_SLOTS_CAP]; u8 looks[NM_SLOTS_CAP]; int n = 0;
        for (int k = 0; k < 4 * ROSTER_N && n < qa_extras && n < NM_SLOTS_CAP; k++) {
            u16 id = roster_id[k % ROSTER_N]; int used = 0;
            for (int j = 0; j < 4; j++) if (k < ROSTER_N && j < qa_set_men[qa_demo_set] && qa_men[j] == id) used = 1;
            if (used) continue;
            ids[n] = id; looks[n] = (u8)(k / ROSTER_N); n++;
        }
        extern int match_slots_add(int n, const u16* ids, const u8* looks, int rule, int wait);
        match_slots_add(n, ids, looks, qa_extras_rule, qa_extras_wait * 30);
    }
    // New feature (Ultimate No Mercy) -- lumberjack, 2026-11-21: a QA Lumberjack match (qa_lumberjacks): the one-on-one
    // with its lumberjacks drawn as the menus' would be (lumberjack.c; the records' hook asks again over each build)
    if (qa_lumberjacks > 0) { lumberjack_arm_qa(qa_lumberjacks); lumberjack_on_records(); }
    // New feature (Ultimate No Mercy) -- survivor, 2026-11-26: a QA N-on-N tag match (qa_survivor a side; qa_sv_elim the Survivor
    // Series elimination) -- the QA tag match's four, then the core roster's wrestlers in turn for the men past two a side
    // (team A's, then team B's), as qa_extras draws (teams.c lays them out in slots by side)
    if (qa_survivor >= 2 && (RD32(NM_MATCH_FLAGS) & 0x2000u)) {
        u16 ids[NM_SLOTS_CAP]; u8 looks[NM_SLOTS_CAP]; int n = 0, want = 2 * (qa_survivor - 2);
        // (handblink QA: qa_sv_x1..x4 -- the first men past two by their ids: team A's two, then team B's -- slots 4, 5, 6, 7)
        { static const char* const xk[4] = { "qa_sv_x1", "qa_sv_x2", "qa_sv_x3", "qa_sv_x4" };
          for (int i = 0; i < 4 && n < want; i++) { u32 id = plat_config(xk[i], 0); if (id > 0 && id < 0x1000) { ids[n] = (u16)id; looks[n] = 0; n++; } } }
        for (int k = 0; k < 4 * ROSTER_N && n < want && n < NM_SLOTS_CAP; k++) {
            u16 id = roster_id[k % ROSTER_N]; int used = 0;
            for (int j = 0; j < 4; j++) if (k < ROSTER_N && j < qa_set_men[qa_demo_set] && qa_men[j] == id) used = 1;
            if (used || arcade_not_a_wrestler(id)) continue;
            ids[n] = id; looks[n] = (u8)(k / ROSTER_N); n++;
        }
        extern int teams_arm(int n, int elim, const u16* ids, const u8* looks);
        if (n == want) teams_arm(qa_survivor, qa_sv_elim, ids, looks);
    }
}
#endif
// A wrestler going into a moveset entry (func_800EC698's start, gen/patches.py): a QA scenario's forced move (slot
// qa_fslot - 1's entries qa_ffrom..qa_fto taken as qa_fas -- the rig's test_ec698, in the real game); otherwise the
// entry as it is
// qa_bsuplex (a Royal Rumble): Bret's back suplex from a back grapple, the way the play-test Rumbles broke (2026-10-27),
// over and over, the game's own way. The CPU fights for him. Every few seconds, him and a man in the ring both standing
// (the man dazed if there's one: he can't turn round), he's put right behind that man facing as he faces -- a back
// grapple's place: the two 55 apart, one facing (a front one is 73 apart, face to face; a man faces (sin f, cos f),
// f = facing * 2 pi / 4096) -- and the CPU grabs him itself. Whenever he holds a man from behind (him 80, the man 34 /
// 35, near, facing as he does), the move the CPU picks is his entry 73, the Falling Back Drop (his Revenge animation).
// (Pressing A for him, his controller taken from the CPU and given back, didn't grab: tried, 2026-10-27.)
#define QA_BS_ENTRY 73
#define QA_TABLE_INTACT 0x8016B928u
#define QA_F32(a) (*(volatile float*)(a))
static int qa_bs_held;
static u32 qa_bs_tries, qa_bs_grabs;
#ifdef ARCADE_TEST
static u32 qa_rr_outs;
#endif
static u32 qa_last_entry;
u32 dbg_legdrops;
#ifdef ARCADE_TEST
static int qa_fbad(u32 a) { return (RD32(a) & 0x7F800000u) == 0x7F800000u; }   // (not a number)
static int qa_bs_free(u32 w, int dazed_ok) {
    u32 st = RD32(w + 0x14) & 0xFFFFu;
    if (qa_fbad(w + 0xF4) || qa_fbad(w + 0xFC)) return 0;
    float x = QA_F32(w + 0xF4), z = QA_F32(w + 0xFC);
    int ok = st == 1 || st == 3 || (dazed_ok && (st == 34 || st == 35));
    return ok && x > -205.0f && x < 205.0f && z > -205.0f && z < 205.0f && (x != 0.0f || z != 0.0f);
}
#endif
#ifndef ARCADE_TEST
static u32 logic_rt_share_ptrs[32] __attribute__((aligned(8)));
static u32 logic_rt_scratch[48] __attribute__((aligned(8)));
static int logic_rt_shared;
void logic_rt_share(void) {
    if (logic_rt_shared) return;
    logic_rt_shared = 1;
    extern u32 dbg_place_kept;
    extern float qa_cam[7];
    logic_rt_share_ptrs[0]  = (u32)&rr_mode;
    logic_rt_share_ptrs[1]  = (u32)&qa_area_trace;
    logic_rt_share_ptrs[2]  = (u32)&qa_outfight;
    logic_rt_share_ptrs[3]  = (u32)&qa_of_a;
    logic_rt_share_ptrs[4]  = (u32)&qa_of_b;
    logic_rt_share_ptrs[5]  = (u32)&qa_of_wx;
    logic_rt_share_ptrs[6]  = (u32)&qa_of_stage;
    logic_rt_share_ptrs[7]  = (u32)&qa_void_off;
    logic_rt_share_ptrs[8]  = (u32)&dbg_void_drops;
    logic_rt_share_ptrs[9]  = (u32)&dbg_place_kept;
    logic_rt_share_ptrs[10] = (u32)&qa_table;
    logic_rt_share_ptrs[11] = (u32)&qa_headgrab;
    logic_rt_share_ptrs[12] = (u32)&qa_pspecial;
    logic_rt_share_ptrs[13] = (u32)&qa_ringstage;
    logic_rt_share_ptrs[14] = (u32)&qa_bs;
    logic_rt_share_ptrs[15] = (u32)&qa_fslot;
    logic_rt_share_ptrs[16] = (u32)&qa_ffrom;
    logic_rt_share_ptrs[17] = (u32)&qa_fto;
    logic_rt_share_ptrs[18] = (u32)&qa_fas;
    logic_rt_share_ptrs[19] = (u32)&qa_fcycle;
    logic_rt_share_ptrs[20] = (u32)&qa_fsub;
    logic_rt_share_ptrs[21] = (u32)&qa_forced;
    logic_rt_share_ptrs[22] = (u32)&qa_last_entry;
    logic_rt_share_ptrs[23] = (u32)&dbg_legdrops;
    logic_rt_share_ptrs[24] = (u32)&qa_bs_tries;
    logic_rt_share_ptrs[25] = (u32)&qa_bs_grabs;
    logic_rt_share_ptrs[26] = (u32)&qa_bs_held;
    logic_rt_share_ptrs[27] = (u32)&qa_stage;
    logic_rt_share_ptrs[28] = (u32)port_player;
    logic_rt_share_ptrs[29] = (u32)qa_cam;
    logic_rt_share_ptrs[30] = (u32)logic_rt_scratch;
    logic_rt_share_ptrs[31] = (u32)qa_gr_words;
    plat_logic_rt_share((u32)logic_rt_share_ptrs);
}
static u32 logic_rumble_share_ptrs[73] __attribute__((aligned(8)));
static u8  logic_rumble_scratch[128] __attribute__((aligned(8)));
static int logic_rumble_shared;
void logic_rumble_share(void) {
    if (logic_rumble_shared) return;
    logic_rumble_shared = 1;
    nm_mode();
    logic_rumble_share_ptrs[0]  = (u32)&rng_state;
    logic_rumble_share_ptrs[1]  = (u32)&frame_no;
    logic_rumble_share_ptrs[2]  = (u32)&flight_n;
    logic_rumble_share_ptrs[3]  = (u32)&rr_mode;
    logic_rumble_share_ptrs[4]  = (u32)&rr_called;
    logic_rumble_share_ptrs[5]  = (u32)&rr_due;
    logic_rumble_share_ptrs[6]  = (u32)&rr_last_call;
    logic_rumble_share_ptrs[7]  = (u32)rr_model;
    logic_rumble_share_ptrs[8]  = (u32)&rr_rebuild;
    logic_rumble_share_ptrs[9]  = (u32)rr_rest;
    logic_rumble_share_ptrs[10] = (u32)rr_rest_a;
    logic_rumble_share_ptrs[11] = (u32)rr_rest_b;
    logic_rumble_share_ptrs[12] = (u32)&rr_rest_n;
    logic_rumble_share_ptrs[13] = (u32)&rr_kept;
    logic_rumble_share_ptrs[14] = (u32)&rr_next_cap;
    logic_rumble_share_ptrs[15] = (u32)&rr_num_offset;
    logic_rumble_share_ptrs[16] = (u32)&rr_time0;
    logic_rumble_share_ptrs[17] = (u32)&rr_player_out;
    logic_rumble_share_ptrs[18] = (u32)reg_cont;
    logic_rumble_share_ptrs[19] = (u32)&rr_players_over;
    logic_rumble_share_ptrs[20] = (u32)&rr_reelim_slot;
    logic_rumble_share_ptrs[21] = (u32)&rr_reelim_time;
    logic_rumble_share_ptrs[22] = (u32)&rr_restore_due;
    logic_rumble_share_ptrs[23] = (u32)&rr_walk_in;
    logic_rumble_share_ptrs[24] = (u32)&rr_walk_slot;
    logic_rumble_share_ptrs[25] = (u32)&rr_walk_rule;
    logic_rumble_share_ptrs[26] = (u32)&rr_back_slot;
    logic_rumble_share_ptrs[27] = (u32)&dbg_rr_interval;
    logic_rumble_share_ptrs[28] = (u32)&dbg_back_in;
    logic_rumble_share_ptrs[29] = (u32)&gm_on;
    logic_rumble_share_ptrs[30] = (u32)&gm_live;
    logic_rumble_share_ptrs[31] = (u32)&gm_size;
    logic_rumble_share_ptrs[32] = (u32)&gm_ring;
    logic_rumble_share_ptrs[33] = (u32)&gm_interval;
    logic_rumble_share_ptrs[34] = (u32)&gm_start4;
    logic_rumble_share_ptrs[35] = (u32)&gm_page_index;
    logic_rumble_share_ptrs[36] = (u32)&rumble_size;
    logic_rumble_share_ptrs[37] = (u32)&rumble_interval;
    logic_rumble_share_ptrs[38] = (u32)&rumble_ring;
    logic_rumble_share_ptrs[39] = (u32)&rumble_start4;
    logic_rumble_share_ptrs[40] = (u32)&rumble_no_women;
    logic_rumble_share_ptrs[41] = (u32)&rules_preset_on;
    logic_rumble_share_ptrs[42] = (u32)&rr_cont_on;
    logic_rumble_share_ptrs[43] = (u32)&mode_running;
    logic_rumble_share_ptrs[44] = (u32)active;
    logic_rumble_share_ptrs[45] = (u32)&game_mode;
    logic_rumble_share_ptrs[46] = (u32)&sp_kind;
    logic_rumble_share_ptrs[47] = (u32)&sp_pick;
    logic_rumble_share_ptrs[48] = (u32)&sp_costume;
    logic_rumble_share_ptrs[49] = (u32)match_lost;
    logic_rumble_share_ptrs[50] = (u32)&sp_caught;
    logic_rumble_share_ptrs[51] = (u32)&qa_on;
    logic_rumble_share_ptrs[52] = (u32)&qa_arena;
    logic_rumble_share_ptrs[53] = (u32)&qa_rr_first;
    logic_rumble_share_ptrs[54] = (u32)&qa_rr_folders;
    logic_rumble_share_ptrs[55] = (u32)&qa_rr_ports;
    logic_rumble_share_ptrs[56] = (u32)&qa_rr_ring;
    logic_rumble_share_ptrs[57] = (u32)&qa_rr_ring_first;
    logic_rumble_share_ptrs[58] = (u32)&qa_done;
    logic_rumble_share_ptrs[59] = (u32)roster_pages_tab;
    logic_rumble_share_ptrs[60] = (u32)&roster_pages_n;
    logic_rumble_share_ptrs[61] = (u32)roster_pages_flags;
    logic_rumble_share_ptrs[62] = (u32)roster_id;
    logic_rumble_share_ptrs[63] = (u32)&number_by_one;
    logic_rumble_share_ptrs[64] = (u32)&np_rows_on;
    logic_rumble_share_ptrs[65] = (u32)&np_rows_up;
    logic_rumble_share_ptrs[66] = (u32)np_defs;
    logic_rumble_share_ptrs[67] = (u32)np_cap_tex;
    logic_rumble_share_ptrs[68] = (u32)label_custom_story;
    logic_rumble_share_ptrs[69] = (u32)&dbg_number_setups;
    logic_rumble_share_ptrs[70] = (u32)&dbg_story_tex;
    logic_rumble_share_ptrs[71] = 0u;   // (menu_change is native in native_logic_menus.cpp)
    logic_rumble_share_ptrs[72] = (u32)logic_rumble_scratch;
    plat_logic_rumble_share((u32)logic_rumble_share_ptrs);
}
int qa_table_input(s32 slot, u16* held, u16* pressed) { logic_rt_share(); return plat_logic_qa_table_input(slot, held, pressed); }
s32 qa_move_entry(u32 w, s32 owner, s32 entry) { logic_rt_share(); return plat_logic_qa_move_entry(w, owner, entry); }
#else
static int qa_bs_wait = 300, qa_bs_slot = -1;
static float qa_sin(float a) {   // (radians, |a| <= 2 pi)
    const float pi = 3.14159265f;
    while (a > pi) a -= 2.0f * pi;
    while (a < -pi) a += 2.0f * pi;
    if (a > pi * 0.5f) a = pi - a; else if (a < -pi * 0.5f) a = -pi - a;
    float a2 = a * a;
    return a * (1.0f - a2 / 6.0f * (1.0f - a2 / 20.0f * (1.0f - a2 / 42.0f * (1.0f - a2 / 72.0f))));
}
// slot s holding a man from behind: him 80, a man 34 / 35 within 70, facing within 30 degrees of him
static int qa_bs_back_grapple(int s) {
    u32 w = W(s);
    if ((RD32(w + 0x14) & 0xFFFFu) != 80 || qa_fbad(w + 0xF4) || qa_fbad(w + 0xFC)) return 0;
    for (int v = 0; v < nm_slots(); v++) {
        u32 vw = W(v), vst = RD32(vw + 0x14) & 0xFFFFu;
        if (v == s || (vst != 34 && vst != 35) || qa_fbad(vw + 0xF4) || qa_fbad(vw + 0xFC)) continue;
        float dx = QA_F32(vw + 0xF4) - QA_F32(w + 0xF4), dz = QA_F32(vw + 0xFC) - QA_F32(w + 0xFC);
        s32 df = (RDS32(vw + 0x104) - RDS32(w + 0x104)) & 4095;
        if (dx * dx + dz * dz < 70.0f * 70.0f && (df < 341 || df > 4096 - 341)) return 1;
    }
    return 0;
}
static void qa_bs_frame(int s) {
    u32 w = W(s);
    qa_bs_slot = s;
    int held = qa_bs_back_grapple(s);
    if (held && !qa_bs_held) qa_bs_grabs++;
    qa_bs_held = held;
    if (--qa_bs_wait > 0 || !qa_bs_free(w, 0)) return;
    // (a dazed man first, then anyone standing)
    for (int pass = 0; pass < 2; pass++) for (int v = 0; v < nm_slots(); v++) {
        u32 vw = W(v), vst = RD32(vw + 0x14) & 0xFFFFu;
        if (v == s || RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)v) != -1 || !qa_bs_free(vw, 1)) continue;
        if (pass == 0 && vst != 34 && vst != 35) continue;
        s32 fc = RDS32(vw + 0x104);
        float f = (float)fc * (6.2831853f / 4096.0f), sn = qa_sin(f), cs = qa_sin(f + 1.5707963f);
        float x = QA_F32(vw + 0xF4) - 55.0f * sn, z = QA_F32(vw + 0xFC) - 55.0f * cs;
        // (where he is, and the game's other copies of it -- +0x118 the last frame's, +0x124.. five before that:
        // left as they were he slid there over a few frames)
        QA_F32(w + 0xF4) = x; QA_F32(w + 0xFC) = z;
        QA_F32(w + 0x118) = x; QA_F32(w + 0x120) = z;
        for (u32 k = 0x124; k <= 0x154; k += 12) { QA_F32(w + k) = x; QA_F32(w + k + 8) = z; }
        RDS32(w + 0x104) = fc;
        qa_bs_tries++; qa_bs_wait = 120;
        return;
    }
    qa_bs_wait = 20;
}

// qa_table (QA singles): the play-test announce-table climb (2026-10-30: running up onto the table at its side, by JR and
// King, left him up at its height, walking through every wall, the crowd, the ring). Every 10 s slot 0 (the CPU's), standing,
// is put on the floor beside the table -- at the announcers' depth (z -650) or at its front (z -500), from the right or
// the left in turn -- facing it, and runs at it (C-up, the d-pad toward it) for 45 frames; the CPU's own after.
// Called from the computer player's hook (gameplay.c arcade_rumble_ai): 1 -- held / pressed are his buttons.
// qa_headgrab (QA singles, a play-test report, 2026-10-30: a CPU player only went for a downed man at the head): slot 0 (the
// CPU's) is put at the head of slot 1 when he lies on the mat (states 49 / 50), facing as he does, and grapples (A) -- once
// at a time; with SPECIAL kept full (qa_special 5) the game's pick there is his ground special
// (qa_fsub 4 counts it: "forced" entry 155)
static int qa_headgrab_input(u16* held, u16* pressed) {
    static int t, wait = 120;
    static float px, py, pz; static s32 pf;
    u32 me = W(0), v = W(1);
    u32 st = RD32(me + 0x14) & 0xFFFFu, vst = RD32(v + 0x14) & 0xFFFFu;
    if (t > 0) {
        // (held at the spot a moment -- the computer player's walk, begun before he was put there, carried him off
        // -- then a press of A, standing still)
        t--;
        if ((vst != 49 && vst != 50) || (st != 1 && st != 2 && st != 3)) { t = 0; return 0; }
        QA_F32(me + 0xF4) = px; QA_F32(me + 0xF8) = py; QA_F32(me + 0xFC) = pz;
        QA_F32(me + 0x118) = px; QA_F32(me + 0x11C) = py; QA_F32(me + 0x120) = pz;
        for (u32 b = 0x124; b <= 0x154; b += 12) { QA_F32(me + b) = px; QA_F32(me + b + 4) = py; QA_F32(me + b + 8) = pz; }
        RDS32(me + 0x104) = pf;
        u16 bt = qa_headgrab == 2 ? BTN_B : BTN_A;          // (2: a strike at his head, B)
        if (t == 2 || t == 1) { *held = bt; if (t == 2) *pressed = bt; }
        return 1;
    }
    if (--wait > 0) return 0;
    if ((vst != 49 && vst != 50) || (st != 1 && st != 2 && st != 3)) return 0;
    if (qa_fbad(v + 0xF4) || qa_fbad(v + 0xF8) || qa_fbad(v + 0xFC)) return 0;
    s32 f = RDS32(v + 0x104) & 4095;
    float a = (float)f * (6.2831853f / 4096.0f), sn = qa_sin(a), cs = qa_sin(a + 1.5707963f);
    // (at his head: where a player's own grapples there stood him -- 130 back along the way the man faces, facing
    // as he does; 55 away, on top of him, the A picked him up)
    px = QA_F32(v + 0xF4) - 110.0f * sn; py = QA_F32(v + 0xF8); pz = QA_F32(v + 0xFC) - 110.0f * cs; pf = f;
    t = 24; wait = 150;
    return 0;
}
// qa_pspecial (QA singles; a play-test report, 2026-11-01, playing Bret: he drops the opponent and does the Sharpshooter
// still misaligned): slot 0 is a player's (control pad1), and his controller is pressed as a player's is -- at the
// controller read (arcade_pad_hook, before the arcade's controls and the game see it): with SPECIAL up (qa_special 5)
// and the man near and in front of him, a tap of A (the grab), then his special -- & 3 == 1: the stick pushed (the
// game's own controls), 2: C-right (the arcade's SPECIAL: option controls Arcade), 3: no presses (a CPU's own specials:
// state.csv only). Not near in 6 s: he's put 70 in front of the man, facing him (where a grab puts him; the man to the
// ring's middle first when that's outside the ropes). + 16: a camera of its own on the two, round them every 2 s. + 32:
// the man (slot 1) in DANGER.
// state.csv (qa_state): bs_tries = slot 0's animation file | slot 1's << 16; bs_grabs = slot 0's nearest hand piece to
// the man's nearest bone, x 10 | that bone << 16 | the driver's step << 24; bs_step = slot 0's moveset entry | grabs
// tried << 16; rr_put_out = the roots' distance x 10, rr_kept_out = slot 1's facing - slot 0's - 2048 (0: face to face)
static int qps_step, qps_t = 300, qps_wait, qps_tries;
static void qps_put(u32 w, float x, float y, float z, s32 f) {
    QA_F32(w + 0xF4) = x; QA_F32(w + 0xF8) = y; QA_F32(w + 0xFC) = z;
    QA_F32(w + 0x118) = x; QA_F32(w + 0x11C) = y; QA_F32(w + 0x120) = z;
    for (u32 b = 0x124; b <= 0x154; b += 12) { QA_F32(w + b) = x; QA_F32(w + b + 4) = y; QA_F32(w + b + 8) = z; }
    RDS32(w + 0x104) = f;
}
// qa_ringstage (RAW's ring and stage, the player's own path, at the controller read): bit 4 slot 0's player walks: to the middle of
// the aisle's side, out through the ropes (C-up), runs up the aisle and the ramp to the deck. 8: on the deck, grabs and strikes.
// 16: there, whips too. With 2 (the men put in the aisle every 15 s of match): A, then C-down and up -- the whip up the aisle.
extern int ringstage_front(void);
static void qa_ringstage_pad(void) {
    u16 mf = RD16(NM_MATCH_FRAMES);
    s32 m = RDS32(NM_MODE);
    if ((m != -6 && m != -2) || mf == 0xFFFF || mf < 60 || nm_slots() < 2) return;
    u32 me = W(0), pad = NM_PADS + 6u * (u32)port_player[0];
    float x = *(volatile float*)(me + 0xF4u), y = *(volatile float*)(me + 0xF8u), z = *(volatile float*)(me + 0xFCu);
    u16 b = 0;
    int sx = 0, sy = 0;
    if (qa_ringstage & 2) {
        int t = mf % 900;
        if (t >= 320 && t < 332) b |= BTN_A;
        if (t >= 392 && t < 410) b |= BTN_CD;
        if (t >= 540 && t < 780) b |= BTN_DU | BTN_CD;
    } else if (z < (float)ringstage_front() + 60.0f) {
        b |= BTN_DU;
        if (x > 30.0f) b |= BTN_DL; else if (x < -30.0f) b |= BTN_DR;
        if (y >= 60.0f) { if (z > 175.0f && mf % 90 < 10) b |= BTN_CU; }
        else if (z > 300.0f) b |= BTN_CD;
    } else if (qa_ringstage & 8) {
        int t = mf % 240;
        if (t < 10) b |= BTN_A;
        if (t >= 60 && t < 70) b |= BTN_B;
        if ((qa_ringstage & 16) && t >= 120 && t < 130) b |= BTN_A;
        if ((qa_ringstage & 16) && t >= 180 && t < 195) b |= BTN_CD;
    }
    RD16(pad) |= b;
    if (sx) RD8(pad + 2u) = (u8)(s8)sx;
    if (sy) RD8(pad + 3u) = (u8)(s8)sy;
}
static void qa_pspecial_pad(void) {
    u16 mf = RD16(NM_MATCH_FRAMES);
    if (qa_stage != QA_MATCH || RDS32(NM_MODE) != -6 || mf == 0xFFFF || nm_slots() < 2) return;
    u32 me = W(0), v = W(1), pad = NM_PADS + 6u * (u32)port_player[0];
    if (qa_fbad(me + 0xF4) || qa_fbad(me + 0xFC) || qa_fbad(v + 0xF4) || qa_fbad(v + 0xFC)) return;
    float mx = QA_F32(me + 0xF4), mz = QA_F32(me + 0xFC), vx = QA_F32(v + 0xF4), vz = QA_F32(v + 0xFC);
    if (qa_pspecial & 16) {   // (the camera: on the two, from one of three sides, every 2 s the next)
        extern float qa_cam[7];
        float a = (float)((mf / 120u) % 3u) * 2.0943951f + 0.5f, cx = (mx + vx) * 0.5f, cz = (mz + vz) * 0.5f;
        float y = qa_fbad(v + 0xF8) ? 0.0f : QA_F32(v + 0xF8);
        qa_cam[0] = 1.0f;
        qa_cam[1] = cx + 210.0f * qa_sin(a); qa_cam[2] = y + 150.0f; qa_cam[3] = cz + 210.0f * qa_sin(a + 1.5707963f);
        qa_cam[4] = cx; qa_cam[5] = y + 25.0f; qa_cam[6] = cz;
    }
    // (+ 32: the man kept in DANGER at stamina 0 -- the CPU's Hall in 2026-11-01_104430, where the special first looked
    //  wrong. DANGER as func_8011D05C makes it when spirit runs out: spirit 0, +0xEE | 1, its timer 300)
    if (qa_pspecial & 32) {
        RDS16(v + 0xA2) = 0;
        if (!(RD8(v + 0xE6) & 1)) { RDS16(v + 0xA6) = 0; RDS16(v + 0xA8) = 300; RD8(v + 0xE6) |= 1; }
    }
    if ((qa_pspecial & 64) && mf >= 240) {     // (+ 64: every 2.5 s, him standing free, the stick pushed: up, down, left, right in turn: his four standing taunts. The hands' pose: state.csv bs_grabs)
        static int wait = 60, push, n;
        u32 st0 = RD32(me + 0x14) & 0xFFFFu;
        if (push > 0) { push--; RD16(pad) |= BTN_CR; RD8(pad + 2) = (u8)(s8)(n == 2 ? -80 : n == 3 ? 80 : 0); RD8(pad + 3) = (u8)(s8)(n == 0 ? 80 : n == 1 ? -80 : 0); if (!push) { n = (n + 1) & 3; wait = 150; } }
        else if (wait > 0) wait--;
        else if (st0 <= 3u) push = 8;      // (0: standing idle)
    }
    int mode = qa_pspecial & 3;
    if (mode == 3 || mf < 240) return;
    u32 st = RD32(me + 0x14) & 0xFFFFu, vst = RD32(v + 0x14) & 0xFFFFu;
    u16 b = 0; s8 sy = 0;
    if (qps_t > 0) qps_t--;
    switch (qps_step) {
    case 0: {   // (waiting: both standing, SPECIAL up)
        if (qps_t > 0) break;
        int up = (RD8(NM_TB + 0xEE) & 6u) != 0;
        if ((st != 1 && st != 2 && st != 3) || (vst != 1 && vst != 2 && vst != 3 && vst != 34 && vst != 35) || !up) { qps_wait = 0; break; }
        float dx = vx - mx, dz = vz - mz;
        s32 f = RDS32(me + 0x104) & 4095;
        float a = (float)f * (6.2831853f / 4096.0f);
        float ahead = dx * qa_sin(a) + dz * qa_sin(a + 1.5707963f);   // (along the way he faces)
        if (dx * dx + dz * dz < 85.0f * 85.0f && ahead > 0.0f && ahead * ahead > 0.5f * (dx * dx + dz * dz)) {   // (within 45 degrees)
            qps_step = 1; qps_t = 4; qps_tries++; break;
        }
        if (++qps_wait < 360) break;
        // (put in front of him, facing him: the man to the middle first if that's outside the ropes)
        s32 fv = RDS32(v + 0x104) & 4095;
        float av = (float)fv * (6.2831853f / 4096.0f), sn = qa_sin(av), cs = qa_sin(av + 1.5707963f);
        float y = qa_fbad(v + 0xF8) ? QA_F32(me + 0xF8) : QA_F32(v + 0xF8);
        if (vx + 70.0f * sn < -170.0f || vx + 70.0f * sn > 170.0f || vz + 70.0f * cs < -170.0f || vz + 70.0f * cs > 170.0f) {
            vx = 0.0f; vz = 0.0f; qps_put(v, vx, y, vz, fv);
        }
        qps_put(me, vx + 70.0f * sn, y, vz + 70.0f * cs, (fv + 2048) & 4095);
        qa_forced++; qps_wait = 0; qps_t = 8;   // (a moment there, then the check again)
        break; }
    case 1: b = BTN_A; if (qps_t == 0) { qps_step = 2; qps_t = 45; } break;          // (a tap of A: the grab)
    case 2: if (st == 80 || st == 81) { qps_step = 3; qps_t = 10; }                   // (holding him)
            else if (qps_t == 0) { qps_step = 0; qps_t = 120; } break;
    case 3: if (qps_t == 0) { qps_step = 4; qps_t = 5; } break;
    case 4: if (mode == 2) b = BTN_CR; else sy = 80;                                    // (the special)
            if (qps_t == 0) { qps_step = 0; qps_t = 900; } break;                       // (15 s: the move played out)
    }
    if (b) RD16(pad) |= b;
    if (sy) RD8(pad + 3) = (u8)sy;
}
static void qa_pspecial_state(void) {
    u32 m0 = (u16)RDS16(W(0) + 0x9E), m1 = (u16)RDS16(W(1) + 0x9E);
    RD32(QA_STATE + 0x220) = m0 | m1 << 16;
    // (slot 0's hand pieces -- 9 10 17 18: palm and fingers -- to the man's bones 1-19, their world places, bone + 0x8C)
    u32 b0 = SIXA_80091CC0, b1 = SIXA_80091CC0 + 0x1810u;
    static const u8 hand[4] = { 9, 10, 17, 18 };
    float best = 1e9f; u32 bi = 0;
    for (u32 i = 0; i < 4; i++) {
        u32 h = b0 + hand[i] * 0xDCu;
        if (qa_fbad(h + 0x8C) || qa_fbad(h + 0x90) || qa_fbad(h + 0x94)) continue;
        for (u32 k = 1; k < 20; k++) {
            u32 q = b1 + k * 0xDCu;
            if (qa_fbad(q + 0x8C) || qa_fbad(q + 0x90) || qa_fbad(q + 0x94)) continue;
            float dx = QA_F32(q + 0x8C) - QA_F32(h + 0x8C), dy = QA_F32(q + 0x90) - QA_F32(h + 0x90), dz = QA_F32(q + 0x94) - QA_F32(h + 0x94);
            float d = dx * dx + dy * dy + dz * dz;
            if (d < best) { best = d; bi = k; }
        }
    }
    float d = 0.0f;
    if (best < 1e8f) { d = best; float r = d > 1.0f ? d * 0.5f : 1.0f; for (int i = 0; i < 12; i++) r = 0.5f * (r + d / r); d = r; }
    u32 dh = best < 1e8f ? (u32)(d * 10.0f) : 0xFFFFu;
    RD32(QA_STATE + 0x224) = (dh > 0xFFFFu ? 0xFFFFu : dh) | bi << 16 | (u32)qps_step << 24;
    RD32(QA_STATE + 0x228) = (u16)RDS16(W(0) + 0x300) | (u32)qps_tries << 16;
    if (qa_pspecial & 64) { extern u32 hd_dbg_pose(void); RD32(QA_STATE + 0x224) = hd_dbg_pose(); }
    if (!qa_fbad(W(0) + 0xF4) && !qa_fbad(W(1) + 0xF4) && !qa_fbad(W(0) + 0xFC) && !qa_fbad(W(1) + 0xFC)) {
        float dx = QA_F32(W(1) + 0xF4) - QA_F32(W(0) + 0xF4), dz = QA_F32(W(1) + 0xFC) - QA_F32(W(0) + 0xFC), q = dx * dx + dz * dz, r = q > 1.0f ? q * 0.5f : 1.0f;
        for (int i = 0; i < 12; i++) r = 0.5f * (r + q / r);
        s32 rel = ((RDS32(W(1) + 0x104) - RDS32(W(0) + 0x104) - 2048) & 4095); if (rel > 2048) rel -= 4096;
        RD32(QA_STATE + 0x230) = ((u32)(r * 10.0f) & 0xFFFFu) | (u32)(u16)(s16)rel << 16;
    }
}
#define QA_TABLE_INTACT 0x8016B928u   // u8: a match's breakable objects still whole (bit 4 the announce table; 0x7F at its start)
int qa_table_input(s32 slot, u16* held, u16* pressed) {
    static int t, k;
    if (qa_headgrab && slot == 0 && (RDS32(NM_MODE) == -2 || RDS32(NM_MODE) == -6) && RD16(NM_MATCH_FRAMES) != 0xFFFF && RD16(NM_MATCH_FRAMES) >= 120)
        return qa_headgrab_input(held, pressed);
    // (a QA singles match is a demo made a real one: mode -6)
    if (!qa_table || slot != 0 || (RDS32(NM_MODE) != -2 && RDS32(NM_MODE) != -6) || RD16(NM_MATCH_FRAMES) == 0xFFFF || RD16(NM_MATCH_FRAMES) < 120) return 0;
    u32 w = W(0);
    // (qa_table 4, wwe13crowd step 10 S5: the table BROKEN, the game's own way -- every so often, both men standing, the two are
    //  put up on the table's top (its height 90, x -20 / 25 across its middle, z -530), facing each other, on the table's area
    //  (+0x7A bit 0x40: what break_backstage_object_at_impact, func_800EE1E4, tests at a move's impact), and he grapples (A)
    //  and does his move (A): the game breaks the table at that move's impact (its intact bit 0x8016B928 & 4 cleared,
    //  func_8001B08C, func_8012DCC0 case 2). Once broken: his own. S4's runs up and climbs (v1-v3) only now and then got him up.)
    if (qa_table == 4) {
        static int s, wait3 = 240;
        if (!(RD8(QA_TABLE_INTACT) & 4u)) { s = 0; return 0; }
        u32 v = W(1);
        if (s == 0) {
            if (--wait3 > 0) return 0;
            u32 st = RD32(w + 0x14) & 0xFFFFu, vst = RD32(v + 0x14) & 0xFFFFu;
            if ((st != 1 && st != 2 && st != 3) || (vst != 1 && vst != 2 && vst != 3) || qa_fbad(w + 0xF4) || qa_fbad(v + 0xF4)) return 0;
            for (int m = 0; m < 2; m++) {
                u32 o = m ? v : w; const float x = m ? 25.0f : -20.0f, y = 90.0f, z = -530.0f;
                QA_F32(o + 0xF4) = x; QA_F32(o + 0xF8) = y; QA_F32(o + 0xFC) = z;
                QA_F32(o + 0x118) = x; QA_F32(o + 0x11C) = y; QA_F32(o + 0x120) = z;
                for (u32 q = 0x124; q <= 0x154; q += 12) { QA_F32(o + q) = x; QA_F32(o + q + 4) = y; QA_F32(o + q + 8) = z; }
                RDS32(o + 0x104) = m ? 3072 : 1024;          // (facing each other: +x 1024, -x 3072)
                RD16(o + 0x7A) = 0x40;                        // (on the announce table)
            }
            qa_forced++; s = 1;
            *held = 0; *pressed = 0;
            return 1;
        }
        s++;
        *held = 0; *pressed = 0;
        if (s == 4 || s == 12 || s == 20) { *held = BTN_A; *pressed = BTN_A; }   // (the grapple, then its move)
        if (s > 60) { s = 0; wait3 = 120; }                                      // (not broken: up there again in a while)
        return 1;
    }
    if (t > 0) {
        t--;
        *held = k & 1 ? BTN_DR : BTN_DL;                      // (toward the table: from the right, left)
        if (t == 44) *pressed = BTN_CU;
        *held |= BTN_CU;
        return 1;
    }
    static int wait = 300;
    u32 st = RD32(w + 0x14) & 0xFFFFu;
    if (--wait > 0 || (st != 1 && st != 2 && st != 3) || qa_fbad(w + 0xF4) || qa_fbad(w + 0xFC)) return 0;
    k++;
    float x = k & 1 ? -190.0f : 190.0f, z = (k >> 1) & 1 ? -500.0f : -650.0f;
    s32 fc = k & 1 ? 1024 : 3072;                             // (facing (sin f, cos f): +x 1024, -x 3072)
    // (on the floor: y 0 and the area outside -- +0x7A 4; moved from the ring with only x, z, he walked on at the
    // ring's height, 90, everywhere)
    QA_F32(w + 0xF4) = x; QA_F32(w + 0xF8) = 0.0f; QA_F32(w + 0xFC) = z;
    QA_F32(w + 0x118) = x; QA_F32(w + 0x11C) = 0.0f; QA_F32(w + 0x120) = z;
    for (u32 a = 0x124; a <= 0x154; a += 12) { QA_F32(w + a) = x; QA_F32(w + a + 4) = 0.0f; QA_F32(w + a + 8) = z; }
    RD16(w + 0x7A) = 4;
    RDS32(w + 0x104) = fc;
    qa_forced++; t = 45; wait = 200;     // (the computer player's hook isn't every frame: ~10 s)
    return 0;
}

static u32 qa_last_entry;          // QA (qa_headgrab): slot 0's last moveset entry taken | how many << 16 (state.csv bs_step)
// Hollywood Hogan's leg drop (movex.c movex_legdrop_entry; data\legdrop\LEGDROP.md): his ground strike (209 face up, 210
// face down: what B at a lying man takes, the player's or the CPU's) with SPECIAL up (+0xEE 2 lit / 4 SPECIAL!) and him at
// the man's head -> his leg-drop entry, a finisher: the game's strike plays it, the man's reaction by the damage (31 and
// more: its big one, legs up, as from the People's Elbow -- and its replay), the damage from the record (x1.2 with
// SPECIAL!). SPECIAL used up (as func_8013F7F0 would: spirit 50), and the man kept down (his timer +0xB4). (TB offsets:
// w is the game's pointer, W - 8.)
#define LEGDROP_DOWN 300                       // game frames he stays down after it (~10 s)
static u32 legdrop_man(u32 w) {                // the man lying nearest him (state 49 / 50, or down: +0x80 & 8), within 140
    u32 best = 0; float bd = 140.0f * 140.0f;
    for (int i = 0; i < nm_slots(); i++) {
        u32 v = NM_TB + (u32)i * WRESTLER_SIZE;
        if (v == w || RDS16(v + 0xA0) == -1) continue;
        u32 st = RD32(v + 0x14) & 0xFFFFu;
        if (st != 49 && st != 50 && !(RD16(v + 0x80) & 8)) continue;
        if (qa_fbad(v + 0x120) || qa_fbad(v + 0x128)) continue;
        float dx = QA_F32(v + 0x120) - QA_F32(w + 0x120), dz = QA_F32(v + 0x128) - QA_F32(w + 0x128), d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = v; }
    }
    return best;
}
static int legdrop_at_head(u32 w, u32 v) {     // the game's own rule (func_80136240), as a dot product
    float ux = QA_F32(v + 0x120) - QA_F32(w + 0x120), uz = QA_F32(v + 0x128) - QA_F32(w + 0x128);
    float a = (float)(RDS32(v + 0x10C) & 4095) * (6.2831853f / 4096.0f);
    float dot = ux * qa_sin(a) + uz * qa_sin(a + 1.5707963f);
    return (RD16(v + 0x8A) & 1) ? dot < 0.0f : dot > 0.0f;   // (face down: the other end)
}
u32 dbg_legdrops;                               // tests: leg drops taken
static s32 move_entry(u32 w, s32 owner, s32 entry);
// (then a move that goes on into a ground grapple: movex.c movex_chain_pick -- Bret's front special, the slam -> his
// ground Sharpshooter -- on the entry as it comes out)
s32 qa_move_entry(u32 w, s32 owner, s32 entry) {
    extern s32 movex_chain_pick(u32 w, s32 owner, s32 entry);
    return movex_chain_pick(w, (s8)owner, move_entry(w, owner, entry));
}
static s32 move_entry(u32 w, s32 owner, s32 entry) {
    {   extern s32 movex_legdrop_entry(s32 s);
        s32 le = movex_legdrop_entry((s8)owner);
        if (le > 0 && ((s16)entry == 209 || (s16)entry == 210) && (RD8(w + 0xEE) & 6u)) {
            u32 v = legdrop_man(w);
            if (v && legdrop_at_head(w, v)) {
                RD8(w + 0xEE) &= (u8)~6u; RDS16(w + 0xAE) = 50; RDS16(w + 0xB0) = 120;   // SPECIAL used up
                if (RDS16(v + 0xB4) < LEGDROP_DOWN) RDS16(v + 0xB4) = LEGDROP_DOWN;      // he stays down
                dbg_legdrops++;
                return le;
            }
        }
    }
    if (qa_headgrab && (s8)owner == 0) qa_last_entry = ((qa_last_entry >> 16) + 1u) << 16 | ((u32)entry & 0xFFFFu);
    if (qa_bs && (s8)owner == qa_bs_slot && (s16)entry < 292 && qa_bs_back_grapple(qa_bs_slot)) { qa_forced++; return QA_BS_ENTRY; }
    if (qa_fslot > 0 && (s8)owner == qa_fslot - 1 && (s16)entry >= qa_ffrom && (s16)entry <= qa_fto) {
        // (qa_fcycle: a ported Superstar's moves with Revenge animations of their own -- ext_late[qa_fcycle]'s, movex.c --
        // each in turn, one a forced move: every one of his checked whole in a run)
        // (only from a grab that holds a man -- him 80 / 81, a man within 80: the game picks the grapple's move on the
        // grab. Picked standing, Nash's jackknife never started; on a grab that missed (the man 88 away, walking) it
        // played with nobody held -- the man dropped 130 away. Held, the two were 57 .. 76 apart; 2026-10-30)
        u32 me = W(qa_fslot - 1), st = RD32(me + 0x14) & 0xFFFFu;
        int grab = st == 80 || st == 81, near = 0;
        for (int v = 0; v < nm_slots() && !near; v++) {
            u32 vw = W(v);
            if (vw == me || qa_fbad(vw + 0xF4) || qa_fbad(vw + 0xFC)) continue;
            float dx = QA_F32(vw + 0xF4) - QA_F32(me + 0xF4), dz = QA_F32(vw + 0xFC) - QA_F32(me + 0xFC);
            near = dx * dx + dz * dz < 80.0f * 80.0f;
        }
        if (qa_fcycle > 0) {
            if (!grab || !near) return entry;
            extern s32 movex_qa_entry(s32 late, s32 k);
            s32 e = movex_qa_entry(qa_fcycle, (s32)qa_forced); qa_forced++; return e >= 0 ? e : entry;
        }
        // (qa_fsub: his holds, each in turn, forced where the game picks a move of the same place -- a hold on the mat
        // for a move on the mat, a standing one for a grab that holds a man (movex.c movex_qa_subs / _same_place); state
        // "forced": how many | the last one's entry << 16. Bret's Sharpshooter: the man feet away, play test, 2026-10-30)
        if (qa_fsub) {
            extern s32 movex_qa_subs(s32 s, s16* out, s32 max, int specials); extern int movex_qa_same_place(s32 a, s32 b);
            static s16 subs[64]; static s32 nsub = -1, next;   // (the first 24 in QA_STATE + 0x348..0x377)
            if (nsub < 0) {
                extern s32 movex_qa_own(s32 s, s16* out, s32 max);
                if (qa_fsub == 4) { subs[0] = (s16)qa_fas; nsub = 1; }                    // (4: the one entry qa_fas only)
                else nsub = qa_fsub == 3 ? movex_qa_own(qa_fslot - 1, subs, 64)           // (3: his moves with animations of his own)
                                         : movex_qa_subs(qa_fslot - 1, subs, 64, qa_fsub == 2);   // (2: his specials only)
                RD32(QA_STATE + 0x344) = (u32)nsub;
                for (s32 k = 0; k < nsub && k < 24; k++) RD16(QA_STATE + 0x348u + 2u * (u32)k) = (u16)subs[k];
            }
            if (nsub <= 0 || (grab && !near) || (s16)entry >= 292) return entry;
            for (s32 k = 0; k < nsub; k++) {
                s32 t = subs[(next + k) % nsub];
                if (t != (s16)entry && !movex_qa_same_place((s16)entry, t)) continue;
                next = (next + k + 1) % nsub;
                qa_forced = ((qa_forced & 0xFFFFu) + 1u) | (u32)t << 16;
                return t;
            }
            return entry;
        }
        qa_forced++;
        return qa_fas;
    }
    return entry;
}
// QA: the moves the first two slots go into, as they change (match frame, slot, the move +0x30A, its moveset entry
// +0x308, whose moveset +0x304 -- offsets from the game's pointer, W(s) - 8: W(s) + 0x302 / 0x300 / 0x2FC; until
// 2026-10-31 this read W(s) + 0x30A, the record pointer's low half, so the ring never held a move): a ring of 256 at
// QA_STATE + 0x400 (the count at + 0x3FC) -- the struggling slam's moves looked for (2026-10-28)
static void qa_move_log(void) {
    static s16 last[2] = { -2, -2 };
    u16 mf = RD16(NM_MATCH_FRAMES);
    if (mf == 0xFFFF) return;
    for (int s = 0; s < 2; s++) {
        s16 m = RDS16(W(s) + 0x302);
        if (m == last[s]) continue;
        last[s] = m;
        u32 n = RD32(QA_STATE + 0x3FC), at = QA_STATE + 0x400u + 8u * (n & 255u);
        RD32(at) = (u32)mf << 16 | (u32)s << 8 | (RD8(W(s) + 0x2FC) & 0xFFu);
        RD32(at + 4) = (u32)(u16)m << 16 | (u16)RDS16(W(s) + 0x300);
        RD32(QA_STATE + 0x3FC) = n + 1;
    }
}
// QA (qa_camprobe, guestref 2026-11-22): the match camera as the frame gets it, in state.csv's lj_a .. lj_e (words no other
// QA writes outside a Lumberjack match) -- the final camera (0x80158FF4: eye x y z, then the point looked at, as
// func_800E2284 hands it to the frame; the exe's native_ringstage.cpp CAM_FINAL), each to a whole number:
//   lj_a  eye x | eye z << 16      lj_b  eye y | looked-at y << 16      lj_c  looked-at x | looked-at z << 16
//   lj_d  the camera's mode (0x80159074) | its shot (0x801594D2) << 16
//   lj_e  the special-shot flag (0x80158EA0) | the referee's pin count on screen (0x80153A84) << 16
//   lj_f, lj_g  with qa_gr_p1, player 1's numbers (guestref.c qa_gr_words): lj_f his hits in the ring | outside << 8 | steps
//         a man was pinned while he refereed << 16; lj_g steps he played | steps he was out of the ring << 16; lj_h the
//         refereeing player's target | the man covering << 8 | his state << 16; lj_i his target switches at a pin | his
//         count presses << 16
static void qa_camera_probe(u32 q) {
    s16 c[6];
    for (u32 k = 0; k < 6u; k++) {
        float v = QA_F32(0x80158FF4u + 4u * k);
        c[k] = (v == v && v > -32000.0f && v < 32000.0f) ? (s16)v : (s16)0x7FFF;   // (not a number, or out of range: 0x7FFF)
    }
    RD32(q + 0x00) = (u32)(u16)c[0] | (u32)(u16)c[2] << 16;
    RD32(q + 0x04) = (u32)(u16)c[1] | (u32)(u16)c[4] << 16;
    RD32(q + 0x08) = (u32)(u16)c[3] | (u32)(u16)c[5] << 16;
    RD32(q + 0x0C) = (u32)RD16(0x80159074u) | (u32)RD16(0x801594D2u) << 16;
    RD32(q + 0x10) = (u32)RD16(0x80158EA0u) | (u32)RD16(0x80153A84u) << 16;
    RD32(q + 0x14) = qa_gr_words[0];
    RD32(q + 0x18) = qa_gr_words[1];
    RD32(q + 0x1C) = qa_gr_words[2];
    RD32(q + 0x20) = qa_gr_words[3];
}
#endif
u32 dbg_qa_st_lost;                    // (QA: the matches lost so far, a bit each)
#ifdef ARCADE_TEST
static void qa_state(void) {
    if (qa_on) qa_move_log();
    RD32(QA_STATE) = 0x51415354u;   // 'QAST'
    RD32(QA_STATE + 0x1C0) = qa_forced;
    // (the exe's write-watch, WCW_WATCH_MOD: each of the first four slots' part 1 palette + 0xE0 -- in the Royal Rumble
    // freeze, 2026-10-27, 32 bytes written there ran over Jeff Jarrett's display list's end; a ported model's palettes
    // are packed, its lists right after them)
    // (four debug registers, six men: the packed ones first -- a display list within 0x100 of the palette)
    // (from two seconds into a match: the models' own loading before that isn't what's looked for)
    if (qa_on) {
        u32 at[4] = { 0, 0, 0, 0 }, k = 0;
        // (the scenario's own first: offsets into RAM, 0x400..0x7FFFFF -- an option's number is read as a signed 32-bit
        //  one, so a full 0x80xxxxxx address came back as 0x80000000)
        for (int q = 0; q < 2; q++) if (qa_watch[q] >= 0x400u && qa_watch[q] < 0x800000u) at[k++] = (0x80000000u | qa_watch[q]) & ~3u;
        u16 mf = RD16(NM_MATCH_FRAMES);
        if (mf != 0xFFFF && mf > 120)
        for (int pass = 0; pass < 2; pass++)
            for (int s = 0; s < nm_slots() && k < 4; s++) {
                u32 part = SIXA_800A4050 + (u32)s * 0x5B0u + 1u * 0x34u, pal = RD32(part + 0x24), geom = RD32(part + 0x1C);
                u16 id = RD16(W(s) + 0x98);   // (a man in: not an entrant still loading, 1, nor none -- their parts' pointers are the last model's)
                if (id == 0x0001u || id == 0xFFFFu || id == 0) continue;
                if (pal < 0x80000400u || pal >= 0x807F0000u) continue;
                int packed = geom > pal && geom - pal < 0x100u;
                if (packed != (pass == 0)) continue;
                at[k++] = pal + 0xE0u;
            }
        RD32(0x807F2F10u) = 0x57544348u;   // 'WTCH'
        for (u32 i = 0; i < 4; i++) RD32(0x807F2F14u + 4u * i) = at[i];
    }
    { extern u32 dbg_pal_skipped, dbg_pal_calls, dbg_pal_wm, dbg_pal_room; RD32(QA_STATE + 0x22C) = (dbg_pal_wm & 0xFF) | (dbg_pal_room & 0xFF) << 8 | dbg_pal_calls << 16; }   // (skel.c pal_group_guard: groups with no room)
    { extern u32 dbg_rr_kept_out; RD32(QA_STATE + 0x230) = qa_rr_outs | dbg_rr_kept_out << 16; }   // (QA: men put outside; men kept out, no entrant)
    // (lumberjack: a Lumberjack match's numbers in rr_put_out / rr_kept_out -- lumberjack_qa_word; the Regular driver's
    //  Lumberjack row: where its presses left the cursor | the row shown << 12 | the match asked for << 13 | the cursor << 16)
    if (lj_live) RD32(QA_STATE + 0x230) = lumberjack_qa_word();
    else if (qa_sv_menu) RD32(QA_STATE + 0x230) = (dbg_sv_reg & 0xFFFFu) | (dbg_sv_nav & 0xFFFFu) << 16;
    {   // (svladder, mt_conf: what the last MATCH page gave as the menus left it, both modes -- the match type's set-up bits
        //  (0x800A957C: 2 a tag match, 0x41.. a Ladder match), the screen it went to << 16, the Survivor Series asked for << 24,
        //  the Lumberjack match << 25, pages left so far (to 3) << 26, the cursor's row on it at its last frame << 28;
        //  m7_walk: dbg_m7_walk, the drivers' presses)
        static int prev = -1, row7 = 0, left = 0; static u32 conf;
        int s = in_menus() ? RDS16(NM_SCREEN) : -1;
        if (s == SCR_EXHIBITION && !menus_loading()) row7 = RD8(menu_record(SCR_EXHIBITION) + 5) & 0xF;
        if (s >= 0 && s != prev && prev == SCR_EXHIBITION) {
            if (left < 3) left++;
            conf = (RD32(0x800A957Cu) & 0xFFFFu) | (u32)(s & 0xFF) << 16 | (u32)(survivor_armed() & 1) << 24 |
                   (u32)(lumberjack_armed() & 1) << 25 | (u32)left << 26 | (u32)row7 << 28;
        }
        if (s >= 0) prev = s;
        RD32(QA_STATE + 0x2C8) = conf; RD32(QA_STATE + 0x2CC) = dbg_m7_walk;   // (+0x280..0x2BC: tron.c's counts)
    }
    if (qa_sv_menu) { extern u32 dbg_sv_boxes, dbg_sv_panel_calls, dbg_sv_panel_last;   // (round 6: lj_n -- the select panel's boxes | frames
        RD32(QA_STATE + 0x278) = (dbg_sv_boxes & 0xFFFFFFu) | (u32)(sv_mp & 3) << 28 | (u32)(sv_mc & 0xF) << 24;   //  drawn so << 8; the page's size
        RD32(QA_STATE + 0x27C) = (dbg_sv_panel_calls & 0xFFFFu) | (dbg_sv_panel_last & 0xFFFFu) << 16; }          //  << 24, Select teams << 28;
                                                   //  lj_o: the panel's calls | the last one's kind, count, asked for, size << 16)   // (survivor round 3: rr_put_out the
                                                   //  flow's bits, menus_frame; rr_kept_out where the drivers' presses left things)
    else if ((qa_reg & 16384) && !nm_arcade())       // (ljround8, Regular: dbg_lj_nav | the flow, menus_frame's -- Multi
        RD32(QA_STATE + 0x230) = (dbg_lj_nav & 0xFFFFu) | ((dbg_lj_reg & 0x7FFFu) | (u32)(lumberjack_armed() & 1) << 15) << 16;   //  Play's row, the page up, count, picked -- | armed)
    else if (qa_reg & 16384)
        RD32(QA_STATE + 0x230) = dbg_lj_nav | (u32)lj_row_shown << 12 | (u32)lumberjack_armed() << 13 |
            (in_menus() && RDS16(NM_SCREEN) == SCR_EXHIBITION ? (u32)RD8(menu_record(SCR_EXHIBITION) + 5) : 0xFFu) << 16;
    {   // (QA, the 32-slot work: across every slot in play -- the per-slot block above has six -- how many hold a Superstar,
        //  and how many of those are in the ring: in the match, +0x8C bit 0 clear, and not outside, +0x7A bit 4 clear)
        u32 present = 0, in_ring = 0;
        for (int s = 0; s < nm_slots(); s++) {
            u32 w = W(s); u16 id = RD16(w + 0x98);
            if (id == 0xFFFFu || id == 0) continue;
            present++;
            if (!(RD16(w + 0x8C) & 1u) && !(RD16(w + 0x7A) & 4u)) in_ring++;
        }
        RD32(QA_STATE + 0x238) = present | in_ring << 8;
    }
    RD32(QA_STATE + 0x23C) = plat_announce_listed();
    { extern u32 dbg_rr_next; RD32(QA_STATE + 0x240) = dbg_rr_next; }   // (QA: the Rumble results table's Next: what it gave | tries << 16)   // (QA: the announcers' draw-list entries)
    if (!(lj_live || lumberjack_armed())) { extern u32 dbg_tron[16]; for (u32 i = 0; i < 16; i++) RD32(QA_STATE + 0x280u + 4u * i) = dbg_tron[i]; }   // (tron.c's counters, +0x280..; ljround8: not in a Lumberjack match -- lj_p .. lj_w are there, and a row read between the two writes showed tron's)
    // (not with qa_modes: its own values go there below -- the exe reads the state while the frame writes it, and a row
    //  caught between the two writes showed the modes' word as 0, 2026-11-07)
    if (!qa_modes && !qa_ctlmode) { RD32(QA_STATE + 0x220) = qa_bs_tries; RD32(QA_STATE + 0x224) = qa_bs_grabs; RD32(QA_STATE + 0x228) = (u32)qa_bs_held; }
    if (qa_story) story_qa(QA_STATE + 0x220u);   // (QA a story of ours: its roles, scene ops, how the match ended, variables -- story.c)
    // (revreview: qa_animcols -- the same columns with a plain force, no qa_fsub: the entry forced as one)
    if ((qa_fsub || (qa_fslot > 0 && qa_animcols)) && nm_slots() >= 2) {   // (QA qa_fsub: state.csv bs_tries / bs_grabs = the animation file each of the first two
                                        //  plays (the game's +0xA6) -- a hold's ending is its file + 2 / + 4 / + 6, 2026-11-01)
        RD32(QA_STATE + 0x220) = RD16(W(0) + 0x9E); RD32(QA_STATE + 0x224) = RD16(W(1) + 0x9E);
    }
    if (qa_special && !qa_table && !qa_bs) {   // (QA: state.csv bs_tries / bs_grabs -- slot 2's and slot 1's body health, the
        float h[2] = { 0, 0 };                    //  five parts' sum x 10: what a move took out of him)
        for (int s = 0; s < 2; s++) for (u32 k = 0; k < 5; k++) { float v = *(volatile float*)(W(s) + 0x2BCu + 4u * k); if (v == v && v > -1e6f && v < 1e6f) h[s] += v; }
        RD32(QA_STATE + 0x220) = (u32)(s32)(h[1] * 10.0f); RD32(QA_STATE + 0x224) = (u32)(s32)(h[0] * 10.0f);
        RD32(QA_STATE + 0x228) = qa_headgrab ? qa_last_entry : dbg_legdrops;   // (bs_step: or Hogan's leg drops taken)
    }
    if (qa_pspecial && nm_slots() >= 2) qa_pspecial_state();   // (QA qa_pspecial: the special's numbers, above)
    { extern int ms_live; extern void match_slots_qa(u32 q); if (qa_extras && ms_live) match_slots_qa(QA_STATE + 0x220u); }   // (any32: the extras' numbers, slots.c)
    if (qa_lumberjacks && lj_live) lumberjack_qa(QA_STATE + 0x220u);   // (lumberjack: the lumberjacks' numbers, lumberjack.c)
    if (lj_live || lumberjack_armed()) lumberjack_qa2(QA_STATE + 0x244u);   // (lumberjack2: lj_a .. lj_h, lumberjack.c)
    else if (qa_survivor || qa_sv_menu) { extern int teams_qa_on(void); extern void teams_qa(u32 q); extern void teams_qa_more(u32 q);   // (survivor: lj_a .. lj_j, teams.c)
        if (teams_qa_on()) { teams_qa(QA_STATE + 0x244u); teams_qa_more(QA_STATE + 0x264u); } }
    else if (qa_camprobe || qa_st_p1) qa_camera_probe(QA_STATE + 0x244u); // (guestref: the match camera in lj_a .. lj_e; storyloop: player 1's lj_f / lj_g)
    if (qa_ringstage) {   // (QA RAW's ring and stage: bs_tries the area in play, bs_grabs slot 0's lift | slot 1's << 16, bs_step door refused | steers << 16)
        extern void ringstage_qa(u32 q, int mode);
        ringstage_qa(QA_STATE + 0x220u, qa_ringstage);
    }
    if (qa_walls) {   // (QA qa_walls: state.csv bs_tries / bs_grabs / bs_step -- the walls the match's collision uses: arena_ring.c)
        extern void arena_ring_qa(u32 q);
        arena_ring_qa(QA_STATE + 0x220u);
    }
    if (qa_table) {   // (QA table_climb: state.csv bs_tries / bs_grabs / bs_step -- the table's walls moved, its top's corners'
                      //  z (first | third << 16, as u16), the high back wall's ... the top's address)
        plat_announce_table_qa(QA_STATE + 0x220u);   // (JR and King's, the exe's)
        // (qa_table 4: bs_step the table's intact bits | 0x100 while a match runs -- bit 4 clear: the announce table broken)
        if (qa_table == 4) RD32(QA_STATE + 0x228) = (RDS32(NM_MODE) == -2 || RDS32(NM_MODE) == -6) && RD16(NM_MATCH_FRAMES) != 0xFFFF && RD16(NM_MATCH_FRAMES) >= 120 ? (u32)RD8(QA_TABLE_INTACT) | 0x100u : 0u;
    }
    if (qa_versus) {  // (QA qa_versus: state.csv bs_tries / bs_grabs / bs_step -- the list's cursor + 100 x its rows; sp_versus |
                      //  game_mode << 4 | goal << 8 | challenge_on << 12; the driver's step | where DOWN from Survival went << 8)
        RD32(QA_STATE + 0x220) = (u32)RD8(menu_record(SCR_CHAMPIONSHIP) + 5) + 100u * (u32)RD8(PAGE_ENTRY(SCR_CHAMPIONSHIP) + 4);
        RD32(QA_STATE + 0x224) = (u32)sp_versus | (u32)game_mode << 4 | (u32)goal << 8 | (u32)challenge_on << 12;
        RD32(QA_STATE + 0x228) = (u32)qv_step | (u32)(qv_cursor_down & 0xFF) << 8 | (u32)qv_round << 16 | (u32)(active[0] | active[1] << 1) << 20;
    }
    if (qa_variant) { // (QA qa_variant: state.csv bs_tries = on the Superstar Select, the Superstar under the cursor | its costume
                      //  << 16 | 1 << 24 (0 elsewhere); bs_grabs / bs_step = the select's first two picks, ID | costume << 16;
                      //  & 4: bs_step = where 0x00A and 0x003 are in the Royal Rumble's list (+ 1, 0: not in it) | its size << 16)
        s16 scr = RDS16(NM_SCREEN);
        int sel = in_menus() && is_select(scr) && !menus_loading();
        RD32(QA_STATE + 0x220) = sel ? (u32)sel_hover() | (u32)(RDS16(NM_SEL_COSTUME) & 0xFF) << 16 | 1u << 24 : 0;
        RD32(QA_STATE + 0x224) = (u32)RD16(NM_SEL_REC) | (u32)RD8(NM_SEL_REC + 2) << 16;
        RD32(QA_STATE + 0x1C0) = (dbg_pick_presses & 0xFFFFFFu) | (u32)(RDS16(menu_record(scr) + 4) & 0xFF) << 24;
        RD32(QA_STATE + 0x228) = (u32)RD16(NM_SEL_REC + NM_SEL_REC_SIZE) | (u32)RD8(NM_SEL_REC + NM_SEL_REC_SIZE + 2) << 16 |
                                 (RD32(0x8015B80Cu) & 0xFFu) << 24;   // (| the select's rules byte << 24: 0x80 a Superstar once only)
        if (qa_variant & 4) {
            s32 n = RDS32(NM_RR_COUNT_SRC);
            u32 at_a = 0, at_3 = 0;
            for (s32 i = 0; i < n && i < 100; i++) {
                u16 id = RD16(NM_RR_LIST + 2u * (u32)i) & 0x0FFFu;
                if (id == 0x00A && !at_a) at_a = (u32)i + 1;
                if (id == 0x003 && !at_3) at_3 = (u32)i + 1;
            }
            RD32(QA_STATE + 0x228) = at_a | at_3 << 8 | (u32)(n & 0xFF) << 16;
        }
    }
    if (qa_modes) {   // (QA, the two modes, 2026-11-07: state.csv's bs_* columns -- after every other use of them)
        // bs_tries: the running mode | F2's GAME MODE << 1 | the option as saved << 2 | what the migration did << 4 (1 set
        // Regular, 2 set Arcade) | settings_version as the migration found it << 8 | as it is now << 16 | F2 open << 24 |
        // the arcade's phase << 28 (0 ATTRACT -- all along in Regular)
        u32 cfg_mode = plat_config("game_mode", 0) & 1u, cfg_sv = plat_config("settings_version", 0) & 0xFFu;
        RD32(QA_STATE + 0x220) = (u32)nm_mode() | (u32)mode_next << 1 | cfg_mode << 2 | (u32)mode_migrated << 4 |
                                 ((u32)mode_sv_seen & 0xFFu) << 8 | cfg_sv << 16 | (u32)op_open << 24 | (u32)phase << 28;
        // bs_grabs: the Regular driver's step (qa_regular_frame) | the F2 page << 8 | the match's pause flag << 16
        RD32(QA_STATE + 0x224) = (u32)qr_step | (u32)menu_page << 8 | (u32)(RDS16(NM_MATCH_PAUSED) & 0xFF) << 16 |
                                 (u32)(bind_last & 0x7F) << 24;   // (2026-11-19: a binding's capture, 1 set / 2 cancelled; 0 none)
        // bs_step: the arcade's menu changes, as found in the menus' data (W4: none of them in Regular) -- the menus'
        // data loaded << 15; the championship list's rows (10 the game's, 11 with the arcade's Versus); the BELT tab
        // moved off a bar << 8; the Survival row << 9; Custom Story's << 10; the GBC row as Royal Rumble << 11;
        // Ladder Match's label patched << 12
        u32 w4 = 0;
        if (title_loaded()) {
            w4 = 1u << 15 | RD8(PAGE_ENTRY(SCR_CHAMPIONSHIP) + 4);
            for (u32 a = NM_TAB_TABLE; a < NM_TAB_TABLE_END; a += 4)
                if (RD32(a) == 0x42454C54u && RD8(a + 4) == 0 && RDS32(a + 0x24) == 12 && RDS32(a + 0x20) == 0x400) w4 |= 1u << 8;
            if (RD16(CHAMP_SURV_DEF + 0xA) == LABEL_SURVIVAL) w4 |= 1u << 9;
            if (RD16(CHAMP_CUSTOM_DEF + 0xA) == LABEL_CUSTOM) w4 |= 1u << 10;
            if (RD16(CHAMP_FREE_DEF + 0xA) == LABEL_ROYAL_RUMBLE) w4 |= 1u << 11;
            if ((RD32(QA_STATE + 0x2DC) >> 25 & 3u) == 3u) w4 |= 1u << 12;   // (menus: the menu system's block and data: Versus's Ladder Match row)
        }
        RD32(QA_STATE + 0x228) = w4;
        // (W10, QA) on the NUMBER page (screen 9): bs_step = its widget's +0x4C | +0x4D << 8 | +0x4E << 16 | the ways tried << 24
        //  (4 bits) | arcade_number_setup's calls so far << 28 (4 bits)
        if (in_menus() && RDS16(NM_SCREEN) == 9) {
            u32 items = RD32(menu_record(9) + 0x14);
            if (GAME_PTR(items)) RD32(QA_STATE + 0x228) = (u32)RD8(items + 0x4C) | (u32)RD8(items + 0x4D) << 8 | (u32)RD8(items + 0x4E) << 16 | (u32)(qa_number_way & 0xF) << 24 | (dbg_number_setups & 0xFu) << 28;
            // (and rr_next = the row's +0x4A | its label +0x60 << 16 -- what limits and format the page has)
            // (and rr_next = the cursor | rows 2, 4, 6's values (+0x4E) << 8, << 16, << 24 -- phase 3, the page's own rows)
            if (GAME_PTR(items)) RD32(QA_STATE + 0x240) = (u32)RD8(menu_record(9) + 5) | (u32)RD8(items + 2u * 0x88u + 0x4E) << 8 |
                                                          (u32)RD8(items + 4u * 0x88u + 0x4E) << 16 | (u32)RD8(items + 6u * 0x88u + 0x4E) << 24;
            // (and, the rows' test only -- qa_reg 2048 -- bs_tries = row 0's +0x74 | +0x5A << 8, row 2's << 16 / << 24)
            if (GAME_PTR(items) && (qa_reg & 2048)) RD32(QA_STATE + 0x220) = (RD16(items + 0x74) & 0xFFu) | (RD16(items + 0x5A) & 0xFFu) << 8 |
                                                          (RD16(items + 0x88u + 0x88u + 0x74) & 0xFFu) << 16 | (RD16(items + 2u * 0x88u + 0x5A) & 0xFFu) << 24;
            // (rumblemenu, 2026-11-25 -- without qa_reg 2048: bs_tries = the four captions' lit bytes (+0x57: 0 lit, 0x80 not):
            //  NUMBER's (row 8) | IN THE RING's (3) << 8 | ENTRY TIME's (5) << 16 | STARTS WITH's (7) << 24)
            else if (GAME_PTR(items) && np_rows_up) RD32(QA_STATE + 0x220) = (u32)RD8(items + 8u * 0x88u + 0x57) | (u32)RD8(items + 3u * 0x88u + 0x57) << 8 |
                                                          (u32)RD8(items + 5u * 0x88u + 0x57) << 16 | (u32)RD8(items + 7u * 0x88u + 0x57) << 24;
        }
        // (rumblemenu, 2026-11-25) on the RULES page (screen 21): bs_step = the page's choices (0x80091CA8) rows 2..9, 4 bits
        //  each from bit 0 (2 COUNT OUT, 3 PIN, 4 SUBMISSION, 5 TKO, 6 ROPE BREAK, 7 DQ, 8 BLOODSHED, 9); rr_next = row 10 | row 11
        //  (TIME COUNT) << 4 | a new save's Rumble slot given the mod's defaults, times (dbg_rumble_rules_default) << 8
        if (in_menus() && RDS16(NM_SCREEN) == SCR_RULES) {
            u32 w = 0;
            for (u32 i = 0; i < 8; i++) w |= (u32)(RD8(0x80091CA8u + 2u + i) & 0xFu) << (4u * i);
            RD32(QA_STATE + 0x228) = w;
            RD32(QA_STATE + 0x240) = (u32)(RD8(0x80091CA8u + 10u) & 0xFu) | (u32)(RD8(0x80091CA8u + 11u) & 0xFu) << 4 | (dbg_rumble_rules_default & 0xFFu) << 8;
            // (and bs_tries = the page's own rows 0..7 (*0x80159D0C) as shown, +0x4E 4 bits each -- the choice each row draws)
            u32 pr = RD32(0x80159D0Cu), sh = 0;
            if (GAME_PTR(pr)) for (u32 i = 0; i < 8; i++) sh |= (u32)(RD8(pr + i * 0x88u + 0x4E) & 0xFu) << (4u * i);
            RD32(QA_STATE + 0x220) = sh;
        }
        // (W10) in a match (mode -2): bs_step = the Rumble's entrants (NM_RR_COUNT) | IN THE RING AT ONCE as the engine
        // has it (rw_rumble_ring) << 8 | the clock's seconds between entrants << 16 | gm_live << 24 | rr_mode << 28; and
        // bs_grabs' bits 16.. = F2's SUPERSTARS IN IT as saved (a match's change must never reach it)
        if (RDS32(NM_MODE) == -2) {
            u32 ring = 0;
#ifdef NM_SIX
            ring = RD8(SIX_RUMBLE_RING);
#endif
            RD32(QA_STATE + 0x228) = ((u32)RDS32(NM_RR_COUNT) & 0xFFu) | ring << 8 | ((u32)rr_interval() & 0xFFu) << 16 |
                                     (u32)gm_live << 24 | (u32)rr_mode << 28;
        }
        // (bits 24-30 kept: a binding's capture, 2026-11-19 -- see qa_modes above; 0 unless one was asked for)
        RD32(QA_STATE + 0x224) = (RD32(QA_STATE + 0x224) & 0xFF00FFFFu) | (plat_config("rumble_entrants", 0) & 0xFFu) << 16;
        // (W8, QA: on the title, bs_grabs bits 16.. = the screen the menus are told to open on, NM_RETURN_SCREEN, + 1)
        if (on_title()) RD32(QA_STATE + 0x224) = (RD32(QA_STATE + 0x224) & 0xFF00FFFFu) | ((u32)(RDS16(NM_RETURN_SCREEN) + 1) & 0xFFu) << 16;
        // (the title's own PRESS START, sprite 15: is it in the menus' sprite queue, and how lit -- rr_next = 1 found |
        //  its alpha << 8 | the title's idle count << 16; on the title only. W11:
        //  in Arcade, in a game, its frames idle at a menu in the low half instead)
        if (on_title()) {
            u32 t = RD32(NM_SPRITE_FADES), found = 0, alpha = 0, req = 0, n = 0;
            if (GAME_PTR(t))
                for (int i = 0; i < 0x60; i++) {
                    u32 e = t + (u32)i * 12u, r = RD32(e);
                    if (!GAME_PTR(r)) continue;
                    n++;
                    if (RD32(r + 8) == SPR_PRESS_START) { found = 1; alpha = (u32)RDS16(e + 4) & 0xFFu; req = RD32(e + 8) ? 1u : 0u; }
                }
            // (and the title's idle count, NM_TITLE_IDLE, << 16: the menus' loop requests PRESS START -- sprite 15 at 240,
            //  200 -- each frame the count isn't negative, counting it up as it does: func_80111158 0x80111740)
            (void)req; (void)n;
            RD32(QA_STATE + 0x240) = found | alpha << 8 | ((u32)RDS32(NM_TITLE_IDLE) & 0xFFFFu) << 16;
            // (phase 3: what was actually asked for and drawn -- rr_next = requests of sprite 15 this second (& 0xFF) | the
            //  highest alpha it was drawn at this second << 8 | its draws this second << 16; once a second, reset)
            if (qa_press_start_ok) RD32(QA_STATE + 0x240) = qa_ps_shown;
        } else if (nm_arcade()) RD32(QA_STATE + 0x240) = (u32)menu_idle_frames | dbg_menu_idle << 24;
        // (Regular, a game-menu Rumble on -- phase 3, its continue: rr_next = times put back | held out << 8 | the driver's
        //  hand-backs, out (qa_reg 8192) << 16 | 0xC0 << 24)
        else if (gm_live == 1 && RDS32(NM_MODE) == -2) { extern u32 qa_put_outs; RD32(QA_STATE + 0x240) = (dbg_back_in & 0xFFu) | (u32)rr_player_out << 8 | (qa_put_outs & 0xFFu) << 16 | 0xC0u << 24; }
        // (Regular, the chapter card -- phase 3, ABBREVIATED MENUS: rr_next = short_menus | story_active << 1 | the skip done
        //  << 2 | the menus' code loaded << 3 | NM_CHAMP_CONTEXT << 8 | the card's state (0x80097ED6) << 16 | 0xCA << 24)
        else if (RDS32(NM_MODE) == 0 && RDS16(NM_SCREEN) == SCR_STORY_CARD)
            RD32(QA_STATE + 0x240) = (u32)short_menus | (u32)(story_active() != 0) << 1 | (u32)card_confirmed << 2 | (u32)title_loaded() << 3 |
                                     (u32)RD8(NM_CHAMP_CONTEXT) << 8 | (RD16(0x80097ED6u) & 0xFFu) << 16 | 0xCAu << 24;
        // (Regular, off the title -- W7: rr_next = F2's BIG SHOW | the game's live roster's << 8 | 0xB5 << 24)
        else if (!(in_menus() && RDS16(NM_SCREEN) == 9)) RD32(QA_STATE + 0x240) = (u32)arcade_roster_opt(RO_BIG_SHOW) | (u32)bigshow_is_on() << 8 | 0xB5u << 24;   // (folderdata: no switch -- is he in)
    }
    if (qa_ctlmode) {   // (QA ctrlsave: CONTROL MODE kept from one start to the next -- qa\scenarios\ctl_mode_*)
        // bs_tries = CONTROL MODE (0 N64, 1 6-BUTTON) | F2 open << 1 | the settings loaded << 2 | the migration put it back
        //            to N64 << 3 | F2's page << 8 | its row << 16
        // bs_grabs = "controls" as the settings load read it + 1 (& 0xFF; 0 not read) | as read back after the last save + 1
        //            << 8 | the saves << 16
        // bs_step  = in a match, slot 0 (player 1): how far he went from where he stood at match frame 60 (the larger of x
        //            and z, whole units, & 0xFFFF) | the match frames player 1's controller was pressed or pushed << 16
        static float x0, z0; static int have0; static u32 went, pressed;
        u16 mf = RD16(NM_MATCH_FRAMES);
        if (match_running() && mf != 0xFFFF && mf > 60 && nm_slots() >= 1) {
            float x = *(volatile float*)(W(0) + 0xF4), z = *(volatile float*)(W(0) + 0xFC);
            if (x == x && z == z) {
                if (!have0) { x0 = x; z0 = z; have0 = 1; }
                float dx = x > x0 ? x - x0 : x0 - x, dz = z > z0 ? z - z0 : z0 - z, d = dx > dz ? dx : dz;
                if (d < 65535.0f && (u32)d > went) went = (u32)d;
            }
            u32 p = NM_PADS + 6u * (u32)port_player[0];
            s8 sx = RDS8(p + 2u), sy = RDS8(p + 3u);
            if (RD16(p) || sx > 20 || sx < -20 || sy > 20 || sy < -20) pressed++;
        }
        RD32(QA_STATE + 0x220) = (u32)arc_controls | (u32)op_open << 1 | (u32)settings_loaded << 2 | (u32)ctl_migrated << 3 |
                                 ((u32)menu_page & 0xFFu) << 8 | ((u32)menu_sel & 0xFFu) << 16;
        RD32(QA_STATE + 0x224) = (dbg_ctl_loaded & 0xFFu) | (dbg_ctl_saved & 0xFFu) << 8 | (dbg_ctl_saves & 0xFFFFu) << 16;
        RD32(QA_STATE + 0x228) = (went & 0xFFFFu) | (pressed > 0xFFFFu ? 0xFFFFu : pressed) << 16;
    }
    if (qa_ctlmap) {    // (QA ctrlmap, 2026-11-26: a binding's press, CONTROLLER SETUP's stick and SPECIAL -- qa\scenarios\ctl_map_*)
        // bs_tries = F2 open | its page << 8 | its row << 16 | a capture on << 24 | its press not let go yet << 25 |
        //            CONTROLLER SETUP's player << 26 (2 bits) | its stick's sub-step << 28 (4 bits)
        // bs_grabs = captures started (& 0xFF) | captures ended with a binding set << 8 | the last capture's end << 16 (1 set,
        //            2 cancelled; 4 bits) | setups started << 20 (4 bits) | the last setup's end << 24 (1 set up, 2 not taken,
        //            3 nothing pressed, 4 cancelled; 3 bits) | its step << 27 (5 bits)
        // bs_step  = in a match, player 1's N64 controller: the match frames its A was held (12 bits) | its stick pushed past
        //            40 << 12 (12 bits) | its d-pad held << 24 (8 bits, to 255: round 2 -- it was how far he went, and being
        //            thrown moves him too)
        static float x0, z0; static int have0; static u32 went, a_frames, stick_frames, dpad_frames; static u16 mf_last; static u32 a_each[4];
        u16 mf = RD16(NM_MATCH_FRAMES);
        s32 md = RDS32(NM_MODE);         // (a match: the game's own, -2, or a QA scenario's, played as the title's demo, -6)
        if ((md == -2 || md == -6) && mf != 0xFFFF && mf > 60 && mf != mf_last && nm_slots() >= 1) {
            mf_last = mf;
            float x = *(volatile float*)(W(0) + 0xF4), z = *(volatile float*)(W(0) + 0xFC);
            if (x == x && z == z) {
                if (!have0) { x0 = x; z0 = z; have0 = 1; }
                float dx = x > x0 ? x - x0 : x0 - x, dz = z > z0 ? z - z0 : z0 - z, d = dx > dz ? dx : dz;
                if (d < 65535.0f && (u32)d > went) went = (u32)d;
            }
            u32 p = NM_PADS + 6u * (u32)port_player[0];
            s8 sx = RDS8(p + 2u), sy = RDS8(p + 3u);
            if (RD16(p) & BTN_A) a_frames++;
            if (sx > 40 || sx < -40 || sy > 40 || sy < -40) stick_frames++;
            if (RD16(p) & (BTN_DU | BTN_DD | BTN_DL | BTN_DR)) dpad_frames++;
            // (ctrlfix: each player's N64 A -- rr_next, below -- from the frame's own read of the game's four controllers,
            //  pad_prev: the arcade layer blanks a player who hasn't joined in NM_PADS itself, and players 3 / 4 can't
            //  join a QA match)
            for (int q = 0; q < 4; q++)
                if (pad_prev[q < 2 ? port_player[q] : q] & BTN_A) a_each[q]++;
        }
        RD32(QA_STATE + 0x220) = (u32)op_open | ((u32)wiz_player & 7u) << 1 | ((u32)menu_page & 0xFFu) << 8 | ((u32)menu_sel & 0xFFu) << 16 | (u32)(bind_on & 1) << 24 |
                                 (u32)(bind_drain & 1) << 25 | ((u32)wiz_player & 3u) << 26 | ((u32)wiz_sub & 0xFu) << 28;
        RD32(QA_STATE + 0x224) = ((u32)bind_begins & 0xFFu) | ((u32)bind_sets & 0xFFu) << 8 | ((u32)bind_last & 0xFu) << 16 |
                                 ((u32)wiz_starts & 0xFu) << 20 | ((u32)wiz_result & 7u) << 24 | ((u32)wiz_step & 0x1Fu) << 27;
        RD32(QA_STATE + 0x228) = (a_frames > 0xFFFu ? 0xFFFu : a_frames) | (stick_frames > 0xFFFu ? 0xFFFu : stick_frames) << 12 |
                                 (dpad_frames > 0xFFu ? 0xFFu : dpad_frames) << 24;
        // (ctrlfix 2026-11-28) rr_next = the match frames players 1, 2, 3, 4 held their N64 A (8 bits each, to 255); bs_tries
        //  bits 1-3 the CONTROLLER SETUP's player (1-4)
        RD32(QA_STATE + 0x240) = (a_each[0] > 0xFFu ? 0xFFu : a_each[0]) | (a_each[1] > 0xFFu ? 0xFFu : a_each[1]) << 8 |
                                 (a_each[2] > 0xFFu ? 0xFFu : a_each[2]) << 16 | (a_each[3] > 0xFFu ? 0xFFu : a_each[3]) << 24;
        (void)went;
    }
    plat_announce_qa(QA_STATE + 0x1C4);                // JR's, King's: bones, root x y z (+0x1C4.., +0x1D4..)
    {   // the last bad node itself, and the parent it named (a garbage parent: the tree's memory overwritten)
        u32 n = RD32(FLIGHT + 0x70);
        RD32(QA_STATE + 0x1E4) = n;
        RD32(QA_STATE + 0x1E8) = (GAME_PTR(n)) ? RD32(n) : 0;
    }
    {   // (the stories' page, tests: on, top, its rows' label / flags / alpha, the pictures made)
        u32 items = RD32(menu_record(SCR_CHAMPIONSHIP) + 0x14);
        RD32(QA_STATE + 0x300) = (u32)list_on | (u32)list_top << 8 | (u32)story_count() << 16;
        RD32(QA_STATE + 0x304) = items; RD32(QA_STATE + 0x308) = dbg_story_tex;
        for (u32 k = 0; k < 11 && GAME_PTR(items); k++) {
            u32 row = items + k * 0x88u;
            RD32(QA_STATE + 0x30C + 8u * k) = (u32)RD16(row + 0x60) << 16 | RD16(row + 0x4A);
            RD32(QA_STATE + 0x310 + 8u * k) = (u32)RD8(row + 0x56) << 24 | (u32)RD8(row + 0x57) << 16 | (u32)RD16(LABEL_ENTRY(LIST_LABEL0 + (int)k));
        }
    }
    // (the route, tests: where it's taking the game and the match's leaving -- a challenger's Rumble that went on, 2026-10-29)
    RD32(QA_STATE + 0x380) = (u32)goal | (u32)leave_fast << 8 | (u32)leave_asked << 16 | (u32)game_mode << 24;
    RD32(QA_STATE + 0x384) = (u32)goal_wait; RD32(QA_STATE + 0x388) = (u32)goal_frames;
    RD32(QA_STATE + 0x38C) = (u32)RD8(NM_MATCH_QUIT) | (u32)RD8(NM_MATCH_DONE) << 8 | (u32)RD8(NM_MATCH_FADING_IN) << 16 | (u32)(cont_player & 0xFF) << 24;
    RD32(QA_STATE + 0x390) = (u32)(u16)RDS16(NM_MATCH_LEAVE) | (u32)(u16)RDS16(NM_MATCH_PAUSED) << 16;
    RD32(QA_STATE + 0x394) = (u32)phase | (u32)rr_mode << 8 | (u32)lost_pending[0] << 16 | (u32)lost_pending[1] << 24;
    RD32(QA_STATE + 0x398) = (u32)RDS32(NM_MATCH_STATE); RD32(QA_STATE + 0x39C) = RD32(NM_MATCH_SCENE);
    RD32(QA_STATE + 0x3A0) = dbg_leave_retries; RD32(QA_STATE + 0x3A4) = dbg_menu_cam;
    { extern u32 dbg_zfill; RD32(QA_STATE + 0x3A8) = dbg_zfill; }   // (tron.c ann_zclear: the game's fill colour put back)
    { extern u32 dbg_jk_sounds; RD32(QA_STATE + 0x340) = dbg_jk_sounds; }   // (movex.c: Nash's jackknife's sounds read; + 0x3AC..0x3CF is media.c's sound log)
    RD32(QA_STATE + 0x3E0) = (u32)roster_pages_n;      // (the select's pages, where they are: the mod's memory is
    RD32(QA_STATE + 0x3E4) = (u32)roster_pages_tab;    //  placed when it's loaded -- qa\pages_dump.py)
    RD32(QA_STATE + 0x3E8) = (u32)roster_pages_flags;
    RD32(QA_STATE + 0x04) = frame_no;
    RD32(QA_STATE + 0x08) = (u32)qa_stage;
    RD32(QA_STATE + 0x0C) = (u32)qa_done;
    if (qa_story) { extern u32 dbg_story_branch; RD32(QA_STATE + 0x0C) = story_active() ? 10000u + RD16(0x80097ED4u) * 100u + (RD16(0x80097ED6u) & 0xFFu) : 0u; }
    RD32(QA_STATE + 0x10) = RD32(NM_MODE);
    RD32(QA_STATE + 0x14) = (u32)RDS16(NM_SCREEN);
    RD32(QA_STATE + 0x18) = RD16(NM_MATCH_FRAMES);
    RD32(QA_STATE + 0x1C) = RD32(NM_MATCH_STATE);
    RD32(QA_STATE + 0x20) = RD32(NM_ENTRANCE_STEP);
    { extern int arena_current(void); RD32(QA_STATE + 0x24) = (u32)arena_current(); }   // (the venue; an arena of ours 10 + k: arena.c)
    RD32(QA_STATE + 0x28) = RD32(NM_MATCH_FLAGS);
    RD32(QA_STATE + 0x2C) = (u32)rr_clock();
    if (!qa_story && RDS16(NM_SCREEN) == 42 && RDS32(NM_ENTRANCE_STEP) >= 1 && RDS32(NM_ENTRANCE_STEP) <= 29) { extern u32 tron_qa(void); RD32(QA_STATE + 0x230) = tron_qa(); }   // (the Titantron in the entrances: state.csv's rr_put_out = the video picked, rr_kept_out = its mode | music << 4 | entrant << 8)
    if (qa_story && rr_mode == RR_OFF) { extern u32 dbg_story_branch; RD32(QA_STATE + 0x2C) = dbg_story_branch; }
    // (champloss: the game's own story -- "matches" = 20000 + its node * 100 + its phase (0x80097ED6), "clock" = the matches
    //  qa_st_result ended | the ones lost << 8 | the retries used (0x80097ED3) << 16)
    if (qa_st_result && !story_active()) {
        extern u32 dbg_qa_st_lost;
        RD32(QA_STATE + 0x0C) = 20000u + RD16(0x80097ED4u) * 100u + (RD16(0x80097ED6u) & 0xFFu);
        RD32(QA_STATE + 0x2C) = (u32)qa_st_matches | (dbg_qa_st_lost & 0xFFu) << 8 | (u32)RD8(0x80097ED3u) << 16 |
                                (qa_st_end & 0x3Fu) << 24;   // (storyloop: phase 11's card entries | 0x10 0x6D | 0x20 No)
    }
    int n = nm_slots();
    RD32(QA_STATE + 0x30) = (u32)n;
    // the scene's matrices that went bad (gameplay.c scene_world): how many, whose the last was, its frame
    RD32(QA_STATE + 0x34) = RD32(FLIGHT + 0x6C);
    RD32(QA_STATE + 0x38) = plat_announce_owner(RD32(FLIGHT + 0x70));
    RD32(QA_STATE + 0x3C) = RD32(FLIGHT + 0x74);
    for (int s = 0; s < NM_SLOTS_MAX; s++) {
        u32 q = QA_STATE + 0x40u + 0x40u * (u32)s, w = W(s);
        if (s >= n) { for (u32 k = 0; k < 0x40; k += 4) RD32(q + k) = 0; continue; }
        RD32(q + 0x00) = RD16(w + 0x98) | (RD32(NM_SLOT_COSTUME + 4u * (u32)s) & 0xFu) << 16;   // Superstar, costume
        RD32(q + 0x04) = RD32(NM_SLOT_PAD + 4u * (u32)s);                       // controller (0: CPU)
        RD32(q + 0x08) = RD32(w + 0xF4); RD32(q + 0x0C) = RD32(w + 0xF8); RD32(q + 0x10) = RD32(w + 0xFC);   // x y z
        RD32(q + 0x14) = (u32)RD16(w + 0xA6) | (u32)RD16(w + 0xA2) << 16;      // spirit (100: SPECIAL), stamina
        // (2026-11-12, work item "names4", noted by final081: W(s) is the wrestler record + 8, so W + 0x14 is the record's +0x1C, his
        //  PREVIOUS state, and W + 0x0C its +0x14, his state (tools/lift/fields.json Wrestler). state.csv calls the first
        //  "s<k>_state" and the second "s<k>_phase": the labels are kept, because 37 scenarios' checks (s0_phase == 72 in
        //  blocks_hogan, s1_state == 3 ...) were written against these values as they are, and their verdicts mean that.)
        RD32(q + 0x18) = (u32)RD16(w + 0x302) << 16 | (RD32(w + 0x14) & 0xFFFFu);  // the move he is in (the game's +0x30A = W + 0x302), "state" (his previous state)
        RD32(q + 0x1C) = RD32(w + 0x0C);                                         // "phase" (his state)
        RD32(q + 0x20) = (u32)RD16(w + 0x8C) | (u32)RD8(w + 0xE1) << 16 | (u32)RD8(w + 0x7A) << 24;
        RD32(q + 0x24) = RD32(NM_SLOT_ELIM_TIME + 4u * (u32)s);                 // eliminated at (-1: in)
        RD32(q + 0x28) = RD32(w + 0x104);                                        // facing
    }
    // (sameperson, QA qa_sameperson = picks + 1): the match's men -- a Royal Rumble's order (its list), else the match slots --
    // and every pair of them where the later one was drawn (past the picks), one person twice: lj_y = the draws' refusals the
    // old test let through (sp_caught) | such pairs << 16; lj_z = the men looked at | the picks << 16. Once a second of match.
    if (qa_tl_state) {   // (round 7: lj_q the lists built | teammates taken off << 16; lj_r strike lists holding the striker's partner)
        extern u32 dbg_tl_calls, dbg_tl_dropped, dbg_tl_partner;
        RD32(QA_STATE + 0x284) = (dbg_tl_calls & 0xFFFFu) | (dbg_tl_dropped & 0xFFFFu) << 16;
        RD32(QA_STATE + 0x288) = dbg_tl_partner;
    }
    { extern int qa_apron; extern void apron_audit_qa(u32 q); if (qa_apron) apron_audit_qa(QA_STATE); }   // (QA apronaudit: lj_s .. lj_x, teams.c)
    if (qa_sameperson > 0) {
        static u32 sp_pairs, sp_men;
        u16 mf = RD16(NM_MATCH_FRAMES);
        if (mf != 0xFFFF && mf % 60u == 30u) {
            static u16 ids[101];
            int m = 0, rumble = (RD32(NM_SEL_FLAGS) & 0x200u) || rr_mode != RR_OFF;
            if (rumble) { for (int i = 0; i < 101; i++) { u16 id = RD16(NM_RR_LIST + 2u * (u32)i) & 0x0FFFu; if (RD16(NM_RR_LIST + 2u * (u32)i) == 0xFFFF) break; if (id) ids[m++] = id; } }
            else                                       // (each slot's own record, +0xA0 his Superstar: every slot a match has -- a
                                                       //  Lumberjack match's 14 too; rc5 / rc6 read counts that stop at 2 / 4)
                for (int s = 0; s < NM_SLOTS_CAP; s++) { s16 id = RDS16(SIXA_80159990 + 0x358u * (u32)s + 0xA0u); if (id > 0 && id < 0x1000) ids[m++] = (u16)id; }
            u32 pairs = 0;
            for (int j = qa_sameperson - 1; j < m; j++) for (int i = 0; i < j; i++) if (same_person(ids[i], ids[j])) {
                pairs++;
                static int said;
                if (said < 6) {                    // (the log: which two)
                    said++; extern void removal_s(const char* s); extern void removal_who(u32 id); extern void removal_say(void);
                    removal_s("sameperson QA: one person twice -- "); removal_who(ids[i]); removal_s(" and "); removal_who(ids[j]); removal_say();
                }
            }
            sp_pairs = pairs; sp_men = (u32)m;
        }
        RD32(QA_STATE + 0x2A4) = (sp_caught & 0xFFFFu) | (sp_pairs & 0xFFFFu) << 16;
        RD32(QA_STATE + 0x2A8) = (sp_men & 0xFFFFu) | (u32)(qa_sameperson - 1) << 16;
    }
}
// (rumbleout, QA: qa_out_p1 / qa_out_p2) That many seconds into a Royal Rumble, the man controller 1 / 2 drives -- in it, free
// -- is put outside the ring on the floor, as qa_rr_out puts a CPU man out (z +-330, height 0, marked outside): under the
// Rumble's COUNT OUT Lose he is out, the game's own elimination of a player. Once a player a match.
static void qa_players_out_step(void) {
    static int done[2];
    static u16 last_fr;
    if (!(qa_out_p[0] || qa_out_p[1]) || !match_running() || !rr_live()) return;
    u16 fr = RD16(NM_MATCH_FRAMES);
    if (fr == 0xFFFFu) return;
    if (fr < last_fr) done[0] = done[1] = 0;              // (a new match)
    last_fr = fr;
    for (int p = 0; p < 2; p++) {
        if (!qa_out_p[p] || done[p] || fr < (u32)qa_out_p[p] * 60u) continue;
        for (int v = 0; v < nm_slots(); v++) {
            u32 vw = W(v);
            if (RDS32(NM_SLOT_PAD + 4u * (u32)v) != p + 1 || rr_absent(v) || RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)v) != -1 ||
                !qa_bs_free(vw, 0)) continue;
            float z = QA_F32(vw + 0xFC) < 0.0f ? -330.0f : 330.0f;
            QA_F32(vw + 0xFC) = z; QA_F32(vw + 0x120) = z;
            QA_F32(vw + 0xF8) = 0.0f; QA_F32(vw + 0x11C) = 0.0f;
            for (u32 k = 0x124; k <= 0x154; k += 12) { QA_F32(vw + k + 8) = z; QA_F32(vw + k + 4) = 0.0f; }
            RD16(vw + 0x7A) = 4;
            done[p] = 1;
            break;
        }
    }
}
// qa_mode 2: the single-player Royal Rumble, the arcade's own way (the championship list's Royal Rumble row,
// the Superstar picked on its select: qa_w1), free play. qa_ctl1 0: once the bell has gone the CPU fights for
// the player's Superstar (his slot's controller off and its CPU bit on, as an entrant's). The arcade's own
// logic runs it all; this only makes the choices a player would.
static void qa_rumble(void) {
    free_play = qa_rr_credits ? 0 : 1;               // (rumbleout, qa_rr_credits: the Rumble on credits, its CONTINUE? with Start)
#ifdef NM_SIX
    if (qa_ring()) RD8(SIX_RUMBLE_RING) = (u8)qa_ring();   // (before the set-up reads it)
#endif
    if (phase == ATTRACT && booted && on_title()) {
        active[0] = 1; active[1] = 0; port_player[0] = 0; port_player[1] = 1;
        if (qa_rr_credits) credits = qa_rr_credits;
        game_mode = GM_STORY; match_armed = 0;
        set_goal(G_STORY, 0);
        set_phase(PLAY);
        return;
    }
    if (phase != PLAY) return;
    // (rumbleout, qa_rr_credits: the player's CONTINUE? answered with Start every 2 s, as a player's -- a credit)
    { static int t; if (qa_rr_credits && cont_player == 0 && ++t % 120 == 0) qa_pad(BTN_START); }
    s16 scr = in_menus() ? RDS16(NM_SCREEN) : -1;
    if (scr == SCR_CHAMPIONSHIP && goal == G_NONE && !menus_loading() && scr_stable > 30 && rr_mode == RR_OFF && !rr_open_pending) {
        if (qa_last_frames > 0) {                                 // a Rumble over: back on the list
            qa_done++; qa_last_frames = 0; qa_stage = QA_TITLE;
            if (qa_matches > 0 && qa_done >= qa_matches) { if (!qa_quit_in) qa_quit_in = 900; return; }   // (15 s on the list: its shots)
        }
        rr_open_pending = 1;                                      // (the Royal Rumble row, as A on it)
    }
    if (is_select(scr) && rr_mode == RR_SELECT && qa_w[0] > 0 && qa_w[0] < 0x1000) auto_pick((u16)qa_w[0]);
    // (the results table after the Rumble: Next, as the player would -- a test waited there until its time ran out,
    //  never back on the list where it counts the match as done, 2026-11-06. Two seconds on it first: its shots.)
    if (scr == SCR_MATCH_RESULTS && qa_last_frames > 0 && scr_stable > 120 && inject_frames == 0 && (frame_no % 60u) == 0)
        inject_press(BTN_A);
    if (match_running() && rr_live()) {
        u16 fr = RD16(NM_MATCH_FRAMES);
        if (fr != 0xFFFF) qa_last_frames = fr;
        qa_stage = QA_MATCH;
        qa_players_out_step();                                    // (rumbleout: qa_out_p1 / qa_out_p2)
        // (rumblecrash, 2026-11-22: with player 1 at his controller -- qa_ctl1 1, a played Rumble -- his man stays his, and
        //  qa_rr_out still puts the CPU's men out so the Rumble reaches its decision in a test's time: the put-out below
        //  passes over every controller's slot. With qa_ctl1 0 all of this is as it was.)
        if ((qa_ctl[0] == 0 || qa_rr_out > 0) && fr != 0xFFFF && fr > 60) {
            // (his slot as found while he was still the player's: once the CPU fights for him he isn't, to
            // rr_player_slot)
            static int qa_pslot = -1;
            int s = -1;
            if (qa_ctl[0] == 0) {
                s = rr_player_slot();
                if (s >= 0) qa_pslot = s; else s = qa_pslot;
                if (s >= 0) { RDS32(NM_SLOT_PAD + 4u * (u32)s) = 0; RD8(W(s) + 0xE1) |= 0x08; }
                if (s >= 0 && qa_bs) qa_bs_frame(s);
            }
            // (QA, qa_rr_out: eliminations without waiting for the CPU's -- a CPU Superstar standing in the ring put
            // outside it, where the Rumble's count-out rule has him out: the game's own elimination)
            static int qa_out_wait;
            if (qa_rr_out > 0 && RD16(NM_MATCH_FRAMES) != 0xFFFFu && RD16(NM_MATCH_FRAMES) >= (u32)qa_rr_out_after * 60u
                && ++qa_out_wait >= qa_rr_out * 60) {
                for (int v = 0; v < nm_slots(); v++) {
                    u32 vw = W(v);
                    if (v == s || RDS32(NM_SLOT_PAD + 4u * (u32)v) != 0 || RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)v) != -1 || !qa_bs_free(vw, 0)) continue;
                    // (on the floor past the apron -- z ±330, height 0, +0x7A "outside" (4) -- where a man thrown out
                    // lands. Until 2026-11-06 he was put at z ±260 and left at the ring's height, 90, still marked in
                    // the ring: the game went on treating him so, and he walked off along that line out through the
                    // barricade and the crowd -- in the six-slot game as in the 32-slot: a test artifact, seen by the
                    // user in a QA window. +0xF4/+0xF8/+0xFC his place, +0x118.. its last copy, +0x124..+0x154 his
                    // joints: x, y, z each.)
                    float z = QA_F32(vw + 0xFC) < 0.0f ? -330.0f : 330.0f;
                    QA_F32(vw + 0xFC) = z; QA_F32(vw + 0x120) = z;
                    QA_F32(vw + 0xF8) = 0.0f; QA_F32(vw + 0x11C) = 0.0f;
                    for (u32 k = 0x124; k <= 0x154; k += 12) { QA_F32(vw + k + 8) = z; QA_F32(vw + k + 4) = 0.0f; }
                    RD16(vw + 0x7A) = 4;   // (as the floor-brawl hook above does, which met the same walk at height 90)
                    qa_out_wait = 0; qa_rr_outs++;
                    break;
                }
            }
        }
    }
}
// qa_story (QA mode off: the arcade as it is): 4 (with 2) -- the game's own World Heavyweight story instead of
// ours (the game's own, to compare); 2 -- in free play, one player started on the title, the cursor put
// on the championship list's Custom Story row and (2 s later) the row chosen, as a player's A would, once; the
// Superstar Select left to the pads (or qa_w1 picked); back on the list after it, the game quits. 1 -- in a
// story of ours, the CPU plays the player's Superstar from the bell (his slot's controller off, its CPU bit on),
// so its matches end by themselves (and A for the replay after). state.csv: "matches" = 10000 + the node * 100 + the engine's phase while a
// story of ours runs; "clock" = the branch it took last (story.c), -1 none yet.
// qa_st_result (champloss, 2026-11-28): in the game's own story (Story Mode, no story of ours), each match ended for the
// player 15 s in, the way a story script's "end" does it (story.c story_match_frame, proved in the rig): the loser's record
// +0x00 = the winner's slot, his +0x94 |= 0x08 (pinned) -- the game's own replay, results and branch follow. Bit 0 on; bit
// 1 + k set: the k-th match (from 0) lost by the player (slot 0), clear: won. The other side: slot 2 in a match of four
// (the tag team's: partners are slots 0 / 1), else slot 1.
// (storyloop: the player's slot is the one controller 1 drives as the match begins -- slot 2 in a handicap match whose
//  parts put him last; 0 when none is seen -- and the other side the first slot not his partner's: in a match of four
//  0 / 1 and 2 / 3 are the teams)
static void qa_st_force_frame(void) {
    static int live, done, ps;
    if (!qa_st_result || story_active() || RD8(NM_CHAMP_CONTEXT) != CONTEXT_CHAMPIONSHIP) { live = 0; return; }
    // (a match: the game's mode -2, or -9 -- node 4's "No Tag Format" tag match runs in -9, seen in the first run)
    s32 md = RDS32(NM_MODE);
    if ((md != -2 && md != -9) || RD16(NM_MATCH_FRAMES) == 0xFFFF) { live = 0; return; }
    if (!live) { live = 1; done = 0; ps = -1; }
    if (ps < 0 && RD16(NM_MATCH_FRAMES) <= 30)       // (before qa_story 1 hands his slot to the CPU, at frame 30)
        for (int s = 0; s < nm_slots() && s < 4; s++) if (RDS32(NM_SLOT_PAD + 4u * (u32)s) == 1) { ps = s; break; }
    static int over;                 // (its replay, which waits for a player's A: A every 2 s, as qa_story's for mode -2)
    if (RDS32(NM_MATCH_STATE) == 4) { if (++over >= 120 && over % 60 == 0 && inject_frames == 0) inject_press(BTN_A); } else over = 0;
    if (done || RD16(NM_MATCH_FRAMES) < 15u * 60u || RDS32(NM_MATCH_STATE) != 2) return;
    int lose = (qa_st_result >> (1 + (qa_st_matches & 15))) & 1;
    int me = ps < 0 ? 0 : ps, opp = -1;
    for (int s = 0; s < nm_slots() && s < 4 && opp < 0; s++)
        if (s != me && !(nm_slots() >= 4 && (s >> 1) == (me >> 1))) opp = s;
    if (opp < 0) opp = me == 0 ? 1 : 0;
    int ls = lose ? me : opp, ws = lose ? opp : me;
    u32 tb = W(ls) - 8u;
    RDS32(tb + 0x00u) = ws;
    RD16(tb + 0x94u) |= 0x0008u;
    if (lose) dbg_qa_st_lost |= 1u << (qa_st_matches & 31);
    qa_st_matches++;
    done = 1;
}
// (storyloop: the game's own story's card, each frame with qa_st_result -- qa_st_no answers its Retry? (phase 6) No: DOWN 2 s
//  on, as a player's, which flips the choice (text_box_state 0x801066D8 off 0), the driver's A after that; and the end of a
//  won story counted -- the card's entries at phase 11 (qa_st_end & 15: one, never round again) and sequence 0x6D, the
//  game's ending (0x10). state.csv's clock bits 24..29.)
static void qa_st_card_frame(void) {
    static int t, on11;
    if (!qa_st_result || story_active()) { t = 0; on11 = 0; return; }
    int card = in_menus() && RDS16(NM_SCREEN) == SCR_STORY_CARD;
    u16 ph = RD16(0x80097ED6u);
    if (card && ph == 11) { if (!on11 && (qa_st_end & 15u) < 15u) qa_st_end++; on11 = 1; } else if (!card) on11 = 0;
    if (ph == 11 && RDS32(NM_SCENE_STEP) == 0x6D) qa_st_end |= 0x10u;
    if (!qa_st_no || !card || ph != 6) { t = 0; return; }
    if (RD32(0x801066D8u) != 0) { qa_st_end |= 0x20u; return; }      // (No chosen: the driver's A takes it)
    if (++t >= 120 && t % 30 == 0 && qa_pad_frames[0] == 0) qa_pad(BTN_DD);
}
static void qa_op_frame(void);
static void qa_story_frame(void) {
    static int opened, left, wait, over, page_a, again;
    qa_st_force_frame();                             // (Arcade's: the game's own story's results forced -- champloss)
    qa_st_card_frame();                              // (and its card: Retry? No, the end counted -- storyloop)
    if (!qa_story) return;
    // (qa_p2_after_op: after the operator action's reset, a second game started the same way -- nothing more driven
    // in it but player 2's Start)
    if ((qa_story & 2) && qa_p2_after_op && dbg_op_done && !again && phase == ATTRACT && booted && on_title()) { opened = 0; again = 1; }
    if (again && opened) return;
    if ((qa_story & 2) && phase == ATTRACT && booted && on_title() && !opened) {
        active[0] = 1; active[1] = 0; port_player[0] = 0; port_player[1] = 1;
        game_mode = GM_STORY; match_armed = 0;
        set_goal(G_STORY, 0);
        set_phase(PLAY);
        if (again) opened = 1;
        return;
    }
    if (phase != PLAY) return;
    s16 scr = in_menus() ? RDS16(NM_SCREEN) : -1;
    if (opened && scr != SCR_CHAMPIONSHIP) left = 1;
    if ((qa_story & 2) && scr == SCR_CHAMPIONSHIP && goal == G_NONE && !menus_loading() && !custom_launch && !story_active()) {
        if (opened) { if (left && scr_stable > 120 && !qa_quit_in && !qa_p2_after_op) qa_quit_in = 120; }
        else if (scr_stable > 90 && ((qa_story & 4) || custom_row_on())) {
            RD8(menu_record(SCR_CHAMPIONSHIP) + 5) = (qa_story & 4) ? (u8)qa_st_row : CHAMP_CUSTOM_ROW;   // (4: World Heavyweight, or qa_st_row's)
            if (++wait > 120) { opened = 1; if (qa_story & 4) inject_press(BTN_A); else custom_open_pending = 1; }
        }
    }
    { static int lw; if ((qa_story & 2) && scr == SCR_CHAMPIONSHIP && list_on && !menus_loading()) { if (++lw == 150 && !(qa_story & 8)) list_pick_pending = list_top; } else lw = 0; }   // (8: left on it)
    if ((qa_story & 2) && is_select(scr) && (story_active() || (qa_story & 4)) && qa_w[0] > 0 && qa_w[0] < 0x1000) auto_pick((u16)qa_w[0]);
    int ours = story_active() || (qa_story & 4);
    if ((qa_story & 1) && !qa_st_p1 && ours && match_running() && RD16(NM_MATCH_FRAMES) != 0xFFFF && RD16(NM_MATCH_FRAMES) > 30)   // (qa_st_p1: player 1 keeps his controller)
        for (int sl = 0; sl < 4; sl++) {
            s32 pad = RDS32(NM_SLOT_PAD + 4u * (u32)sl);
            if (pad == 1 || pad == 2) { RDS32(NM_SLOT_PAD + 4u * (u32)sl) = 0; RD8(W(sl) + 0xE1) |= 0x08; }
        }
    // (and its replay, which loops until a player's A: A every second, after two)
    if ((qa_story & 1) && ours && match_running() && RDS32(NM_MATCH_STATE) == 4) {
        if (++over >= 120 && over % 60 == 0 && inject_frames == 0) inject_press(BTN_A);
    } else over = 0;
    // (and the story's pages that wait for one: the match's results (Next), anything else that stays up 10 s --
    // the rules and the match card go on by themselves; a chapter card waits for Continue: on it 10 s, A)
    if ((qa_story & 1) && ours && in_menus() && !menus_loading() && scr != SCR_RULES &&
        scr != SCR_VS && !is_select(scr) && scr != SCR_CHAMPIONSHIP && scr != SCR_MATCH &&
        scr_stable > (scr == SCR_RESULTS ? 180 : 600)) {
        if (++page_a % 40 == 0 && inject_frames == 0) inject_press(BTN_A);
    } else page_a = 0;
    qa_op_frame();                                   // (an operator action in a story's match, qa_op)
    if (qa_quit_in > 0 && --qa_quit_in == 0) plat_quit();
}
// qa_versus (QA mode off: the arcade as it is; free play): one player's Versus, driven the way a player would -- presses
// on player 1's controller as the controller read them (qa_pad), so the arcade's own handling sees them. One player
// started on the title; on the championship list the cursor put on Survival, then DOWN (to the Versus row by its own
// link) and A; on Versus's MATCH page A (Single Match: the PLAYER page passed by itself, 1P vs CPU), A on ARENA, Start on
// RULES; at the Superstar Select qa_w1 for the player and qa_w2 for the CPU (auto_pick); the match card's A; in the match
// the CPU plays the player's Superstar too after qa_versus seconds (his slot's controller off, its CPU bit on), so it
// ends by itself; A through its replay; Next on the results. Back on the MATCH page 10 s, B; on the list 10 s, the game
// quits. state.csv: bs_tries = the list's cursor + 100 x its rows, bs_grabs = sp_versus | game_mode << 4 | goal << 8,
// bs_step = the driver's step (below).
static void qa_versus_frame(void) {
    static int over, quit_in;
    if (!qa_versus) return;
    free_play = 1;
    if (quit_in > 0 && --quit_in == 0) plat_quit();
    if (qv_step == QV_TITLE) {
        if (phase == ATTRACT && booted && on_title()) {
            active[0] = 1; active[1] = 0; port_player[0] = 0; port_player[1] = 1;
            game_mode = GM_STORY; match_armed = 0;
            set_goal(G_STORY, 0);
            set_phase(PLAY);
            qv_step = QV_LIST;
        }
        return;
    }
    if (phase != PLAY || qa_pad_frames[0] > 0 || qa_pad_frames[1] > 0 || inject_frames > 0) return;
    if (qv_wait > 0) { qv_wait--; return; }
    s16 scr = in_menus() ? RDS16(NM_SCREEN) : -1;
    int still = goal == G_NONE && !menus_loading();
    u32 champ = menu_record(SCR_CHAMPIONSHIP);
    switch (qv_step) {
    case QV_LIST:     // (on the list a moment: its shots)
        if (scr == SCR_CHAMPIONSHIP && still && scr_stable > 150) { RD8(champ + 5) = CHAMP_SURV_ROW; qv_step = QV_DOWN; qv_wait = 60; }
        break;
    case QV_DOWN:
        qa_pad(BTN_DD); qv_step = QV_ROW; qv_wait = 90;
        break;
    case QV_ROW:      // (the cursor where DOWN from Survival took it: the Versus row)
        if (qv_cursor_down < 0) qv_cursor_down = RD8(champ + 5);
        if (RD8(champ + 5) != CHAMP_VERSUS_ROW) RD8(champ + 5) = CHAMP_VERSUS_ROW;
        qa_pad(BTN_A); qv_step = QV_MATCH; qv_wait = 60;
        break;
    case QV_MATCH:
        // (qa_reg 16384, lumberjack2: Arcade's Lumberjack Match row -- the cursor on Ladder Match, DOWN (the page's own link),
        //  where it landed kept (dbg_lj_nav bits 8-11), then A on it)
        // (survivor round 3, qa_sv_menu 2: Arcade's Survivor Series row -- the cursor on Lumberjack Match, DOWN (where it landed:
        //  dbg_sv_nav bits 12-15), a moment on it (its shot), then A)
        if (qa_sv_menu == 2 && scr == SCR_EXHIBITION && still && exh_rows_in() && scr_stable > 180 && sv_row_shown) {
            static int ak;
            u32 rec = menu_record(SCR_EXHIBITION);
            if (ak == 0) { RD8(rec + 5) = (u8)EXH_LJ_ROW; ak = 1; qv_wait = 60; }
            else if (ak == 1) { qa_pad(BTN_DD); ak = 2; qv_wait = 40; }
            else if (ak == 2) { dbg_sv_nav = (dbg_sv_nav & ~0xF000u) | (u32)(RD8(rec + 5) & 0xF) << 12; ak = 3; qv_wait = 150; }
            else { RD8(rec + 5) = (u8)EXH_SV_ROW; qa_pad(qa_m7_btn()); ak = 0; qv_step = QV_ARENA; qv_wait = 60; }   // (svladder: qa_m7_key's press)
            break;
        }
        if ((qa_reg & 16384) && scr == SCR_EXHIBITION && still && exh_rows_in() && scr_stable > 180 && lj_row_shown) {
            static int lk;
            u32 rec = menu_record(SCR_EXHIBITION);
            if (lk == 0) { RD8(rec + 5) = EXH_LADDER_ROW; lk = 1; qv_wait = 30; }
            else if (lk == 1) { qa_pad(BTN_DD); lk = 2; qv_wait = 40; }
            else if (lk == 2) { dbg_lj_nav |= (u32)(RD8(rec + 5) & 0xF) << 8; lk = 3; qv_wait = 120; }
            else { RD8(rec + 5) = (u8)EXH_LJ_ROW; qa_pad(qa_m7_btn()); lk = 0; qv_step = QV_ARENA; qv_wait = 60; }   // (svladder: qa_m7_key's press)
            break;
        }
        // (svladder, qa_m7_row 3: the Ladder Match row with qa_m7_key's press -- Ladder Match's own MATCH page, then its first row)
        if (qa_m7_row == 3 && scr == SCR_EXHIBITION && still && exh_rows_in() && scr_stable > 180 && exh_is_exhibition()) {
            RD8(menu_record(SCR_EXHIBITION) + 5) = EXH_LADDER_ROW; qa_pad(qa_m7_btn()); qv_step = QV_ARENA; qv_wait = 60; break;
        }
        if (scr == SCR_EXHIBITION && still && exh_rows_in() && scr_stable > 180) { RD8(menu_record(SCR_EXHIBITION) + 5) = 0; qa_pad(BTN_A); qv_step = QV_ARENA; qv_wait = 60; }
        break;
    case QV_ARENA:
        // (svladder: Ladder Match's own MATCH page, after the Ladder row -- A on its first row; RULES straight after L)
        if (scr == SCR_EXHIBITION && still && exh_rows_in() && scr_stable > 180 && !exh_is_exhibition()) {
            RD8(menu_record(SCR_EXHIBITION) + 5) = 0; qa_pad(BTN_A); qv_wait = 60; break;
        }
        if ((scr == SCR_RULES || scr == 12) && still && scr_stable > 120) { qv_step = QV_RULES; break; }
        if (scr == SCR_ARENA && still && scr_stable > 120) {
            extern int arena_page_at_arenas(void);
            int sub = arena_page_at_arenas();
            qa_pad(BTN_A);
            if (sub) qv_step = QV_RULES;
            qv_wait = 60;
        }
        break;
    case QV_RULES:
        if ((scr == SCR_RULES || (qa_m7_key == 2 && scr == 12)) && still && scr_stable > 120) { qa_pad(BTN_START); qv_step = QV_PICK1; qv_wait = 60; }
        break;
    case QV_PICK1:    // (the player's box, then the CPU's -- both picked on controller 1, the game's 1P vs CPU)
        if (qv_round == 1) { qv_step = QV_PICK2; break; }
        if (is_select(scr) && still && scr_stable > 60 && qv_random > 0) { qa_pad(BTN_CU); qv_random--; qv_wait = 90; break; }   // (qa_variant & 8)
        if (is_select(scr) && still && scr_stable > 60 && auto_pick_c((u16)qa_w[0], qa_variant ? qa_c[0] : -1, -1) == 1) { qv_step = QV_PICK2; qv_wait = 60; }
        break;
    case QV_PICK2:
        if (is_select(scr) && still && qv_round == 1 && (qa_variant & 2)) {   // (QA qa_variant & 2: the challenge's picks, each on
            static int r1_pl;                                                 //  his own controller: qa_w1 then qa_w2, costumes too)
            if (r1_pl < 2 && auto_pick_c((u16)qa_w[r1_pl], qa_c[r1_pl], r1_pl) == 1) r1_pl++;
        }
        else if (is_select(scr) && still && qv_round == 1) { static int t; if (++t % 2) qa_pad(BTN_A); else qa_pad2(BTN_A); qv_wait = 45; }   // (the challenge: each picks)
        else if (is_select(scr) && still) {   // (survivor: a tag match's four -- the next of the scenario's men by the picks placed)
            int made = RDS32(0x800BD948u), k = survivor_armed() && made >= 1 && made <= 3 ? made : 1;
            auto_pick_c((u16)qa_w[k], qa_variant ? qa_c[k & 1] : -1, -1);
        }
        else if (scr == SCR_VS && still && scr_stable > 180) inject_press(BTN_A);
        else if (match_running()) { qv_step = QV_FIGHT; over = 0; }
        break;
    case QV_FIGHT:
        // (qa_versus_p2: player 2's Start 10 s into single player's match -- the challenger)
        if (qa_versus_p2 && qv_round == 0 && !active[1] && match_running() && RD16(NM_MATCH_FRAMES) != 0xFFFF && RD16(NM_MATCH_FRAMES) > 600) qv_p2_start = 1;
        if (!qa_sv_p1 && match_running() && RD16(NM_MATCH_FRAMES) != 0xFFFF && RD16(NM_MATCH_FRAMES) > (u32)qa_versus * 60u && !(qa_versus_p2 && qv_round == 0))   // (survivor: not a player-1 run)
            for (int sl = 0; sl < 4; sl++) {
                s32 pad = RDS32(NM_SLOT_PAD + 4u * (u32)sl);
                if (pad == 1 || pad == 2) { RDS32(NM_SLOT_PAD + 4u * (u32)sl) = 0; RD8(W(sl) + 0xE1) |= 0x08; }
            }
        // (its replay loops until a player's A: A every second, after two)
        if (match_running() && RDS32(NM_MATCH_STATE) == 4) { if (++over >= 120 && over % 60 == 0) qa_pad(BTN_A); }
        else over = 0;
        if (in_menus() && scr != SCR_MATCH && !match_running()) qv_step = QV_AFTER;
        break;
    case QV_AFTER:    // (the results: Next; then the MATCH page again)
        if ((scr == SCR_MATCH_RESULTS || scr == SCR_RESULTS) && still && scr_stable > 180) {   // (a singles' Next / Rematch: 29)
            u32 rec = menu_record(scr), items = RD32(rec + 0x14);
            for (int i = 0; i < 8 && GAME_PTR(items); i++) {
                u32 def = RD32(items + (u32)i * 0x88u + 0x64);
                if (def_ptr(def) && RD16(def + 0x12) == ACT_RESULTS_NEXT) RD8(rec + 5) = (u8)i;
            }
            qa_pad(BTN_A); qv_wait = 120;
        } else if (scr == SCR_EXHIBITION && still && challenge_on && qv_round == 0 && scr_stable > 120) { qv_round = 1; qv_step = QV_MATCH; }
        else if (scr == SCR_EXHIBITION && still && !challenge_on && scr_stable > 600) { qa_pad(BTN_B); qv_step = QV_BACK; qv_wait = 60; }
        else if (match_running() && RDS32(NM_MATCH_STATE) == 4 && scr_stable > 120) qa_pad(BTN_A);
        break;
    case QV_BACK:
        if (scr == SCR_CHAMPIONSHIP && still) qv_step = QV_LIST2;
        break;
    case QV_LIST2:
        if (scr == SCR_CHAMPIONSHIP && still && scr_stable > 600) { qv_step = QV_DONE; quit_in = 60; }
        break;
    }
}
// qa_reg (QA, Regular mode -- 2026-11-07, the two modes' phase 1): Regular's own title and menus driven the way a player
// would, each press keyed to the screen it is meant for (the plain game's start-up time moves by tens of seconds from
// run to run, so presses on a clock miss -- discovery's QA notes). Presses go to the game's controller 1 as the
// controller read gives it (inject_press / qa_pad, pads_out): this rig's own controller holds player 1, so a scripted
// virtual pad couldn't press Start on the title. Bits:
//   1  the boot left to play as the game's (legal page, logos, intro movie); 2 s after the title is up, Start; the
//      main menu (the Rumble Pak notice first) -- Start again every 5 s while still on the title;
//   2  on the main menu 3 s, F2 opened on GAME SETTINGS for 5 s, then EXIT WITHOUT SAVING (its settings read again:
//      the running mode must stay as latched);
//   4  an Exhibition singles match through the game's own pages: Multi Play's Exhibition, MATCH Single Match, PLAYER
//      1P vs CPU, ARENA as the page has it, RULES Start (on past BELT), the Superstar Select qa_w1 for the player then
//      qa_w2 for the CPU (auto_pick), the match card's A; 20 s into the match the CPU plays the player's Superstar too
//      (his controller off, his CPU bit on) so it ends by itself; A through its replay; Next on the results;
//   8  once done, the game quits 10 s later.
// 32768 (with 4) Multi Play's Guest Referee instead of Exhibition (guestref, 2026-11-22): its MATCH page's first row, Single
//      Match (kind 0x81: the two and a guest referee), the PLAYER page's row with controller 1 on slot 0 and the computer
//      on slot 1 and on the referee (slot 2), the select's picks as 4's then the box along; the rest as 4 -- 20 s in, the
//      CPU plays the player's man too, so all three are the computer's.
//  16  (instead of 4) a story of ours from the championship list (W5): Single Play, Championship, the Custom Story row
//      (UP from World Heavyweight -- the row's own link), A; on the stories' list A (the first); the select qa_w1; the
//      story's pages A every 5 s; its match as 4's (the CPU plays him after 20 s, A through the replay);
//  32  in the match (4 or 16), 20 s in: F2's QUIT MATCH (W8) instead of the CPU playing it out;
//  64  done: 3 s later F2's RESET TO TITLE (W8); done again on the title;
// 128  on the ARENA page (4): DOWN twelve times before A -- past the page's ten rows, to one of the mod's arenas (W6).
// state.csv (with qa_modes): bs_grabs = the step below (qa_state).
// (lumberjack2, 2026-11-21) The select's second pick, then any more it asks for, as a player would make them on controller 1:
// a triple threat's third and a tag match's third and fourth (qa_w3, qa_w4), then a Lumberjack match's lumberjacks picked
// by the player (qa_lj_w1..4, then the box under the cursor, or the next one along if that one's taken). 1: busy here.
static int sel_picked(void) {                    // (the picks made: the select's records with a Superstar)
    int n = 0;
    for (u32 i = 0; i < 50; i++) { u16 id = RD16(NM_SEL_REC + i * NM_SEL_REC_SIZE); if (id && id < 0x1000) n++; }
    return n;
}
static int qr_pick_more(void) {
    static int stage, tries, had;
    if (stage == 0) { if (auto_pick((u16)qa_w[1]) == 1) { stage = 1; tries = 0; had = -1; qr_wait = 60; } return 1; }
    // (the game's own count of picks placed, s32 picks_placed 0x800BD948: the select's 50 records keep older picks past it --
    //  b5's select run counted those and took every pick as "any box")
    int made = RDS32(0x800BD948u);
    if (made < 0 || made > 50) made = sel_picked();
    if (made != had) { had = made; tries = 0; pick_steps = 0; }   // (a new pick: auto_pick's own count of presses from 0)
    int e = made - 2, want = 0;                  // (the extra pick's place: 0 the first after the two)
    int comp_extra = lumberjack_armed() ? lumberjack_competitors() - 2 : survivor_armed() ? 2 : 0;   // (survivor: the tag match's four)
    if (e < 0) e = 0;
    if (e < comp_extra) want = qa_w[2 + e];
    else if (e - comp_extra < 4) want = qa_lj_w[e - comp_extra];
    if (want > 0) { int r = auto_pick((u16)want); if (r >= 0) return 1; }   // (-1: not on the pages -- any box, below)
    if (++tries % 60 == 1) inject_press(BTN_DR);                           // (the next box along ...)
    else if (tries % 60 == 30) inject_press(BTN_A);                        // (... picked)
    return 1;
}
static void qa_regular_rumble(void);
static void qa_regular_frame(void) {
    static int over, quit_in, f2_frames;
    if (quit_in > 0 && --quit_in == 0) plat_quit();
    if (qa_pad_frames[0] > 0 || inject_frames > 0) return;      // (the last press still going)
    if (qr_wait > 0) { qr_wait--; return; }
    s16 scr = in_menus() ? RDS16(NM_SCREEN) : -1;
    int still = !menus_loading();
    int main_page = scr == SCR_MULTIPLAY || scr == SCR_SINGLEPLAY || scr == SCR_COMMISSIONER;
    switch (qr_step) {
    case QR_BOOT:
        if (on_title() && scr_stable > 120) { inject_press(BTN_START); qr_step = QR_TITLE; qr_wait = 60; }
        break;
    case QR_TITLE:
        if (main_page) qr_step = QR_MAIN;
        else if (on_title() && scr_stable > 300) { inject_press(BTN_START); qr_wait = 60; }
        break;
    case QR_MAIN:
        if (!main_page || !still || scr_stable < 180) break;
        if (qa_reg & 2) { menu_open(); menu_page = PG_GAME; menu_sel = 0; menu_top = 0; f2_frames = 0; qr_step = QR_F2; }
        else qr_step = QR_MULTI;
        break;
    case QR_F2:
        if (!op_open) { qr_step = QR_MULTI; break; }
        if (++f2_frames >= 300) { menu_action(ACT_EXIT); qr_step = QR_MULTI; qr_wait = 120; }
        break;
    case QR_MULTI:
        if (qa_reg & 1024) { qr_step = QR_OPT_PAGE; break; }          // (W8: RESET TO TITLE from the OPTIONS page)
        if (qa_reg & 16) { qr_step = QR_SP_PAGE; break; }
        if (qa_reg & 256) { qr_step = QR_RR_PAGES; break; }             // (a Rumble from Multi Play: W10, qa_regular_rumble)
        if (!(qa_reg & 4)) { qr_step = QR_DONE; break; }
        // (16384, ljround8: the Lumberjack Match row on Multi Play as a player gets to it -- the cursor on Ironman Match (a
        //  moment: its shot, the row below it not lit), DOWN (the page's own link; where it landed: dbg_lj_nav bits 0-3), a
        //  moment on it (its shot), then A)
        // (survivor round 3, qa_sv_menu 1: the Survivor Series row as a player gets to it -- the cursor on Lumberjack Match (its
        //  shot), DOWN (the page's own link: where it landed, dbg_sv_nav bits 0-3), a moment on it (its shot), then A)
        if (qa_sv_menu == 1 && scr == SCR_MULTIPLAY && still && scr_stable > 60 && mp_sv_row >= 0) {
            static int sk;
            u32 rec = menu_record(SCR_MULTIPLAY);
            switch (sk) {
            case 0: RD8(rec + 5) = (u8)mp_lj_row; sk = 1; qr_wait = 150; break;
            case 1: qa_pad(BTN_DD); sk = 2; qr_wait = 60; break;
            case 2: dbg_sv_nav = (dbg_sv_nav & ~0xFu) | (RD8(rec + 5) & 0xFu); sk = 3; qr_wait = 150; break;
            default: sk = 0; RD8(rec + 5) = (u8)mp_sv_row; qa_pad(BTN_A); qr_step = QR_MATCHPAGE; qr_wait = 60; break;
            }
            break;
        }
        if ((qa_reg & 16384) && scr == SCR_MULTIPLAY && still && scr_stable > 60 && mp_lj_row >= 0) {
            static int mk;
            u32 rec = menu_record(SCR_MULTIPLAY);
            switch (mk) {
            case 0: RD8(rec + 5) = (u8)(mp_lj_row - 1); mk = 1; qr_wait = 200; break;   // (the row above it: Ironman Match)
            case 1: qa_pad(BTN_DD); mk = 2; qr_wait = 60; break;
            case 2: dbg_lj_nav = (dbg_lj_nav & ~0xFu) | (RD8(rec + 5) & 0xFu); mk = 3; qr_wait = 200; break;
            default: mk = 0; qa_pad(BTN_A); qr_step = QR_MATCHPAGE; qr_wait = 60; break;
            }
            break;
        }
        if (scr == SCR_MULTIPLAY && still && scr_stable > 60) {
            // (Exhibition; with 32768 -- guestref, 2026-11-22 -- Guest Referee, Multi Play's fifth item: its sub-headers
            //  run exhibition / royal rumble / pay per view / king of the ring / guest referee / ladder match / ironman
            //  match, mod/NOTES.md; its MATCH page is the menus' context 4, where Single Match makes the kind 0x81)
            RD8(menu_record(SCR_MULTIPLAY) + 5) = (qa_reg & 32768) ? 4 : 0;
            inject_press(BTN_A); qr_step = QR_MATCHPAGE; qr_wait = 60;
        } else if (scr == SCR_SINGLEPLAY && still && scr_stable > 60) { qa_pad(BTN_DL); qr_wait = 90; }   // (Multi Play: the page before)
        break;
    case QR_MATCHPAGE:
        // (ljmenu10, qa_lj_menu + 16: first the page walked, for its pictures frame by frame -- the cursor DOWN over every row
        //  and UP again, B back to Multi Play, Exhibition's own page opened (its rows the game's again: the page's list given
        //  back) and left, the Lumberjack row chosen again -- then on as below)
        if ((qa_reg & 16384) && (qa_lj_menu & 16) && qa_lj_walk < 13) {
            if (!still) break;
            switch (qa_lj_walk) {
            case 0: if (scr == SCR_EXHIBITION && lj_menu && scr_stable > 60) { RD8(menu_record(SCR_EXHIBITION) + 5) = 0; qa_lj_walk = 1; qr_wait = 30; } break;
            case 1: case 2: case 3: case 4: qa_pad(BTN_DD); qa_lj_walk++; qr_wait = 30; break;
            case 5: case 6: case 7: case 8: qa_pad(BTN_DU); qa_lj_walk++; qr_wait = 30; break;
            case 9: qa_pad(BTN_B); qa_lj_walk = 10; qr_wait = 60; break;
            case 10: if (scr == SCR_MULTIPLAY && scr_stable > 60) { RD8(menu_record(SCR_MULTIPLAY) + 5) = 0; qa_pad(BTN_A); qa_lj_walk = 11; qr_wait = 60; } break;
            case 11: if (scr == SCR_EXHIBITION && scr_stable > 90) { qa_pad(BTN_B); qa_lj_walk = 12; qr_wait = 60; } break;
            default: if (scr == SCR_MULTIPLAY && scr_stable > 60) { RD8(menu_record(SCR_MULTIPLAY) + 5) = (u8)mp_lj_row; qa_pad(BTN_A); qa_lj_walk = 13; qr_wait = 60; } break;
            }
            break;
        }
        // (svladder, qa_m7_walk: our MATCH page -- the Survivor Series page (qa_sv_menu 1) or the Lumberjack page (qa_reg 16384)
        //  -- as a player works it, every move a press, the cursor never written: from where the page put it, UP to the top
        //  row; on the Survivor Series page DOWN to Teams, RIGHT to qa_sv_size, DOWN to each team row and RIGHT to qa_sv_mask's
        //  choice; then UP / DOWN to the row qa_m7_row and the press qa_m7_key (A, R, L, Start). The page left: on as the menus
        //  go (PLAYER, or RULES / the title tab after L). The page still up 2 s later (a settings row: nothing to confirm there),
        //  dbg_m7_walk bit 24, then UP to the top row and A.)
        if (qa_m7_walk && qa_m7_wk >= 10 && scr != SCR_EXHIBITION && still) {
            if (scr == SCR_PLAYERS) { qr_step = QR_PLAYERS; qa_m7_wk = 0; break; }
            if (scr == SCR_RULES || scr == 12) { qr_step = QR_RULES; qa_m7_wk = 0; break; }
        }
        if (qa_m7_walk && scr == SCR_EXHIBITION && still && scr_stable > 120 && ((qa_sv_menu == 1 && sv_menu) || ((qa_reg & 16384) && lj_menu))) {
            int cur = RD8(menu_record(SCR_EXHIBITION) + 5), sv = qa_sv_menu == 1;
            if (++qa_m7_n > 120 && qa_m7_wk < 8) qa_m7_wk = 8;
            switch (qa_m7_wk) {
            case 0: dbg_m7_walk = (u32)(cur & 0xF); qa_m7_wk = 1; qr_wait = 30; break;
            case 1: if (cur > 0) { qa_pad(BTN_DU); qr_wait = 40; } else qa_m7_wk = sv ? 2 : 7; break;
            case 2: qa_pad(BTN_DD); qa_m7_wk = 3; qr_wait = 40; break;
            case 3: dbg_m7_walk |= (u32)(cur & 0xF) << 4; qa_m7_wk = 4; break;
            case 4: if (cur == 1 && qa_sv_size >= 2 && sv_mc != qa_sv_size) { qa_pad(BTN_DR); qr_wait = 40; } else qa_m7_wk = (qa_sv_mask & 4) ? 5 : 7; break;
            case 5: if (cur < 2) { qa_pad(BTN_DD); qr_wait = 40; } else if (cur == 2 && (sv_mp & 1) != (qa_sv_mask & 1)) { qa_pad(BTN_DR); qr_wait = 40; } else qa_m7_wk = 6; break;
            case 6: if (cur < 3) { qa_pad(BTN_DD); qr_wait = 40; } else if (((sv_mp >> 1) & 1) != ((qa_sv_mask >> 1) & 1)) { qa_pad(BTN_DR); qr_wait = 40; } else qa_m7_wk = 7; break;
            case 7: if (cur > qa_m7_row) { qa_pad(BTN_DU); qr_wait = 40; } else if (cur < qa_m7_row) { qa_pad(BTN_DD); qr_wait = 40; } else { qa_m7_wk = 8; qr_wait = 90; } break;
            case 8: dbg_m7_walk = (dbg_m7_walk & ~0xFFFF0F00u) | (u32)(cur & 0xF) << 8 | (u32)(qa_m7_n & 0xFF) << 16;
                    qa_pad(qa_m7_btn()); qa_m7_wk = 10; qr_wait = 120; break;
            case 10: dbg_m7_walk |= 1u << 24; qa_m7_wk = 11; break;                 // (still up: the press confirmed nothing)
            case 11: if (cur > 0) { qa_pad(BTN_DU); qr_wait = 40; } else { qa_pad(BTN_A); qa_m7_wk = 12; qr_wait = 120; } break;
            default: break;                                                          // (12: waiting for the page to go)
            }
            break;
        }
        // (16384, ljround8: the Lumberjack MATCH page -- the cursor on LUMBERJACKS, RIGHT (13: dbg_lj_nav bits 4-9), LEFT (12:
        //  bits 10-15); on PICKED, RIGHT (Select; its shot) and A (Random again: A changes a setting, the game never sees it);
        //  then A on the type qa_lj_menu names: 0 Single Match, 1 Tag Match, 2 Triple Threat Match)
        // (survivor round 3: the Survivor Series MATCH page -- on Teams, RIGHT (5: dbg_sv_nav bits 4-7), LEFT (4 again: 8-11);
        //  on Picked, RIGHT (Select, its shot) and A (Random again); then A on Tag Match)
        if (qa_sv_menu == 1 && scr == SCR_EXHIBITION && still && scr_stable > 120 && sv_menu) {
            static int pk;
            u32 rec = menu_record(SCR_EXHIBITION);
            switch (pk) {
            case 0: RD8(rec + 5) = 1; pk = 1; qr_wait = 90; break;
            case 1: qa_pad(BTN_DR); pk = 2; qr_wait = 60; break;
            case 2: dbg_sv_nav = (dbg_sv_nav & ~0xF0u) | (u32)(sv_mc & 0xF) << 4; pk = 3; qr_wait = 60; break;
            case 3: qa_pad(BTN_DL); pk = 4; qr_wait = 60; break;
            case 4: dbg_sv_nav = (dbg_sv_nav & ~0xF00u) | (u32)(sv_mc & 0xF) << 8; RD8(rec + 5) = 2; pk = 5; qr_wait = 60; break;
            case 5: qa_pad(BTN_DR); pk = 6; qr_wait = 150; break;
            case 6: qa_pad(BTN_A); pk = 7; qr_wait = 90; break;
            // (round 6: then the size and each team's Select / Random the scenario asks for -- RIGHT on a row until it is so)
            case 7: RD8(rec + 5) = 1; pk = 8; qr_wait = 60; break;
            case 8: if (qa_sv_size >= 2 && sv_mc != qa_sv_size) { qa_pad(BTN_DR); qr_wait = 40; } else { RD8(rec + 5) = 2; pk = 9; qr_wait = 60; } break;
            case 9: if ((qa_sv_mask & 4) && (sv_mp & 1) != (qa_sv_mask & 1)) { qa_pad(BTN_DR); qr_wait = 60; } else { RD8(rec + 5) = 3; pk = 10; qr_wait = 60; } break;
            case 10: if ((qa_sv_mask & 4) && ((sv_mp >> 1) & 1) != ((qa_sv_mask >> 1) & 1)) { qa_pad(BTN_DR); qr_wait = 60; } else { pk = 11; qr_wait = 150; } break;
            case 11: RD8(rec + 5) = 0; pk = 12; qr_wait = 120; break;
            default: qa_pad(BTN_A); pk = 0; qr_step = QR_PLAYERS; qr_wait = 60; break;
            }
            break;
        }
        if ((qa_reg & 16384) && scr == SCR_EXHIBITION && still && scr_stable > 120 && lj_menu) {
            static int lk;
            u32 rec = menu_record(SCR_EXHIBITION);
            switch (lk) {
            case 0: RD8(rec + 5) = 3; lk = 1; qr_wait = 90; break;
            case 1: qa_pad(BTN_DR); lk = 2; qr_wait = 40; break;
            case 2: dbg_lj_nav = (dbg_lj_nav & ~0x3F0u) | (u32)(lj_mc & 0x3F) << 4; lk = 3; qr_wait = 60; break;
            case 3: qa_pad(BTN_DL); lk = 4; qr_wait = 40; break;
            case 4: dbg_lj_nav = (dbg_lj_nav & ~0xFC00u) | (u32)(lj_mc & 0x3F) << 10; RD8(rec + 5) = 4; lk = 5; qr_wait = 40; break;
            case 5: qa_pad(BTN_DR); lk = 6; qr_wait = 150; break;
            case 6: qa_pad(BTN_A); lk = 7; qr_wait = 90; break;
            default: { int t = (qa_lj_menu & 15) > 2 ? 0 : qa_lj_menu & 15; RD8(rec + 5) = (u8)t; lk = 8; qr_wait = 90; break; }
            case 8: qa_pad(BTN_A); lk = 0; qr_step = QR_PLAYERS; qr_wait = 60; break;
            }
            break;
        }
        if (scr == SCR_EXHIBITION && still && scr_stable > 120) {
            RD8(menu_record(SCR_EXHIBITION) + 5) = (u8)qa_m7_row;  // (Single Match; menus: qa_m7_row another row of the game's page)
            inject_press(BTN_A); qr_step = QR_PLAYERS; qr_wait = 60;
        }
        break;
    case QR_PLAYERS:
        if (scr == SCR_PLAYERS && still && scr_stable > 120) {
            u32 rec = menu_record(SCR_PLAYERS), items = RD32(rec + 0x14);
            for (int i = 0; i < PLAYER_ROWS && GAME_PTR(items); i++)   // (the row of 1P vs CPU, option 1: see players_page)
                if (!RD8(items + (u32)i * ROW_SIZE + 0x4B) && RD8(items + (u32)i * ROW_SIZE + 0x61) == 1) RD8(rec + 5) = (u8)i;
            // (guestref, 32768: the Guest Referee single's rows are other options -- the row whose option gives controller 1
            //  to slot 0 and the computer to slot 1 and to the referee, slot 2: the option's six bytes at 0x8014FA0C + 6 x
            //  option, bytes +3 / +4 / +2 for slots 0 / 1 / 2 in a 0x81 match -- set_slot_controllers_from_player_option, func_801353F8, read)
            // (survivor: the tag match's PLAYER page -- 1P & 2P vs 3P & 4P, 1P & 2P vs 3P & CPU, 1P & 2P vs CPU & CPU, CPU & CPU vs
            //  1P & 2P, 1P & CPU vs 2P & CPU, 1P & CPU vs CPU & CPU, CPU & CPU vs 1P & CPU, Watch: b12's shot -- row 5, player 1
            //  and the computer his partner against the computer's two)
            if (survivor_armed() && GAME_PTR(items) && !RD8(items + 5u * ROW_SIZE + 0x4B)) RD8(rec + 5) = 5;
            if (qa_reg & 32768)
                for (int i = 0; i < PLAYER_ROWS && GAME_PTR(items); i++) {
                    if (RD8(items + (u32)i * ROW_SIZE + 0x4B)) continue;
                    u32 e = 0x8014FA0Cu + 6u * (u32)RD8(items + (u32)i * ROW_SIZE + 0x61);
                    if (RD8(e + 3) == 1 && RD8(e + 4) == 0 && RD8(e + 2) == 0) { RD8(rec + 5) = (u8)i; break; }
                }
            inject_press(BTN_A); qr_step = QR_ARENA; qr_wait = 60;
        }
        break;
    case QR_ARENA: {
        static int downs;
        if (scr == SCR_ARENA && still && scr_stable > 120) {
            extern int arena_page_at_arenas(void);
            if (!arena_page_at_arenas()) { qa_pad(BTN_A); qr_wait = 40; break; }
            if ((qa_reg & 128) && downs < 12) { qa_pad(BTN_DD); downs++; qr_wait = 40; break; }
            // (A on the controller, as the player's: the ARENA page's window takes the row from the controller's press --
            //  arena_page_pad -- an injected one isn't seen there, and the game took its own row's arena, 2026-11-07)
            qa_pad(BTN_A); qr_step = QR_RULES; qr_wait = 60;
        }
        break;
    }
    case QR_RULES:     // (Start: on past the BELT tab to the select, the remaining choices as they are)
        // (svfix, qa_sv_rules_co: COUNT OUT set as a player sets it -- the cursor on each row in turn, RIGHT once: the row whose
        //  RIGHT changes the page's COUNT OUT choice (0x80091CA8 + 2) is COUNT OUT's; then RIGHT on it until the choice is the
        //  one asked for. dbg_sv_rules_qa: rows tried | its row << 8 | presses << 16 | done << 24)
        if (qa_sv_rules_co > 0 && scr == SCR_RULES && still && scr_stable > 120) {
            static int row = -1, tried, was = -1, presses;
            extern u32 dbg_sv_rules_qa;
            u32 rec = menu_record(SCR_RULES);
            int want = qa_sv_rules_co - 1, now = RD8(0x80091CA8u + 2u);
            if (row < 0) {
                if (was >= 0 && now != was) { row = tried - 1; was = -1; qr_wait = 60; }
                else if (tried < 12) { RD8(rec + 5) = (u8)tried; tried++; was = now; qa_pad(BTN_DR); qr_wait = 60; }
                else { row = 99; }
                dbg_sv_rules_qa = (u32)tried | (u32)(row & 0xFF) << 8 | (u32)presses << 16;
                if (row != 99) break;
            }
            if (row != 99 && now != want && presses < 12) { RD8(rec + 5) = (u8)row; qa_pad(BTN_DR); presses++; qr_wait = 60;
                dbg_sv_rules_qa = (u32)tried | (u32)(row & 0xFF) << 8 | (u32)presses << 16; break; }
            dbg_sv_rules_qa = (u32)tried | (u32)(row & 0xFF) << 8 | (u32)presses << 16 | (u32)(now == want) << 24;
        }
        if ((scr == SCR_RULES || scr == 12) && still && scr_stable > 120) { inject_press(BTN_START); qr_wait = 90; }
        else if (is_select(scr)) qr_step = QR_PICK1;
        break;
    case QR_PICK1: {   // (both picked on controller 1: the game's 1P vs CPU)
        // (4096, W7: on the select first, F2 opened, BIG SHOW turned off, SAVE AND EXIT -- the game in a select: its
        //  roster must keep him until the menus are back between games)
        static int roster_done;
        if ((qa_reg & 4096) && !roster_done && is_select(scr) && still && scr_stable > 60) {
            // (folderdata 2026-11-26: there is no BIG SHOW switch any more -- F2 opened and SAVE AND EXIT; Big Show stays in)
            roster_done = 1; menu_open(); menu_action(ACT_SAVE_EXIT); qr_wait = 120; break;
        }
        if (is_select(scr) && still && scr_stable > 60 && auto_pick((u16)qa_w[0]) == 1) { qr_step = QR_PICK2; qr_wait = 60; }
        break;
    }
    case QR_PICK2:
        if (is_select(scr) && still) { if (qr_pick_more()) break; }
        else if (scr == SCR_VS && still && scr_stable > 180) inject_press(BTN_A);
        else if (match_running()) { qr_step = QR_FIGHT; over = 0; }
        break;
    case QR_FIGHT: {
        static int quit_asked;
        if ((qa_reg & 32) && !quit_asked && match_running() && RD16(NM_MATCH_FRAMES) != 0xFFFF && RD16(NM_MATCH_FRAMES) > 20u * 60u) {
            quit_asked = 1; menu_open(); menu_action(ACT_QUIT_MATCH);     // (W8: F2's QUIT MATCH, as the operator would)
        }
        if (!(qa_reg & 32) && !qa_sv_p1 && match_running() && RD16(NM_MATCH_FRAMES) != 0xFFFF && RD16(NM_MATCH_FRAMES) > 20u * 60u)
            for (int sl = 0; sl < 4; sl++) {
                s32 pad = RDS32(NM_SLOT_PAD + 4u * (u32)sl);
                if (pad == 1 || pad == 2) { RDS32(NM_SLOT_PAD + 4u * (u32)sl) = 0; RD8(W(sl) + 0xE1) |= 0x08; }
            }
        if (match_running() && RDS32(NM_MATCH_STATE) == 4) { if (++over >= 120 && over % 60 == 0) inject_press(BTN_A); }   // (its replay)
        else over = 0;
        if (in_menus() && scr != SCR_MATCH && !match_running()) qr_step = QR_AFTER;
        break;
    }
    case QR_AFTER:     // (the results: Next -- then wherever the game goes, 10 s, and done)
        if ((scr == SCR_MATCH_RESULTS || scr == SCR_RESULTS) && still && scr_stable > 180) {
            u32 rec = menu_record(scr), items = RD32(rec + 0x14);
            for (int i = 0; i < 8 && GAME_PTR(items); i++) {
                u32 def = RD32(items + (u32)i * 0x88u + 0x64);
                if (def_ptr(def) && RD16(def + 0x12) == ACT_RESULTS_NEXT) RD8(rec + 5) = (u8)i;
            }
            inject_press(BTN_A); qr_wait = 120;
        } else if (in_menus() && scr != SCR_MATCH_RESULTS && scr != SCR_RESULTS && scr != SCR_MATCH && still && scr_stable > 600) {
            qr_step = QR_DONE;
        } else if (match_running() && RDS32(NM_MATCH_STATE) == 4 && scr_stable > 120) inject_press(BTN_A);
        break;
    case QR_DONE: {
        static int reset_done;
        if ((qa_reg & 64) && !reset_done && in_menus() && still && scr_stable > 180) {
            reset_done = 1; menu_open(); menu_action(ACT_RESET); qr_step = QR_RESET; break;   // (W8: F2's RESET TO TITLE)
        }
        if ((qa_reg & 8) && !quit_in) quit_in = 600;
        break;
    }
    case QR_RESET:     // (until the title is up again -- 1024: and 20 s on it, to see it stay)
        if (on_title() && scr_stable > ((qa_reg & 1024) ? 1200 : 60)) qr_step = QR_DONE;
        break;
    case QR_SP_PAGE:   // (Multi Play -> Single Play: RIGHT; there, Championship -- its first item -- A)
        if (scr == SCR_MULTIPLAY && still && scr_stable > 60) { qa_pad(BTN_DR); qr_wait = 90; }
        else if (scr == SCR_SINGLEPLAY && still && scr_stable > 60) {
            RD8(menu_record(SCR_SINGLEPLAY) + 5) = 0; inject_press(BTN_A); qr_step = QR_SP_LIST; qr_wait = 60;
        }
        break;
    case QR_SP_LIST:   // (the championship list: UP from World Heavyweight, the Custom Story row's own link)
        if (scr == SCR_CHAMPIONSHIP && still && scr_stable > 120) {
            // (qa_st_own, champloss: World Heavyweight itself -- the game's own story -- A on it, on to its select)
            if (qa_st_own) { RD8(menu_record(SCR_CHAMPIONSHIP) + 5) = 0; qa_pad(BTN_A); qr_step = QR_SP_SELECT; qr_wait = 90; break; }
            RD8(menu_record(SCR_CHAMPIONSHIP) + 5) = 0; qa_pad(BTN_DU); qr_step = QR_SP_OPEN; qr_wait = 90;
        }
        break;
    case QR_SP_OPEN:   // (on the row: A -- a press on the controller, seen by the mod's own row handling)
        if (scr == SCR_CHAMPIONSHIP && still) { qa_pad(BTN_A); qr_step = QR_SP_PICK; qr_wait = 150; }
        break;
    case QR_SP_PICK:   // (the stories' list up: A on its first -- with 512, on "Retry Test", the game-over test's story)
        if (scr == SCR_CHAMPIONSHIP && list_on && still) {
            if (qa_reg & 512)
                for (int i = 0; i < list_count(); i++) {
                    const char* t = story_title(i);
                    if (t && t[0] == 'R' && t[1] == 'e' && t[2] == 't' && t[3] == 'r' && t[4] == 'y') {
                        list_top = (i / LIST_ROWS) * LIST_ROWS; list_rows(); RD8(menu_record(SCR_CHAMPIONSHIP) + 5) = (u8)(i - list_top);
                    }
                }
            qa_pad(BTN_A); qr_step = QR_SP_SELECT; qr_wait = 60;
        }
        break;
    case QR_SP_SELECT:
        if (is_select(scr) && still && scr_stable > 60 && auto_pick((u16)qa_w[0]) == 1) { qr_step = QR_SP_PAGES; qr_wait = 60; }
        break;
    case QR_SP_PAGES:  // (the story's own pages wait for A: one every 5 s; its RULES Start)
        if ((qa_reg & 512) || qa_st_own) {   // (W12: the story played to its end -- the matches its script ends; A through
            static int t2;             //  everything else, every 5 s; done on the title, the story over)
            if (on_title() && !story_active()) { qr_step = QR_DONE; break; }
            // (qa_st_own: the game's own story over -- back on the title or a main menu page after a match)
            if (qa_st_own && qa_st_matches > 0 && in_menus() && still && scr_stable > 120 &&
                (is_main_page(scr) || scr == SCR_CHAMPIONSHIP)) { qr_step = QR_DONE; break; }
            if (match_running() && RDS32(NM_MATCH_STATE) == 4) { if (++t2 % 60 == 0) inject_press(BTN_A); break; }
            if (qa_st_own && RDS32(NM_MODE) == -9 && RD16(NM_MATCH_FRAMES) != 0xFFFF) break;   // (a match in mode -9: qa_st_force_frame)
            if (!match_running() && !is_select(scr) && scr != SCR_CHAMPIONSHIP && ++t2 % 300 == 0) inject_press((t2 / 300) & 1 ? BTN_A : BTN_START);
            break;
        }
        if (match_running()) { qr_step = QR_FIGHT; over = 0; break; }
        // (the story's scenes are pages too, out of the menus: a press every 5 s wherever it is, but the select)
        // (A, then Start the next time: a story's RULES page -- "Rules are not selectable" -- goes on with A, an
        //  Exhibition's with Start; 2026-11-07, the first run waited on it with Start)
        { static int t; if (!is_select(scr) && scr != SCR_CHAMPIONSHIP && ++t % 300 == 0) inject_press((t / 300) & 1 ? BTN_A : BTN_START); }
        break;
    case QR_RR_PAGES:
        qa_regular_rumble();
        break;
    case QR_OPT_PAGE:  // (1024: the main menu's third page -- SmackDown Mall / Options -- RIGHT twice; Options, A)
        if ((scr == SCR_MULTIPLAY || scr == SCR_SINGLEPLAY) && still && scr_stable > 60) { qa_pad(BTN_DR); qr_wait = 90; }
        else if (scr == SCR_COMMISSIONER && still && scr_stable > 60) { RD8(menu_record(SCR_COMMISSIONER) + 5) = 1; inject_press(BTN_A); qr_step = QR_OPT_WAIT; qr_wait = 60; }
        break;
    case QR_OPT_WAIT:  // (on the OPTIONS page 3 s: F2's RESET TO TITLE; then 20 s to see it stay on the title, done)
        if (scr == 18 && still && scr_stable > 180) { menu_open(); menu_action(ACT_RESET); qr_step = QR_RESET; }
        break;
    }
}
// qa_reg 256 (W10): a Royal Rumble from Regular's own Multi Play menu, as a player would: Royal Rumble (Multi Play's
// second item), A; ORDER: the Random row (label 0x8522), A; NUMBER: RIGHT qa_reg_right times (0: F2's count as it
// comes -- the per-match change test uses 2), then A; PLAYER and on: Start (the pages' skip-ahead, the remaining
// choices as they are); the Superstar Select: qa_w1 for the player, then A on whoever is under the cursor for any other
// pick it asks for; in the match the CPU plays the player's Superstar from 10 s (so the Rumble goes on by itself).
static void qa_regular_rumble(void) {
    static int rs, presses, picked;
    s16 scr = in_menus() ? RDS16(NM_SCREEN) : -1;
    int still = !menus_loading();
    switch (rs) {
    case 0:   // Multi Play: Royal Rumble
        if (scr == SCR_MULTIPLAY && still && scr_stable > 60) { RD8(menu_record(SCR_MULTIPLAY) + 5) = 1; inject_press(BTN_A); rs = 1; qr_wait = 90; }
        break;
    case 1: { // ORDER (screen 7, the Rumble's rows): Random
        if (scr != SCR_EXHIBITION || !still || scr_stable < 120) break;
        u32 rec = menu_record(SCR_EXHIBITION), items = RD32(rec + 0x14);
        for (int i = 0, shown = 0; i < 17 && GAME_PTR(items); i++) {
            if (RD8(items + (u32)i * 0x88u + 0x4B)) continue;
            shown++;
            if (qa_reg_order > 0 ? shown == qa_reg_order : RD16(items + (u32)i * 0x88u + 0x60) == 0x8522) RD8(rec + 5) = (u8)i;
        }
        inject_press(BTN_A); rs = 2; qr_wait = 90;
        break;
    }
    case 2:   // NUMBER (screen 9): RIGHT qa_reg_right times, then A
        if (scr != 9 || !still || scr_stable < 120) break;
        // (UP on the controller, as a player's: the widget is a type-5 row, which steps with UP / DOWN -- the menus' loop,
        //  L_80111544 -- not LEFT / RIGHT, which the first runs pressed, 2026-11-07; a controller's press reaches the
        //  menus' repeat word 0x80106640 the game's own way)
        if (presses < qa_reg_right) { qa_pad(BTN_DU); presses++; qa_number_way = presses; qr_wait = 40; break; }
        // (2048, W10b: the page's own rows -- NUMBER UP x3, RIGHT to IN THE RING, UP x2, RIGHT to ENTRY TIME, DOWN x2,
        //  RIGHT to STARTS WITH, UP: from F2's 12 / 6 / 30 / 2 to 15 / 8 / 20 / 4)
        if (qa_reg & 2048) {
            static const u16 seq[] = { BTN_DU, BTN_DU, BTN_DU, BTN_DR, BTN_DU, BTN_DU, BTN_DR, BTN_DD, BTN_DD, BTN_DR, BTN_DU };
            static int k;
            if (k < (int)(sizeof seq / sizeof seq[0])) { qa_pad(seq[k++]); qa_number_way = k; qr_wait = 40; break; }
        }
        // (65536, rumblemenu 2026-11-25: which setting is current -- its caption lit -- as LEFT / RIGHT go round, and an even
        //  and an odd value of NUMBER and IN THE RING: 2 s on each step for its shots. UP on NUMBER, RIGHT to IN THE RING, UP
        //  x2, RIGHT to ENTRY TIME, RIGHT to STARTS WITH, RIGHT round to NUMBER, LEFT back to STARTS WITH, RIGHT to NUMBER)
        if (qa_reg & 65536) {
            static const u16 seq2[] = { BTN_DU, BTN_DR, BTN_DU, BTN_DU, BTN_DR, BTN_DR, BTN_DR, BTN_DL, BTN_DR };
            static int k2, first;
            if (!first) { first = 1; qr_wait = 120; break; }          // (as it opens: NUMBER's caption lit)
            if (k2 < (int)(sizeof seq2 / sizeof seq2[0])) { qa_pad(seq2[k2++]); qa_number_way = k2; qr_wait = 120; break; }
        }
        qr_wait = 120; rs = 3;                    // (a moment on it as it ends up: its shot)
        break;
    case 3:
        if (scr == 9 && still) { inject_press(BTN_A); rs = 4; qr_wait = 90; }
        break;
    case 4:   // PLAYER on: Start, until the select
        // (65536: PLAYER and ARENA with A, as they come, to the RULES page -- its rows as the page opens them; the run stays there)
        if (qa_reg & 65536) {
            if (scr == SCR_RULES) { rs = 7; break; }
            if (in_menus() && still && scr_stable > 120 && scr != 9) { inject_press(BTN_A); qr_wait = 90; }
            break;
        }
        if (is_select(scr)) { rs = 5; break; }
        // (qa_reg_player: on the PLAYER page (screen 6), the row whose option gives the picks the controllers asked for --
        //  the option table's 6-byte entries 0x8014FA0C + (label & 0xFF) x 6, bytes +2..+5 the picks' controllers, 0 the
        //  computer: 1 every pick the computer's, as a player who only wants to watch; 2 picks 0 and 1 controllers 1 and
        //  2, the others the computer's; 3 pick 0 controller 1, the others the computer's (a fresh install's PLAYER page
        //  opens on every pick a controller's: the select then waits for players 2-4) -- with A; then Start on, as before)
        if (qa_reg_player && scr == 6 && still && scr_stable > 120) {
            static int chosen;
            if (!chosen) {
                u32 rec = menu_record(6), items = RD32(rec + 0x14);
                for (int i = 0; i < 8 && GAME_PTR(items); i++) {
                    u16 lab = RD16(items + (u32)i * 0x88u + 0x60);
                    if (lab == 0xFFFF || (RD16(items + (u32)i * 0x88u + 0x4A) & 8)) continue;
                    u32 opt = 0x8014FA0Cu + 6u * (u32)(lab & 0xFF);
                    const u32 want = qa_reg_player == 2 ? 0x00000201u : qa_reg_player == 3 ? 0x00000001u : 0u;   // (picks 0..3: bytes +2..+5)
                    if (((u32)RD8(opt + 2) | (u32)RD8(opt + 3) << 8 | (u32)RD8(opt + 4) << 16 | (u32)RD8(opt + 5) << 24) != want) continue;
                    RD8(rec + 5) = (u8)i; chosen = 1; break;
                }
                if (chosen) { inject_press(BTN_A); qr_wait = 90; break; }
            }
        }
        if (in_menus() && still && scr_stable > 120 && scr != 9) { inject_press(BTN_START); qr_wait = 90; }
        break;
    case 5:   // the select (then the match card: A after 3 s, as a player's)
        if (scr == SCR_VS && still && scr_stable > 180) { inject_press(BTN_A); qr_wait = 120; break; }
        if (!is_select(scr)) { if (match_running() || (!in_menus() && RDS32(NM_MODE) == 0)) rs = 6; break; }
        if (!still || scr_stable < 60) break;
        if (!picked) { if (auto_pick((u16)qa_w[0]) == 1) picked = 1; qr_wait = 30; }
        else { static int k; if (++k & 1) { qa_pad(BTN_DR); if (qa_reg_player == 2) qa_pad2(BTN_DR); } else { inject_press(BTN_A); if (qa_reg_player == 2) qa_pad2(BTN_A); } qr_wait = 60; }   // (another box each pick; player 2's pick his own controller's)
        break;
    case 6:   // the match: the CPU plays the player from 10 s
        // (rumbleout, qa_out_p1 / qa_out_p2: the players keep their controllers -- the test puts them out itself; with 8192
        //  too, his Start every 2 s while he's out, as below)
        if (qa_out_p[0] || qa_out_p[1]) {
            qa_players_out_step();
            if (qa_reg & 8192) { static int t2; if (rr_player_out && match_running() && ++t2 % 120 == 0) qa_pad(BTN_START); }
            break;
        }
        // (8192, phase 3: the player kept on his controller -- the CPU throws him out sooner or later -- and on his
        //  CONTINUE? (RUMBLE CONTINUE on) Start, 2 s into it, as a player's)
        if (qa_reg & 8192) {
            // (the CPU plays him from 10 s, as below -- a player standing still is never thrown out (run 200733: 20
            //  minutes of game), and putting him on the floor isn't out under the game's own rules (no COUNT OUT; runs
            //  204228..215151) -- and once the game has him out, his controller is his again, as a player's is when he's
            //  thrown out: his CONTINUE? and its countdown, then Start every 2 s, as a player's)
            static int t, my_slot = -1, my_pad;
            extern u32 qa_put_outs;
            if (match_running() && RD16(NM_MATCH_FRAMES) != 0xFFFF && RD16(NM_MATCH_FRAMES) > 10u * 60u && my_slot < 0)
                for (int sl = 0; sl < nm_slots(); sl++) {
                    s32 pad = RDS32(NM_SLOT_PAD + 4u * (u32)sl);
                    if (pad >= 1 && pad <= 4) { my_slot = sl; my_pad = pad; RDS32(NM_SLOT_PAD + 4u * (u32)sl) = 0; RD8(W(sl) + 0xE1) |= 0x08; break; }
                }
            if (my_slot >= 0 && RDS32(NM_SLOT_PAD + 4u * (u32)my_slot) == 0 && RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)my_slot) >= 0) {
                RDS32(NM_SLOT_PAD + 4u * (u32)my_slot) = my_pad; RD8(W(my_slot) + 0xE1) &= (u8)~0x08u;   // (out: his own again)
                qa_put_outs++;
            }
            if (rr_player_out && match_running() && ++t % 120 == 0) qa_pad(BTN_START);
            break;
        }
        if (match_running() && RD16(NM_MATCH_FRAMES) != 0xFFFF && RD16(NM_MATCH_FRAMES) > 10u * 60u)
            for (int sl = 0; sl < nm_slots(); sl++) {
                s32 pad = RDS32(NM_SLOT_PAD + 4u * (u32)sl);
                if (pad >= 1 && pad <= 4) { RDS32(NM_SLOT_PAD + 4u * (u32)sl) = 0; RD8(W(sl) + 0xE1) |= 0x08; }
            }
        break;
    }
}
static void qa_op_frame(void) {
    if (qa_op > 0 && match_running()) {
        u16 mf = RD16(NM_MATCH_FRAMES);
        if (mf != 0xFFFF && mf > (u32)qa_op_at * 60u) {
            if (qa_op == 20) { menu_open(); menu_page = PG_PICTURE; menu_sel = 1; qa_pic_walk = 1; }     // (QA: the PICTURE page: see qa_pic_step)
            else if (qa_op == 21) { menu_open(); menu_page = PG_CONTROLS; menu_sel = 9; }   // (QA: the CONTROLS page, for a picture)
            else if (qa_op >= 22 && qa_op <= 27) {     // (QA: a buttons page -- 22 CONTROLLER BUTTONS (ALL), 23 KEYBOARD, 24..27
                                                       //  P1..P4 CONTROLLER BUTTONS; qa_bind_row: a capture of that row)
                menu_open(); menu_page = qa_op == 22 ? PG_PADKEYS : qa_op == 23 ? PG_KEYS : PG_P1KEYS + qa_op - 24; menu_sel = 0;
                if (qa_bind_row > 0 && qa_bind_row <= BIND_ROWS + 1) { menu_sel = bind_pos(qa_bind_row - 1); bind_begin(bind_page_dev(), qa_bind_row - 1); }
            }
            else if (qa_op == 28) { menu_open(); menu_page = PG_SURVIVOR; menu_sel = 0; }   // (QA: the SURVIVOR SERIES page, for a picture)
            else { menu_open(); menu_action(qa_op - 1); }
            qa_op = 0;
        }
    }
}
static void qa_frame(void) {
    qa_op_frame();
    if (qa_cam_from > 0) {
        extern float qa_cam[7];
        u16 mf = RD16(NM_MATCH_FRAMES);
        qa_cam[0] = mf != 0xFFFF && mf > (u32)qa_cam_from * 60u ? 1.0f : 0.0f;
    }
    // (the intro movie skipped: singles, the menus' own leave-intro; the Royal Rumble -- the arcade's logic running
    // alongside, its legal page taken out -- Start, a player's way: that one with both left the intro stuck)
    if (intro_running()) {
        // (the Royal Rumble: once the legal page is gone -- the arcade's intro_service rewrites it, and leaving the
        // intro while it does left it stuck -- the same leave-intro, not a minute of the movie)
        if (qa_on == 1 || RD32(NM_INTRO_ENTRY) != NM_INTRO_FIRST) RDS32(NM_MODE) = 1;
        else if (inject_frames == 0 && (frame_no % 30u) == 0) inject_press(BTN_START);
    }
    // (on the title, no attract demo: the Rumble is asked for at once)
    if (qa_on == 2 && qa_stage != QA_MATCH && on_title()) RDS32(NM_TITLE_IDLE) = 0;
    s32 mode = RDS32(NM_MODE);
    if (qa_stage == QA_MATCH) {
        if (mode == -6) {
            // keep it a real match: the game sets the demo bit again when it switches to demo mode, and
            // gives demos a minute (logic_v1's enforce_real_match)
            u32 f = RD32(NM_MATCH_FLAGS);
            if (f & NM_FLAG_DEMO) RD32(NM_MATCH_FLAGS) = f & ~NM_FLAG_DEMO;
            if (RDS8(NM_TIME_LIMIT) == 7) RD8(NM_TIME_LIMIT) = 0;
            u16 fr = RD16(NM_MATCH_FRAMES);
            if (fr != 0xFFFF) qa_last_frames = fr;
            // (here the mode is -6: match_running() never was -- the meter wasn't filled in a QA singles match.
            // qa_special 4: filled again every 5 s, his specials the game's own pick whenever they can be)
            if (fr != 0xFFFF && fr >= 10 && (!qa_special_done || ((qa_special & 4) && fr % 300 == 0))) {
                for (int s = 0; s < 2; s++) if (qa_special & (1 << s)) full_power(s);
                qa_special_done = 1;
            }
            // the match over: its replay loops until A (a player's press) -- A every second, after two
            if (RDS32(NM_MATCH_STATE) == 4) {
                if (++qa_over_frames >= 60 * qa_over_wait && qa_over_frames >= 120 && qa_over_frames % 60 == 0 && inject_frames == 0) inject_press(BTN_A);
            } else qa_over_frames = 0;
        } else if (on_title() && qa_last_frames > 0) {             // the match is over: back on the title
            qa_done++; qa_last_frames = 0; qa_stage = QA_TITLE;
            if (qa_matches > 0 && qa_done >= qa_matches) qa_quit_in = 60;   // (a second: the state gets written out)
        }
    }
    if (qa_quit_in > 0 && --qa_quit_in == 0) plat_quit();
    if (qa_on != 1) return;
    if (qa_stage != QA_MATCH && on_title()) {
        // the next demo is this one, now (asked again every frame on the title: the table is the title
        // overlay's, and the attract counter mustn't pick the intro movie)
        const int men = qa_set_men[qa_demo_set];
        if (qa_stage == QA_TITLE) {
            for (int k = 0; k < 4; k++) {   // (each a different Superstar: one the scenario names, or anyone left)
                u16 id = 0;
                if (k < men) for (int tries = 0; tries < 50; tries++) {
                    id = qa_pick(k, 0); int dup = 0;
                    for (int j = 0; j < k; j++) if (qa_men[j] == id) dup = 1;
                    if (!dup || (qa_w[k] > 0 && qa_w[k] < 0x1000)) break;
                }
                qa_men[k] = id;
            }
            qa_a = qa_men[0]; qa_b = qa_men[1]; qa_stage = QA_DEMO;
        }
        for (int r = qa_set_first[qa_demo_set]; r < qa_set_end[qa_demo_set]; r++) {
            u32 a = NM_DEMO_TABLE + 10u * (u32)r;
            for (int k = 0; k < 4; k++) RD16(a + 2u * (u32)k) = k < men ? (u16)(qa_men[k] | qa_c[k] << 12) : 0;
        }
        RD8(NM_ATTRACT_COUNTER) = (u8)(qa_demo_set * 2);
        s32 idle = RDS32(NM_TITLE_IDLE);
        if (idle >= 0 && idle < NM_TITLE_IDLE_LIMIT - 2) RDS32(NM_TITLE_IDLE) = NM_TITLE_IDLE_LIMIT - 2;
    }
}
#endif

// The operator menu (F2) for this frame, in both modes: F2 opens it (or saves and closes it); while it is open it is
// the whole frame -- its page drawn over the game, the game's own picture held (draw_menu_frame) -- and the caller
// returns. (Moved out of arcade_frame as it was, 2026-11-07, so Regular's frame has the same F2; QA's qa_pic_walk too.)
// Returns 1 when the menu took the frame (flushed already), 0 when it is closed.
#ifndef ARCADE_TEST
void arcade_frame(u32 task) {
    gameplay_share();
    { extern void parts_share(void); parts_share(); }
    logic_core_share();
    plat_logic_frame(task);
}
#else
static int operator_menu_frame(u32 task) {
    if (key_edge(SC_F2) && !wiz_player && !bind_on) {   /* (roster 2026-11-19: not while a binding waits for its key) */ if (op_open) menu_action(ACT_SAVE_EXIT); else menu_open(); }
    if (op_open && qa_pic_walk) {
        static int t; t++;
        if (t == 240) pic_shape = 1;
        if (t == 480) { menu_sel = 4; pic_crt = 2; }
        if (t == 720) { menu_sel = 0; pic_window = 1; }
        if (t == 960) pic_window = 0;
        if (t == 1200) { qa_pic_walk = 0; picture_send(); menu_action(ACT_SAVE_EXIT); }
    }
    if (op_open) { menu_tick(); picture_send(); host_send(); if (op_open) { menu_draw(); draw_menu_frame(); } draw_flush(task); return 1; }
    return 0;
}

// SPLASH SCREENS and ATTRACT (W9), both modes, each frame.
//  - SPLASH SCREENS off: at power-on, the intro (legal page, logos, movie) left the menus' own way the moment it can be
//    (NM_MODE 1, what the QA bench does to leave it) -- straight to the title. Only before the title's first showing:
//    the attract's own intro movie later is the attract's.
//  - ATTRACT off: on the title, the game's idle count held at 0, so neither its movie nor a demo ever starts; the
//    title waits (Arcade: INSERT COIN on it). Not under a QA bench, whose demo match is started from the title.
static void splash_attract_service(void) {
    if (on_title()) title_seen = 1;
    if (!splash_on && !title_seen && intro_running()) RDS32(NM_MODE) = 1;
    if (!attract_on && !qa_on && on_title()) {
        s32 idle = RDS32(NM_TITLE_IDLE);
        if (idle > 0) RDS32(NM_TITLE_IDLE) = 0;
    }
}

// Menu screen bookkeeping, both modes: how many frames the menus' screen has stayed the same (scr_stable; -1 out of
// the menus) -- the arcade's routing and QA's drivers wait on it.
static void screen_watch(int dt) {
    s16 scr = in_menus() ? RDS16(NM_SCREEN) : -1;
    if (scr == scr_prev) scr_stable += dt; else scr_stable = 0;
    scr_prev = scr;
}

// Regular mode's part of the frame (2026-11-07), after the universal part of arcade_frame: the rest of the mod's
// enhancements that live in the frame -- everything unlocked, the costume variants at the Superstar Select -- then
// QA's benches and drivers and the operator menu. Nothing of the coin-op: the game's own title, menus, attract and
// pause menu run as they are. (Still to come in Regular, the plan's phase 2: the Custom Story row on the championship
// list (W5), the ARENA page's window past ten rows on any ARENA page (W6), roster changes between games (W7), F2's
// QUIT MATCH / RESET TO TITLE (W8), the toggles (W9), the F2 Rumble settings in the game's own Rumble (W10).)
// ABBREVIATED MENUS in Regular (W9; off by default): Story Mode's pages that need nothing of the player go by -- the
// chapter card skipped as Arcade's is (story_card_skip, phase 3), the RULES page (fixed by the story) at once, the match
// card after 5 s (A sooner) -- and the story's own pages move on by themselves (arcade_story_page). Story Mode is the
// menus' context 8 (NM_CHAMP_CONTEXT, set as a championship is chosen).
static void regular_short_menus(void) {
    if (!short_menus || !in_menus() || RD8(NM_CHAMP_CONTEXT) != CONTEXT_CHAMPIONSHIP) { card_confirmed = 0; return; }
    s16 scr = RDS16(NM_SCREEN);
    if (scr != SCR_STORY_CARD) card_confirmed = 0;
    if (scr == SCR_STORY_CARD && !dbg_no_card_skip) { story_card_skip(scr, RDS32(NM_SCENE_STEP)); return; }
    if (menus_loading()) return;
    if ((scr == SCR_RULES && scr_stable > 2) || (scr == SCR_VS && scr_stable > 300)) { menu_confirm(scr, -1); scr_stable = 0; }
}
// F2's QUIT MATCH and RESET TO TITLE in Regular (W8, 2026-11-07), each frame: the match left through its own exit, the
// way the game's pause menu's QUIT MATCH and the arcade's routing leave one (NM_MATCH_QUIT, then NM_MATCH_LEAVE frames of
// fade) -- its entrances first run to their end (step 30: the match starts), a fade-in first finished. QUIT MATCH leaves
// the screen the menus open on as the game set it for the match (the game's own way back); RESET TO TITLE sets the
// title (NM_RETURN_SCREEN), and from the menus starts them over there (NM_MODE -1, as the arcade's G_TITLE). An attract
// demo is ended with its own fade-out. Given up after a minute.
static int reg_goal_frames, reg_leave_asked, reg_settle;
static void regular_route(int dt) {
    if (!reg_goal) { reg_goal_frames = 0; reg_leave_asked = 0; return; }
    reg_goal_frames += dt;
    if (reg_goal_frames > 60 * 60) { reg_goal = 0; return; }
    s32 mode = RDS32(NM_MODE);
    if (mode == -6) {                                 // (a demo: its own fade-out, its fade-in over first)
        if (RD16(NM_MATCH_FRAMES) != 0xFFFF && RD8(NM_MATCH_FADING_IN) == 0) RD8(NM_FADE_FLAGS) |= 0x80;
        return;
    }
    if (!in_menus()) {
        s32 step = RDS32(NM_SCENE_STEP);
        if (mode == 0 && RDS16(NM_SCREEN) == SCR_MATCH && step > 0 && step < 30) RDS32(NM_SCENE_STEP) = 30;
        if (match_running() && !reg_leave_asked && RDS16(NM_MATCH_LEAVE) == 0 && RD8(NM_MATCH_DONE) == 0 &&
            RD8(NM_MATCH_FADING_IN) == 0) {
            if (RDS16(NM_MATCH_PAUSED)) RDS16(NM_MATCH_PAUSED) = 0;
            RD8(NM_MATCH_QUIT) = 1;
            RDS16(NM_MATCH_LEAVE) = 60;
            reg_leave_asked = 1;
        }
        if (reg_goal == 2 && (reg_leave_asked || mode != -2)) RDS16(NM_RETURN_SCREEN) = SCR_TITLE;
        if (reg_goal == 3 && (reg_leave_asked || mode != -2)) RDS16(NM_RETURN_SCREEN) = SCR_SINGLEPLAY;
        return;
    }
    s16 scr = RDS16(NM_SCREEN);
    if (scr == SCR_TRANS_A || scr == SCR_TRANS_B || scr == SCR_MATCH || menus_loading()) return;
    if (reg_goal == 3) {                                               // (out of the story's match: the story let go)
        story_stop(); sp_custom = 0; custom_launch = 0;
        RD8(NM_CHAMP_CONTEXT) = 0;
        reg_goal = 0; return;
    }
    if (reg_goal == 1) { reg_goal = 0; return; }                       // (back in the menus)
    // (RESET: on the title -- then 5 s of watching it: the game's own flow under the menus -- a story's, from its chapter
    //  card's OPTIONS, phase 2 run 190019 -- took the menus off the title again by itself, to the main menu's Options
    //  page; leaving the title with nobody pressing anything in that time, they're started over on it again. A press
    //  is the player's: the watch ends.)
    if (reg_goal == 4) {
        if (reg_pressed || --reg_settle <= 0) { reg_goal = 0; return; }
        if (scr == SCR_TITLE) return;
    } else if (scr == SCR_TITLE) { reg_goal = 4; reg_settle = 300; reg_pressed = 0; return; }
    RDS16(NM_RETURN_SCREEN) = SCR_TITLE;                               // (the menus start over on their title)
    RDS32(NM_MODE) = -1;
}
// The game-menu Rumble in Regular (W10), each frame: its state let go once the match is (the arcade's own frame does
// this for Arcade); the match copy of F2's values let go when the menus go to another match type (a Rumble chosen
// again takes a fresh copy). And RUMBLE CONTINUE in Regular (W9, off by default): the player eliminated is held (his
// slot counts as in: arcade_elim_check), CONTINUE? and the countdown (CONTINUE TIMER) over the match; his Start (no
// credits in Regular) puts him back in where he is at full power (rr_back_in, the arcade's); the countdown run out, he's
// out and the Rumble goes on to its end. (One player: the first slot a controller drives.)
// (reg_cont, the frames each human slot's CONTINUE? has run, is declared with the Rumble's state above: rr_cont_held reads it)
// (the Rumble set up -- RR_START -- is on its way to the match through the match card and the loading screens: only a
//  page of the menus' own past those lets it go; the first run let it go on the match card, 2026-11-07)
static int rr_on_way(s16 scr) { return scr == SCR_MATCH || scr == SCR_VS || scr == SCR_TRANS_A || scr == SCR_TRANS_B || is_select(scr); }
static void regular_rumble(void) {
    if ((rr_mode == RR_START || rr_mode == RR_LIVE) && in_menus() && !rr_on_way(RDS16(NM_SCREEN))) rr_mode = RR_OFF;
    if (rr_mode == RR_OFF && !match_running()) gm_live = 0;
    if (gm_on && in_menus() && !(RD32(NM_SEL_FLAGS) & 0x200u) && RDS16(NM_SCREEN) == SCR_MULTIPLAY) gm_on = 0;
    if (!rr_live() || !rr_cont_on) { for (int k = 0; k < NM_SLOTS_CAP; k++) reg_cont[k] = 0; return; }
    // (phase 3: each player his own -- every slot a controller drives: eliminated, his countdown starts; his Start puts him
    //  back in his own slot; while any countdown runs, the players' slots count as in -- rr_player_out, arcade_elim_check)
    int counting = 0, shown = 0;
    static u16 st_prev[4];
    u16 st_now[4];
    for (int c = 0; c < 4; c++) st_now[c] = RD16(NM_PADS + 6u * (u32)c);
    for (int s = 0, slots = nm_slots(); s < slots && s < NM_SLOTS_CAP; s++) {
        s32 pad = RDS32(NM_SLOT_PAD + 4u * (u32)s);
        if (pad < 1 || pad > 4) { reg_cont[s] = 0; continue; }
        if (rr_absent(s)) continue;                          // (rumbleout: he left the match -- his countdown's end kept: out for good)
        if (!reg_cont[s]) {
            if (RDS32(NM_SLOT_ELIM_TIME + 4u * (u32)s) >= 0 && !(RD8(W(s) + 0xE1) & 0x10)) reg_cont[s] = 1;   // (out, not back yet)
            else continue;
        }
        if (reg_cont[s] < 0) continue;                       // (his countdown ran out: out for good)
        int secs = continue_secs - reg_cont[s]++ / 60;
        int start = (st_now[pad - 1] & BTN_START) && !(st_prev[pad - 1] & BTN_START);
        if (start && reg_cont[s] > 30 && rr_restore_due == 0) { rr_back_slot = s; rr_continue(0); reg_cont[s] = 0; continue; }
        if (secs < 0) { reg_cont[s] = -1; continue; }
        counting = 1;
        // (each player's countdown where his own words go: player 1 left, player 2 right, 3 and 4 below them)
        int x = (pad - 1) & 1 ? 360 : 120, y = (pad - 1) & 2 ? 150 : 60;
        static const char* const who[4] = { "PLAYER 1", "PLAYER 2", "PLAYER 3", "PLAYER 4" };
        draw_gtext(who[pad - 1], GT_GLOW, x, y, 0xFFFFFFFFu);
        draw_gtext("CONTINUE?", GT_BIG | GT_GLOW, x, y + 16, 0xFFE040FFu);
        draw_gtext(number_words[secs > 30 ? 30 : secs], GT_BIG | GT_GLOW, x, y + 48, 0xFFFFFFFFu);
        shown++;
    }
    for (int c = 0; c < 4; c++) st_prev[c] = st_now[c];
    if (shown) draw_gtext("PRESS START", GT_GLOW, 240, 200, COL_PROMPT);
    rr_player_out = counting || rr_restore_due > 0;
}
static void qa_regular_frame(void);
static void regular_frame(u32 task, int dt) {
    n_says = 0;
    unlock_everything();
    if (in_menus() && is_select(RDS16(NM_SCREEN)) && !menus_loading())   // (costume variants: variants.c)
        variant_select_frame(menu_record(RDS16(NM_SCREEN)));
    if (dbg_sel_action) {
        dbg_sel_result = dbg_sel_action < 0 ? menu_confirm(dbg_sel_screen, dbg_sel_item) : menu_choose(dbg_sel_screen, dbg_sel_item, dbg_sel_action);
        dbg_sel_action = 0;
    }
    screen_watch(dt);
    if (on_title() || intro_running()) booted = 1;
    splash_attract_service();                                  // (W9: SPLASH SCREENS / ATTRACT)
    regular_short_menus();                                     // (W9: ABBREVIATED MENUS in Regular)
    // the Custom Story row and the stories' list on the championship list (W5): the same list and launch as Arcade's
    champ_custom_defs();
    custom_label_lend();
    if (custom_open_pending) {
        custom_open_pending = 0;
        if (in_menus() && RDS16(NM_SCREEN) == SCR_CHAMPIONSHIP && !menus_loading()) list_open();
    }
    custom_frame();
    if (in_menus() && RDS16(NM_SCREEN) == SCR_CHAMPIONSHIP && !list_on && !custom_launch && !custom_open_pending) sp_custom = 0;
    regular_route(dt);                                         // (W8: F2's QUIT MATCH / RESET TO TITLE, Regular's way)
    regular_rumble();                                          // (W10: the game-menu Rumble's state; W9: its continue)
    if (qa_on == 1) { qa_frame(); draw_flush(task); return; }   // (a QA singles match: the bench works in both modes)
    if (qa_reg) qa_regular_frame();                            // (QA: Regular's own menus, driven)
    if (qa_st_result) { qa_st_force_frame(); qa_st_card_frame(); }   // (QA: the game's own story's results forced -- champloss; its card -- storyloop)
    if (operator_menu_frame(task)) return;
    draw_flush(task);
}

void arcade_frame(u32 task) {
    gameplay_share();
    { extern void parts_share(void); parts_share(); }
    u32 vi = RD32(NM_VI_COUNT);
    int dt = (int)(vi - last_vi);
    if (dt < 0 || dt > 10) dt = 1;
    last_vi = vi;
    frame_no += (u32)dt;
    phase_frames += dt;
    if (cont_player >= 0) cont_frames += dt;
    if (credit_flash > 0) credit_flash -= dt;
    if (!settings_loaded) load_settings();
    demo_table_removed();             // (2026-11-13, removal: the game's own demo table without a removed man, both modes)
    // (talk: the amount, | 0x10 Legends' lines, | 0x20 not WWE '13's; never 0x40 -- the AI voice's lines, dropped 2026-11-19)
    commentary_settings(comm_on, comm_volume, comm_talk | (comm_lines ? 0x10 : 0) | (comm_lines == 2 ? 0x20 : 0) | (comm_splice ? 0 : 0x80));
    commentary_frame();
    story_frame(sp_custom && phase == PLAY && (challenge_on || resume_pending));
    { extern void arena_raw_anim(void); arena_raw_anim(); }   // (RAW IS WAR's fist screens: arena.c)
    // (a story of ours: "gameover", no retries left -- the engine's phase 10. Arcade: GAME OVER, the attract. Regular
    // (W12, 2026-11-07): back to the title the way RESET TO TITLE goes (regular_route: the match left, the menus started
    // over on the title), where the story runner lets the story go (story_frame) -- as a game over is in the game.)
    if (story_active() && RD16(0x80097ED6u) == 10) {
        if (nm_arcade()) { if (phase == PLAY) start_game_over(); }
        else if (!reg_goal) reg_goal = 2;
    }
    // a story's match in an arena of ours (storyc.py: the node's venue the base, the arena in the pack's list): chosen
    // while the menus lead up to it; one of ours chosen so, and the next node's none, put back
    {   extern int story_xarena(void); extern int arena_picked(void);
        static int by_story;
        if (story_active() && in_menus()) {
            int a = story_xarena();
            if (a >= 10) { if (arena_picked() != a) arena_choose(a); by_story = 1; }
            else if (by_story) { arena_choose(-1); by_story = 0; }
        } else if (!story_active()) by_story = 0;
    }
    number_page_frame(0);                 // (W10b: the Rumble's NUMBER page counting by one, both modes)
    qa_press_start_second();              // (QA: the title's PRESS START, counted a second at a time)
    plat_announce_frame();                // (JR and King's frame, the exe's: the table top's record, a man up on it kept on it,
                                          //  them hidden with the table)
    arcctl_frame();
    draw_begin();
    RD32(FLIGHT) = 0x4152434Cu;   // 'ARCL'
    // (where the packs are: a QA run's exe makes them read-only -- in a Royal Rumble, 2026-10-27, something wrote 3.9 MB
    // of zeros from the start of the arcade's memory on, its numbers with it: the next write there is a crash report
    // naming what did it)
    plat_guard(FLIGHT + 0xF00u);
    RD32(FLIGHT + 0x04) = frame_no;  RD32(FLIGHT + 0x08) = (u32)phase;   RD32(FLIGHT + 0x0C) = (u32)rr_mode;
    RD32(FLIGHT + 0x10) = (u32)rr_player_out; RD32(FLIGHT + 0x14) = (u32)cont_player; RD32(FLIGHT + 0x18) = (u32)goal;
    RD32(FLIGHT + 0x1C) = RD32(NM_MODE); RD32(FLIGHT + 0x20) = (u32)RDS16(NM_SCREEN); RD32(FLIGHT + 0x24) = (u32)game_mode;
    RD32(FLIGHT + 0x28) = (u32)sp_kind; RD32(FLIGHT + 0x2C) = (u32)credits; RD32(FLIGHT + 0x30) = (u32)op_open;
    RD32(FLIGHT + 0x34) = (u32)rr_walk_in; RD32(FLIGHT + 0x38) = (u32)match_lost[0] | (u32)match_lost[1] << 8;
    RD32(FLIGHT + 0x3C) = (u32)lost_pending[0] | (u32)lost_pending[1] << 8; RD32(FLIGHT + 0x40) = (u32)active[0] | (u32)active[1] << 8;
    flight_more();
    { extern void arena_frame(void); arena_frame(); }   // (Revenge's arenas in the base arena's place: arena.c)
    { extern void arena_page_frame(int menus_on, int on_page);   // (any ARENA page past ten rows, both modes -- W6: arena.c)
      arena_page_frame(title_loaded(), in_menus() && RDS16(NM_SCREEN) == SCR_ARENA && !menus_loading() && scr_stable > 1); }
    menus_frame();   // (menus, both modes: the menu system's block -- the request a row of ours made, the select's picks; before
                     //  qa_state, so a request made this frame is armed in the frame the MATCH page is left)
    qa_state();   // (every frame, QA scenario or not: the exe writes it out only for a QA run, WCW_QA_STATE)
    if (dbg_passive) {
        if (dbg_sel_action) {
            dbg_sel_result = dbg_sel_action < 0 ? menu_confirm(dbg_sel_screen, dbg_sel_item) : menu_choose(dbg_sel_screen, dbg_sel_item, dbg_sel_action);
            dbg_sel_action = 0;
        }
        draw_flush(task); return;
    }
    // The seam between the two modes (2026-11-07): everything above is both modes' (settings, commentary, the story
    // runner, the announce table, ARCADE controls' frame, the arenas, QA's state); Regular has its own short frame
    // (regular_frame: the rest of what's universal, F2) and never reaches the coin-op below.
    if (!nm_arcade()) { regular_frame(task, dt); return; }
    n_says = 0;
    unlock_everything();
    tabs_without_belt();
    champ_survival_defs();
    champ_custom_defs();
    versus_links();                       // (champ_versus_defs only as the overlay loads: its rows' number is the build's)
    if (custom_open_pending) {
        custom_open_pending = 0;
        if (in_menus() && RDS16(NM_SCREEN) == SCR_CHAMPIONSHIP && !menus_loading()) list_open();
    }
    custom_frame();
    if (sv_open_pending) {
        sv_open_pending = 0;
        if (in_menus() && RDS16(NM_SCREEN) == SCR_CHAMPIONSHIP && !menus_loading()) survival_open();
    }
    if (vs_open_pending) {
        vs_open_pending = 0;
        if (in_menus() && RDS16(NM_SCREEN) == SCR_CHAMPIONSHIP && !menus_loading() && game_mode == GM_STORY && goal == G_NONE) vs_open();
    }
    if (vs_back_pending) {
        vs_back_pending = 0;
        if (in_menus() && RDS16(NM_SCREEN) == SCR_EXHIBITION && !menus_loading() && vs_solo() && goal == G_NONE) vs_back();
    }
    if (versus_menus()) exh_rows_fix();
    header_versus();
    players_page();
    if (in_menus() && is_select(RDS16(NM_SCREEN)) && !menus_loading())   // (costume variants: variants.c)
        variant_select_frame(menu_record(RDS16(NM_SCREEN)));
    champ_rumble_slot();
    if (rr_open_pending) {
        rr_open_pending = 0;
        if (in_menus() && RDS16(NM_SCREEN) == SCR_CHAMPIONSHIP && !menus_loading()) rr_open(0);
    }
    if (rr_mode == RR_SELECT && in_menus() && RDS16(NM_SCREEN) == SCR_CHAMPIONSHIP && !menus_loading() && scr_stable > 30) rr_mode = RR_OFF;
    // (a game-menu Rumble -- W10 -- has a match card and loading screens on its way: those don't let it go)
    if ((rr_mode == RR_START || rr_mode == RR_LIVE) && in_menus() && RDS16(NM_SCREEN) != SCR_MATCH &&
        !(gm_live && (RDS16(NM_SCREEN) == SCR_VS || RDS16(NM_SCREEN) == SCR_TRANS_A || RDS16(NM_SCREEN) == SCR_TRANS_B))) rr_mode = RR_OFF;
    // The Rumble's first two make their entrances before the bell, as the real one has it. One set
    // up again (a challenge's winner, the CPU Superstars still in the ring) is a match already on:
    // its entrances are skipped the game's own way (Start during the first stage shot).
    if (rr_mode == RR_START && rr_rebuild && RDS32(NM_MODE) == 0 && RDS16(NM_SCREEN) == SCR_MATCH &&
        RDS32(NM_ENTRANCE_STEP) == 5 && inject_frames == 0) inject_press(BTN_START);

    if (dbg_sel_action) {
        dbg_sel_result = dbg_sel_action < 0 ? menu_confirm(dbg_sel_screen, dbg_sel_item) : menu_choose(dbg_sel_screen, dbg_sel_item, dbg_sel_action);
        dbg_sel_action = 0;
    }
    if (qa_on == 1) { qa_frame(); draw_flush(task); return; }   // a QA singles match: no coins, menus or attract loop
    if (qa_on == 2) { qa_rumble(); qa_frame(); }               // a QA Royal Rumble: the arcade's own way, driven
    if (!qa_on) qa_story_frame();                              // (QA: a story of ours, driven)
    if (!qa_on) qa_versus_frame();                             // (QA: one player's Versus, driven)

    int coin = 0;
    for (int i = 0; i < 2; i++) {
        int c = key_edge(i ? SC_6 : SC_5) || pad_coin_latch[i];
        pad_coin_latch[i] = 0;
        if (c && !op_open) { if (credits < 9) credits++; coin = 1; }
    }
    if (coin) {
        flight_event(FL_COIN, (u32)credits, 0);
        credit_flash = 180;
        if (coin_sound > 0) sfx_pending = coin_sfx[coin_sound];   // (played from the controller hook)
    }
    int kstart1 = key_edge(SC_1), kstart2 = key_edge(SC_2);
    if (operator_menu_frame(task)) return;     // (F2: open, it is the whole frame)

    u16 pr[2] = { take_pressed(0), take_pressed(1) };
    int start[2] = { kstart1 || (pr[0] & BTN_START), kstart2 || (pr[1] & BTN_START) };
    // (QA, qa_p2: player 2's Start that many frames into a game -- a scripted second controller's doesn't reach the
    // game's controller 2; qa_p2_after_op: counted only once qa_op is done)
    { static int qa_p2_frames; int q = active[0] ? 1 : 0; if (phase == PLAY && qa_p2 > 0 && !active[q] && (!qa_p2_after_op || dbg_op_done) && ++qa_p2_frames == qa_p2) start[q] = 1; }   // (the other player)
    if (qv_p2_start) { qv_p2_start = 0; if (!active[1]) start[1] = 1; }   // (QA qa_versus_p2: the challenger)

    // the intro movie plays in full, at boot and in attract (Start skips it, as in the game)
    intro_service();
    if (on_title() || intro_running()) booted = 1;
    splash_attract_service();                 // (W9: SPLASH SCREENS / ATTRACT)

    screen_watch(dt);                         // (menu screen bookkeeping)

    switch (phase) {
    case ATTRACT: {
        demo_label_off();
        // self test (capture runs): a coin and Start a few seconds after the first title
        if (selftest && !selftest_done && on_title() && phase_frames > 180) {
            selftest_done = 1;
            credits++;
            start[0] = 1;
        }
        for (int pl = 0; pl < 2; pl++) {
            if (start[pl] && booted && pay()) {
                active[0] = active[1] = 0;
                active[pl] = 1;
                port_player[0] = pl; port_player[1] = pl ^ 1;
                game_mode = GM_STORY;
                match_armed = 0;
                set_goal(G_STORY, 0);
                set_phase(PLAY);
                break;
            }
        }
        if (phase != ATTRACT) break;
        // INSERT COIN flashing, the way a coin-op asks for one; PRESS START once there is a credit.
        // One line in the game's lettering, the same on the intro, the title and the demo matches.
        if (can_start()) say_text("PRESS START", GT_BIG | GT_GLOW, 240, 178, 0xFFFFFFFFu);
        else if (coin_lit()) say_text("INSERT COIN", GT_BIG | GT_GLOW, 240, 178, 0xFFFFFFFFu);
        draw_credits(28);
        break;
    }
    case PLAY: {
        // a player joins: coin + Start on their controller (or key 1 / 2)
        for (int pl = 0; pl < 2; pl++)
            if (!active[pl] && start[pl] && cont_player != pl && pay()) {
                active[pl] = 1;
                if (game_mode == GM_STORY) {
                    // HERE COMES A NEW CHALLENGER! at once, whatever the story is doing: the bell
                    // in a match or an entrance, a deep hit elsewhere
                    challenger_frames = 150;
                    challenge_on = 1; challenge_played = 0; challenger = pl; resume_pending = 0;
                    challenge_old = RDS32(NM_MODE) == -2 || RDS16(NM_SCREEN) == SCR_MATCH;
                    if (sp_kind == SP_RUMBLE && match_running()) rumble_capture();
                    sfx_pending = (RDS32(NM_MODE) == -2 || RDS16(NM_SCREEN) == SCR_MATCH) ? SFX_BELL : SFX_IMPACT;
                }
            }
        // Start with a credit (not free play) during the player's match: his power meter fills up,
        // as on an arcade machine (one credit; the controller's Start doesn't pause then: the pad hook)
        for (int pl = 0; pl < 2; pl++)
            if (start[pl] && power_start_ok(pl) && pay()) power_fill(pl);
        watch_match();
        menu_idle(dt);                       // (W11: left alone at a menu -> back to the attract)
        // (... then nothing more of a game this frame: the routing below would take the game back to Story Mode's list
        //  -- no players, game mode NONE -> STORY -- over the title the game over asked for; 2026-11-07)
        if (phase != PLAY) break;
        // a challenge match over with neither player beaten: the one challenged keeps their place
        if (challenge_old && in_menus() && RDS16(NM_SCREEN) != SCR_MATCH) challenge_old = 0;   // (that match left)
        if (challenge_on && challenge_played && !match_running() && in_menus()) challenge_decided(challenger);
        route(dt);
        resume_single();
        // back on the championship list with nothing to pick up: single player starts over
        if (!resume_pending && game_mode == GM_STORY && in_menus() && RDS16(NM_SCREEN) == SCR_CHAMPIONSHIP) {
            sp_kind = SP_NONE;
            if (!custom_launch && !custom_open_pending) sp_custom = 0;
            if (goal == G_NONE && !vs_open_pending) sp_versus = 0;     // (one player's Versus left: on the list again)
            if (vs_cursor_pending && goal == G_NONE && !menus_loading()) {
                vs_cursor_pending = 0;
                if (champ_versus_on()) RD8(menu_record(SCR_CHAMPIONSHIP) + 5) = CHAMP_VERSUS_ROW;
            }
        }

        // where the players are going: one player Story Mode, two Versus
        if (cont_player < 0 && !lost_pending[0] && !lost_pending[1]) {
            int want = (active[0] && active[1]) ? GM_VERSUS : GM_STORY;
            if (want != game_mode) {
                game_mode = want;
                // a challenger stops the story match after the announcement; a player dropping out
                // of Versus ends the match there (one player's Versus: back to its menus, where single player was --
                // the challenge's winner carries on there)
                set_goal(want == GM_VERSUS || sp_versus ? G_VERSUS : G_STORY, want == GM_VERSUS ? 150 : 0);
                if (want == GM_VERSUS) leave_fast = 1;
            } else if (short_menus && goal == G_NONE && in_menus() && scr_stable > 2 && is_main_page(RDS16(NM_SCREEN)) &&   // (off: the main menu is theirs)
                       !(game_mode == GM_STORY && RDS16(NM_SCREEN) == SCR_CHAMPIONSHIP)) {   // (Story starts there)
                // the game went back to its main menu or title (a story ended, results: Quit, ...; one player's
                // Versus: its menus, as two players')
                set_goal(versus_menus() ? G_VERSUS : G_STORY, 0);
            }
        }
        // Story Mode: the chapter card is skipped, the rules (fixed in the story) go by at once,
        // the match card after a moment (A moves it on sooner) -- not one player's Versus: its pages are Versus's
        if (short_menus && game_mode == GM_STORY && !sp_versus && goal == G_NONE && cont_player < 0 && in_menus()) {   // (W9: ABBREVIATED MENUS)
            s16 scr = RDS16(NM_SCREEN);
            s32 step = RDS32(NM_SCENE_STEP);
            if (scr != SCR_STORY_CARD) card_confirmed = 0;
            if (scr == SCR_STORY_CARD && !dbg_no_card_skip) {
                story_card_skip(scr, step);   // (the chapter card skipped: story_card_skip, shared with Regular's)
            } else if (scr == SCR_MATCH_RESULTS && sp_kind == SP_RUMBLE && !menus_loading() && scr_stable > 2) {
                // after the Royal Rumble, its Multi Play results table: its Next, at once (to the list)
                // (QA: what the game's Next gave, and how many times -- the table that wouldn't go, 2026-11-07)
                { extern u32 dbg_rr_next; int nx = menu_choose_action(scr, ACT_RESULTS_NEXT);
                  dbg_rr_next = ((u32)nx & 0xFFFFu) | (((dbg_rr_next >> 16) + 1u) << 16); }
                scr_stable = 0;
            } else if (scr == SCR_ARENA && sv_setup && !menus_loading() && scr_stable > 2) {
                menu_confirm(scr, -1);           // Survival's ARENA: the one the page has
                scr_stable = 0;
            } else if (!menus_loading() && ((scr == SCR_RULES && scr_stable > dbg_rules_wait && !dbg_no_rules_skip) || (scr == SCR_VS && scr_stable > 300))) {
                menu_confirm(scr, -1);
                scr_stable = 0;
            }
        }

        if (challenger_frames > 0 || (goal == G_VERSUS && leave_fast && !vs_solo())) {   // (one player's Versus' QUIT MATCH: no challenger)
            if (challenger_frames > 0) challenger_frames -= dt;
            draw_gtext("HERE COMES A", GT_GLOW, 240, 84, 0xFFE040FFu);
            draw_gtext("NEW CHALLENGER!", GT_BIG | GT_GLOW, 240, 100, 0xFF4030FFu);
        }
        continue_screen(pr, start);
        if (phase != PLAY) break;
        // the other player's invitation to join (INSERT COIN flashing), the credits after a coin
        if (cont_player < 0 && challenger_frames <= 0 && goal == G_NONE && phase == PLAY) {
            for (int pl = 0; pl < 2; pl++) {
                if (active[pl] || (!can_start() && !coin_lit())) continue;
                const char* w = can_start() ? (pl == 0 ? "1P PRESS START" : "2P PRESS START")
                                            : (pl == 0 ? "1P INSERT COIN" : "2P INSERT COIN");
                draw_gtext(w, GT_GLOW, pl == 0 ? 72 : 408, 4, pl == 0 ? 0xFF6050FFu : 0x70D8FFFFu);
            }
            if (credit_flash > 0) draw_credits(28);
        }
        break;
    }
    case GAMEOVER: {
        route(dt);
        if (!on_title() && !quiet_over) draw_gtext("GAME OVER", GT_BIG | GT_GLOW, 240, 96, 0xFF4030FFu);
        draw_credits(28);
        if (goal == G_NONE && on_title()) { quiet_over = 0; set_phase(ATTRACT); }
        if (phase_frames > 60 * 60) { goal = G_NONE; quiet_over = 0; set_phase(ATTRACT); } // safety
        break;
    }
    }

    // ARCADE controls: the arrow over whoever each player is on
    if (arc_controls && phase == PLAY && match_running() && !op_open && cont_player < 0)
        for (int port = 0; port < 2; port++) {
            int pl = port_player[port];
            if (active[pl]) arcctl_draw(port, pl == 0 ? 0xFF5040u : 0x60D0FFu);
        }
    drive_title();
    draw_flush(task);
}
#endif

#ifndef ARCADE_TEST
static u32 logic_settings_share_ptrs[217] __attribute__((aligned(8)));
static int logic_settings_shared;
void logic_settings_share(void) {
    if (logic_settings_shared) return;
    logic_settings_shared = 1;
    extern int sv_size, sv_pick, sv_pick_b, sv_rules_set;
    extern u32 sv_rules_word;
    extern int teams_trace, qa_sv_p1, qa_sv_taunt_stock, qa_tag_reach, qa_apron;
    extern int qa_lj_behind, qa_lj_set, qa_lj_cam[4], qa_gr_taunt;
    extern u16 variant_qa_random;
    extern u32 dbg_tron_any;
    extern float qa_cam[7];
    u32* p = logic_settings_share_ptrs;
    int k = 0;
    p[k++] = (u32)(volatile void*)&mode_latched;
    p[k++] = (u32)&mode_running;
    p[k++] = (u32)&mode_next;
    p[k++] = (u32)&mode_sv_seen;
    p[k++] = (u32)&mode_migrated;
    p[k++] = (u32)&free_play;
    p[k++] = (u32)&continue_secs;
    p[k++] = (u32)&attract_demos;
    p[k++] = (u32)&fast_getup;
    p[k++] = (u32)&titantron;
    p[k++] = (u32)&full_entrances;
    p[k++] = (u32)&selftest;
    p[k++] = (u32)&unlock_all;
    p[k++] = (u32)&rumble_ai;
    p[k++] = (u32)&coin_sound;
    p[k++] = (u32)&ann_on;
    p[k++] = (u32)&pic_window;
    p[k++] = (u32)&pic_shape;
    p[k++] = (u32)&pic_smooth;
    p[k++] = (u32)&pic_limit;
    p[k++] = (u32)&pic_crt;
    p[k++] = (u32)&pic_hdr;
    p[k++] = (u32)&host_volume;
    p[k++] = (u32)&host_rumble;
    p[k++] = (u32)&host_deadzone;
    p[k++] = (u32)&comm_on;
    p[k++] = (u32)&comm_volume;
    p[k++] = (u32)&comm_talk;
    p[k++] = (u32)&comm_lines;
    p[k++] = (u32)&comm_splice;
    p[k++] = (u32)&tron_screens;
    p[k++] = (u32)&tron_live;
    p[k++] = (u32)&rumble_no_women;
    p[k++] = (u32)&rumble_entrant_cam;
    p[k++] = (u32)&rumble_ring_cam;
    p[k++] = (u32)&rumble_one_each;
    p[k++] = (u32)&pad_swap;
    p[k++] = (u32)&custom_story;
    p[k++] = (u32)&merge_next;
    p[k++] = (u32)&merge_running;
    p[k++] = (u32)&rumble_size;
    p[k++] = (u32)&rumble_interval;
    p[k++] = (u32)&rumble_ring;
    p[k++] = (u32)&rumble_start4;
    p[k++] = (u32)&menu_idle_secs;
    p[k++] = (u32)&arcade_speed;
    p[k++] = (u32)&speed_boost;
    p[k++] = (u32)&settings_loaded;
    p[k++] = (u32)&rr_cont_on;
    p[k++] = (u32)&short_menus;
    p[k++] = (u32)&splash_on;
    p[k++] = (u32)&attract_on;
    p[k++] = (u32)&rules_preset_on;
    p[k++] = (u32)&arc_controls;
    p[k++] = (u32)&ctl_migrated;
    p[k++] = (u32)&dbg_ctl_loaded;
    p[k++] = (u32)&dbg_ctl_saved;
    p[k++] = (u32)&dbg_ctl_saves;
    p[k++] = (u32)roster_opt;
    p[k++] = (u32)roster_live;
    p[k++] = (u32)&roster_opt_loaded;
    p[k++] = (u32)&arcade_extras_in;
    p[k++] = (u32)&lj_count;
    p[k++] = (u32)&lj_pick;
    p[k++] = (u32)&lj_variant;
    p[k++] = (u32)&sv_size;
    p[k++] = (u32)&sv_pick;
    p[k++] = (u32)&sv_pick_b;
    p[k++] = (u32)&sv_rules_word;
    p[k++] = (u32)&sv_rules_set;
    p[k++] = (u32)&qa_ctlmode;
    p[k++] = (u32)&qa_ctlmap;
    p[k++] = (u32)&qa_on;
    p[k++] = (u32)qa_w;
    p[k++] = (u32)&qa_rules;
    p[k++] = (u32)&qa_setup_flags;
    p[k++] = (u32)&qa_demo_set;
    p[k++] = (u32)qa_c;
    p[k++] = (u32)&qa_arena;
    p[k++] = (u32)&qa_arena2;
    p[k++] = (u32)&qa_ringstage;
    p[k++] = (u32)&qa_walls;
    p[k++] = (u32)qa_ctl;
    p[k++] = (u32)&qa_special;
    p[k++] = (u32)&qa_over_wait;
    p[k++] = (u32)&qa_matches;
    p[k++] = (u32)&qa_fslot;
    p[k++] = (u32)&qa_bs;
    p[k++] = (u32)&qa_rr_ports;
    p[k++] = (u32)&qa_rr_folders;
    p[k++] = (u32)&qa_rr_first;
    p[k++] = (u32)&qa_rr_out;
    p[k++] = (u32)&qa_rr_out_after;
    p[k++] = (u32)&qa_rr_ring;
    p[k++] = (u32)&qa_extras;
    p[k++] = (u32)&qa_extras_rule;
    p[k++] = (u32)&qa_extras_wait;
    p[k++] = (u32)&qa_lumberjacks;
    p[k++] = (u32)&qa_survivor;
    p[k++] = (u32)&qa_sv_elim;
    p[k++] = (u32)&teams_trace;
    p[k++] = (u32)&qa_sv_p1;
    p[k++] = (u32)&qa_sv_menu;
    p[k++] = (u32)&qa_sv_size;
    p[k++] = (u32)&qa_sv_mask;
    p[k++] = (u32)&qa_m7_walk;
    p[k++] = (u32)&qa_m7_key;
    p[k++] = (u32)&qa_m7_row;
    p[k++] = (u32)&qa_sv_rules_co;
    p[k++] = (u32)&qa_sv_taunt_stock;
    p[k++] = (u32)&qa_tag_reach;
    p[k++] = (u32)&qa_sameperson;
    p[k++] = (u32)&qa_apron;
    p[k++] = (u32)&qa_tl_state;
    p[k++] = (u32)&qa_lj_out;
    p[k++] = (u32)&qa_lj_esc;
    p[k++] = (u32)&qa_lj_brawl;
    p[k++] = (u32)&qa_lj_p1;
    p[k++] = (u32)&qa_lj_menu;
    p[k++] = (u32)&qa_lj_trace;
    p[k++] = (u32)&qa_lj_behind;
    p[k++] = (u32)&qa_lj_set;
    p[k++] = (u32)qa_lj_cam;
    p[k++] = (u32)&qa_camprobe;
    p[k++] = (u32)&qa_gr_p1;
    p[k++] = (u32)&qa_gr_taunt;
    p[k++] = (u32)qa_lj_w;
    p[k++] = (u32)&qa_void_off;
    p[k++] = (u32)&qa_area_trace;
    p[k++] = (u32)&qa_outfight;
    p[k++] = (u32)&qa_of_a;
    p[k++] = (u32)&qa_of_b;
    p[k++] = (u32)&qa_of_stage;
    p[k++] = (u32)&qa_of_wx;
    p[k++] = (u32)&qa_rr_ring_first;
    p[k++] = (u32)qa_watch;
    p[k++] = (u32)&qa_table;
    p[k++] = (u32)&qa_headgrab;
    p[k++] = (u32)&qa_pspecial;
    p[k++] = (u32)&qa_p2;
    p[k++] = (u32)&qa_p2_after_op;
    p[k++] = (u32)&qa_story;
    p[k++] = (u32)&qa_versus;
    p[k++] = (u32)&qa_versus_p2;
    p[k++] = (u32)&qa_variant;
    p[k++] = (u32)&qv_tour;
    p[k++] = (u32)&qv_random;
    p[k++] = (u32)&variant_qa_random;
    p[k++] = (u32)&dbg_tron_any;
    p[k++] = (u32)qa_cam;
    p[k++] = (u32)&qa_cam_from;
    p[k++] = (u32)&qa_op;
    p[k++] = (u32)&qa_op_at;
    p[k++] = (u32)&qa_bind_row;
    p[k++] = (u32)&dbg_list_label;
    p[k++] = (u32)&qa_ffrom;
    p[k++] = (u32)&qa_fto;
    p[k++] = (u32)&qa_fas;
    p[k++] = (u32)&qa_fcycle;
    p[k++] = (u32)&qa_fsub;
    p[k++] = (u32)&qa_animcols;
    p[k++] = (u32)&qa_modes;
    p[k++] = (u32)&qa_reg;
    p[k++] = (u32)&qa_reg_right;
    p[k++] = (u32)&qa_reg_order;
    p[k++] = (u32)&qa_reg_player;
    p[k++] = (u32)qa_out_p;
    p[k++] = (u32)&qa_rr_credits;
    p[k++] = (u32)&qa_st_own;
    p[k++] = (u32)&qa_st_result;
    p[k++] = (u32)&qa_st_no;
    p[k++] = (u32)&qa_st_p1;
    p[k++] = (u32)&qa_st_row;
    p[k++] = (u32)&op_open;
    p[k++] = (u32)&op_paused;
    p[k++] = (u32)&menu_page;
    p[k++] = (u32)&menu_sel;
    p[k++] = (u32)&menu_top;
    p[k++] = (u32)&speed_pct;
    p[k++] = (u32)&wiz_player;
    p[k++] = (u32)&wiz_step;
    p[k++] = (u32)&wiz_sub;
    p[k++] = (u32)&wiz_starts;
    p[k++] = (u32)&wiz_result;
    p[k++] = (u32)&bind_on;
    p[k++] = (u32)&bind_dev;
    p[k++] = (u32)&bind_row;
    p[k++] = (u32)&bind_drain;
    p[k++] = (u32)&bind_last;
    p[k++] = (u32)&bind_begins;
    p[k++] = (u32)&bind_sets;
    p[k++] = (u32)&qa_pic_walk;
    p[k++] = (u32)&quiet_over;
    p[k++] = (u32)&reg_goal;
    p[k++] = (u32)&reg_pressed;
    p[k++] = (u32)&phase;
    p[k++] = (u32)&goal;
    p[k++] = (u32)active;
    p[k++] = (u32)&game_mode;
    p[k++] = (u32)&sp_versus;
    p[k++] = (u32)&sp_kind;
    p[k++] = (u32)&sp_custom;
    p[k++] = (u32)&custom_launch;
    p[k++] = (u32)&challenge_on;
    p[k++] = (u32)&challenge_played;
    p[k++] = (u32)&challenger;
    p[k++] = (u32)&resume_pending;
    p[k++] = (u32)&rr_player_out;
    p[k++] = (u32)&rr_restore_due;
    p[k++] = (u32)&leave_fast;
    p[k++] = (u32)&sfx_pending;
    p[k++] = (u32)&dbg_op_done;
    p[k++] = (u32)pad_prev;
    p[k++] = (u32)pad_stick;
    p[k++] = (u32)key_latch;
    p[k++] = 0u;   // (set_goal is native in native_logic_core.cpp)
    p[k++] = 0u;   // (start_game_over is native in native_logic_core.cpp)
    (void)k;
    plat_logic_settings_share((u32)logic_settings_share_ptrs);
}

static u32 logic_menus_share_ptrs[67] __attribute__((aligned(8)));
static u8 logic_menus_scratch[64] __attribute__((aligned(8)));
static int logic_menus_shared;
void logic_menus_share(void) {
    if (logic_menus_shared) return;
    logic_menus_shared = 1;
    logic_settings_share();
    extern int sv_size, sv_pick, sv_pick_b, dbg_no_rumble_ai;
    u32* p = logic_menus_share_ptrs;
    int k = 0;
    p[k++] = (u32)&dbg_no_load_route;
    p[k++] = (u32)&sfx_pending;
    p[k++] = (u32)&list_on;
    p[k++] = (u32)&list_top;
    p[k++] = (u32)&list_pick_pending;
    p[k++] = (u32)&list_back_pending;
    p[k++] = (u32)&list_why;
    p[k++] = (u32)&custom_story;
    p[k++] = (u32)&custom_launch;
    p[k++] = (u32)&sp_custom;
    p[k++] = (u32)story_tex;
    p[k++] = (u32)story_tex_ok;
    p[k++] = (u32)label_custom_story;
    p[k++] = (u32)label_survivor;
    p[k++] = (u32)label_lj_count;
    p[k++] = (u32)&dbg_list_label;
    p[k++] = (u32)card_defs;
    p[k++] = (u32)&dbg_passive;
    p[k++] = (u32)menus_block;
    p[k++] = (u32)&sv_size;
    p[k++] = (u32)&sv_pick;
    p[k++] = (u32)&sv_pick_b;
    p[k++] = (u32)&lj_count;
    p[k++] = (u32)&lj_pick;
    p[k++] = (u32)&lj_variant;
    p[k++] = (u32)&fast_getup;
    p[k++] = (u32)&sv_menu;
    p[k++] = (u32)&lj_menu;
    p[k++] = (u32)&mp_lj_row;
    p[k++] = (u32)&mp_sv_row;
    p[k++] = (u32)&lj_row_shown;
    p[k++] = (u32)&sv_row_shown;
    p[k++] = (u32)&sv_mc;
    p[k++] = (u32)&sv_mp;
    p[k++] = (u32)&lj_mc;
    p[k++] = (u32)&lj_mp;
    p[k++] = (u32)&dbg_lj_reg;
    p[k++] = (u32)&dbg_sv_reg;
    p[k++] = (u32)&unlock_all;
    p[k++] = (u32)&card_confirmed;
    p[k++] = (u32)&scr_stable;
    p[k++] = (u32)&card_tally;
    p[k++] = (u32)&dbg_card_next;
    p[k++] = (u32)&inject_bits;
    p[k++] = (u32)&inject_frames;
    p[k++] = (u32)&arcade_speed;
    p[k++] = (u32)&speed_boost;
    p[k++] = (u32)&dbg_match_steps;
    p[k++] = (u32)&dbg_match_extra;
    p[k++] = (u32)&goal;
    p[k++] = (u32)&leave_fast;
    p[k++] = (u32)&goal_wait;
    p[k++] = (u32)&short_menus;
    p[k++] = (u32)&phase;
    p[k++] = (u32)&game_mode;
    p[k++] = (u32)&cont_player;
    p[k++] = (u32)&frame_no;
    p[k++] = (u32)&qa_modes;
    p[k++] = (u32)&qa_press_start_ok;
    p[k++] = (u32)&qa_ps_shown;
    p[k++] = (u32)says;
    p[k++] = (u32)&n_says;
    p[k++] = (u32)&qa_on;
    p[k++] = (u32)&qa_rules;
    p[k++] = (u32)&dbg_rumble_rules_default;
    p[k++] = (u32)&dbg_no_rumble_ai;
    p[k++] = (u32)logic_menus_scratch;
    (void)k;
    plat_logic_menus_share((u32)logic_menus_share_ptrs);
}

static char logic_str_pool[2048] __attribute__((aligned(4)));
static u32 logic_core_share_ptrs[273] __attribute__((aligned(8)));
static int logic_core_shared;
void logic_core_share(void) {
    if (logic_core_shared) return;
    logic_core_shared = 1;
    logic_rt_share();
    logic_rumble_share();
    logic_settings_share();
    logic_menus_share();
    extern int qa_sv_p1, qa_apron, qa_gr_taunt;
    extern float qa_cam[7];
    extern u32 dbg_pal_wm, dbg_pal_room, dbg_pal_calls;
    extern u32 dbg_sv_boxes, dbg_sv_panel_calls, dbg_sv_panel_last, dbg_sv_rules_qa;
    extern u32 dbg_tl_calls, dbg_tl_dropped, dbg_tl_partner;
    extern u32 dbg_tron[16], dbg_zfill, dbg_jk_sounds, dbg_story_branch;
    u32* p = logic_core_share_ptrs;
    int k = 0;
    // Core arcade/game state
    p[k++] = (u32)&phase;
    p[k++] = (u32)&phase_frames;
    p[k++] = (u32)&frame_no;
    p[k++] = (u32)&credits;
    p[k++] = (u32)&booted;
    p[k++] = (u32)&last_vi;
    p[k++] = (u32)&credit_flash;
    p[k++] = (u32)active;
    p[k++] = (u32)port_player;
    p[k++] = (u32)&game_mode;
    p[k++] = (u32)&challenger_frames;
    p[k++] = (u32)&cont_player;
    p[k++] = (u32)&cont_frames;
    p[k++] = (u32)lost_pending;
    p[k++] = (u32)slot_owner;
    p[k++] = (u32)&match_armed;
    p[k++] = (u32)match_lost;
    p[k++] = (u32)&goal;
    p[k++] = (u32)&goal_frames;
    p[k++] = (u32)&goal_wait;
    p[k++] = (u32)&leave_asked;
    p[k++] = (u32)&leave_asked_at;
    p[k++] = (u32)&banner_paused;
    p[k++] = (u32)&leave_fast;
    p[k++] = (u32)&sfx_pending;
    p[k++] = (u32)&scr_prev;
    p[k++] = (u32)&scr_stable;
    p[k++] = (u32)&card_confirmed;
    p[k++] = (u32)&card_tally;
    p[k++] = (u32)&dbg_no_card_skip;
    p[k++] = (u32)&dbg_no_rules_skip;
    p[k++] = (u32)&dbg_rules_wait;
    p[k++] = (u32)&dbg_no_load_route;
    p[k++] = (u32)&op_open;
    p[k++] = (u32)&op_paused;
    p[k++] = (u32)&quiet_over;
    p[k++] = (u32)&reg_goal;
    p[k++] = (u32)&reg_pressed;
    p[k++] = (u32)&title_seen;
    p[k++] = (u32)&menu_idle_frames;
    // Settings read by core & QA
    p[k++] = (u32)&settings_loaded;
    p[k++] = (u32)&free_play;
    p[k++] = (u32)&continue_secs;
    p[k++] = (u32)&attract_demos;
    p[k++] = (u32)&titantron;
    p[k++] = (u32)&selftest;
    p[k++] = (u32)&selftest_done;
    p[k++] = (u32)&coin_sound;
    p[k++] = (u32)&comm_on;
    p[k++] = (u32)&comm_volume;
    p[k++] = (u32)&comm_talk;
    p[k++] = (u32)&comm_lines;
    p[k++] = (u32)&comm_splice;
    p[k++] = (u32)&menu_idle_secs;
    p[k++] = (u32)&rr_cont_on;
    p[k++] = (u32)&short_menus;
    p[k++] = (u32)&splash_on;
    p[k++] = (u32)&attract_on;
    p[k++] = (u32)&arc_controls;
    p[k++] = (u32)&mode_next;
    p[k++] = (u32)&mode_migrated;
    p[k++] = (u32)&mode_sv_seen;
    p[k++] = (u32)&ctl_migrated;
    p[k++] = (u32)&dbg_ctl_loaded;
    p[k++] = (u32)&dbg_ctl_saved;
    p[k++] = (u32)&dbg_ctl_saves;
    p[k++] = (u32)&menu_page;
    p[k++] = (u32)&menu_sel;
    p[k++] = (u32)&menu_top;
    p[k++] = (u32)&qa_pic_walk;
    // Operator wizard / bind & input latches
    p[k++] = (u32)&wiz_player;
    p[k++] = (u32)&wiz_step;
    p[k++] = (u32)&wiz_sub;
    p[k++] = (u32)&wiz_starts;
    p[k++] = (u32)&wiz_result;
    p[k++] = (u32)&bind_on;
    p[k++] = (u32)&bind_drain;
    p[k++] = (u32)&bind_last;
    p[k++] = (u32)&bind_begins;
    p[k++] = (u32)&bind_sets;
    p[k++] = (u32)pad_prev;
    p[k++] = (u32)pad_latch;
    p[k++] = (u32)pad_stick;
    p[k++] = (u32)key_latch;
    // Menu / Story / Rumble shared state
    p[k++] = (u32)&list_on;
    p[k++] = (u32)&list_top;
    p[k++] = (u32)&list_pick_pending;
    p[k++] = (u32)&list_back_pending;
    p[k++] = (u32)&list_why;
    p[k++] = (u32)&custom_launch;
    p[k++] = (u32)&custom_open_pending;
    p[k++] = (u32)&sp_custom;
    p[k++] = (u32)&sp_versus;
    p[k++] = (u32)&vs_open_pending;
    p[k++] = (u32)&vs_back_pending;
    p[k++] = (u32)&vs_cursor_pending;
    p[k++] = (u32)&sv_open_pending;
    p[k++] = (u32)&sv_setup;
    p[k++] = (u32)&sv_menu;
    p[k++] = (u32)&lj_menu;
    p[k++] = (u32)&mp_lj_row;
    p[k++] = (u32)&mp_sv_row;
    p[k++] = (u32)&lj_row_shown;
    p[k++] = (u32)&sv_row_shown;
    p[k++] = (u32)&sv_mc;
    p[k++] = (u32)&sv_mp;
    p[k++] = (u32)&lj_mc;
    p[k++] = (u32)&lj_mp;
    p[k++] = (u32)&dbg_lj_nav;
    p[k++] = (u32)&dbg_lj_reg;
    p[k++] = (u32)&dbg_sv_reg;
    p[k++] = (u32)&dbg_sv_nav;
    p[k++] = (u32)&rr_mode;
    p[k++] = (u32)&rr_open_pending;
    p[k++] = (u32)&rr_rebuild;
    p[k++] = (u32)&rr_num_offset;
    p[k++] = (u32)&rr_player_out;
    p[k++] = (u32)reg_cont;
    p[k++] = (u32)&rr_restore_due;
    p[k++] = (u32)&rr_walk_in;
    p[k++] = (u32)&rr_back_slot;
    p[k++] = (u32)&gm_on;
    p[k++] = (u32)&gm_live;
    p[k++] = (u32)&np_rows_up;
    // Single-player challenge, inject & says
    p[k++] = (u32)&sp_kind;
    p[k++] = (u32)&sp_belt;
    p[k++] = (u32)&sp_pick;
    p[k++] = (u32)&sp_costume;
    p[k++] = (u32)&challenge_on;
    p[k++] = (u32)&challenge_played;
    p[k++] = (u32)&challenger;
    p[k++] = (u32)&challenge_old;
    p[k++] = (u32)&resume_pending;
    p[k++] = (u32)&inject_bits;
    p[k++] = (u32)&inject_frames;
    p[k++] = (u32)says;
    p[k++] = (u32)&n_says;
    p[k++] = (u32)&qa_press_start_ok;
    p[k++] = (u32)&qa_ps_shown;
    p[k++] = (u32)&dbg_sel_screen;
    p[k++] = (u32)&dbg_sel_item;
    p[k++] = (u32)&dbg_sel_action;
    p[k++] = (u32)&dbg_sel_result;
    p[k++] = (u32)&dbg_keep_voice;
    p[k++] = (u32)&dbg_no_players;
    p[k++] = (u32)&dbg_demo_venue;
    // Debug & QA state from logic.c
    p[k++] = (u32)&dbg_sfx;
    p[k++] = (u32)&dbg_inject;
    p[k++] = (u32)&dbg_inject_frames;
    p[k++] = (u32)&dbg_passive;
    p[k++] = (u32)&dbg_power_fills;
    p[k++] = (u32)&dbg_menu_idle;
    p[k++] = (u32)&dbg_leave_retries;
    p[k++] = (u32)&dbg_menu_cam;
    p[k++] = (u32)&dbg_op_done;
    p[k++] = (u32)&dbg_story_tex;
    p[k++] = (u32)&dbg_number_setups;
    p[k++] = (u32)&dbg_rumble_rules_default;
    p[k++] = (u32)&dbg_back_in;
    p[k++] = (u32)&dbg_rr_next;
    p[k++] = (u32)&dbg_rr_kept_out;
    p[k++] = (u32)&dbg_legdrops;
    p[k++] = (u32)&qa_put_outs;
    p[k++] = (u32)&sp_caught;
    p[k++] = (u32)&qa_on;
    p[k++] = (u32)qa_w;
    p[k++] = (u32)qa_c;
    p[k++] = (u32)&qa_arena;
    p[k++] = (u32)&qa_arena2;
    p[k++] = (u32)qa_ctl;
    p[k++] = (u32)&qa_special;
    p[k++] = (u32)&qa_matches;
    p[k++] = (u32)&qa_demo_set;
    p[k++] = (u32)&qa_rules;
    p[k++] = (u32)&qa_setup_flags;
    p[k++] = (u32)&qa_camprobe;
    p[k++] = (u32)&qa_walls;
    p[k++] = (u32)&qa_ringstage;
    p[k++] = (u32)&qa_fslot;
    p[k++] = (u32)&qa_fsub;
    p[k++] = (u32)&qa_animcols;
    p[k++] = (u32)&qa_over_wait;
    p[k++] = (u32)&qa_forced;
    p[k++] = (u32)&qa_last_entry;
    p[k++] = (u32)&qa_bs;
    p[k++] = (u32)&qa_bs_tries;
    p[k++] = (u32)&qa_bs_grabs;
    p[k++] = (u32)&qa_bs_held;
    p[k++] = (u32)&qa_story;
    p[k++] = (u32)&qa_versus;
    p[k++] = (u32)&qa_versus_p2;
    p[k++] = (u32)&qa_variant;
    p[k++] = (u32)&qv_tour;
    p[k++] = (u32)&qv_random;
    p[k++] = (u32)&qa_table;
    p[k++] = (u32)&qa_headgrab;
    p[k++] = (u32)&qa_pspecial;
    p[k++] = (u32)&qa_p2;
    p[k++] = (u32)&qa_p2_after_op;
    p[k++] = (u32)&qa_rr_out;
    p[k++] = (u32)&qa_rr_out_after;
    p[k++] = (u32)&qa_rr_ring;
    p[k++] = (u32)&qa_rr_ring_first;
    p[k++] = (u32)&qa_rr_credits;
    p[k++] = (u32)&qa_extras;
    p[k++] = (u32)&qa_extras_rule;
    p[k++] = (u32)&qa_extras_wait;
    p[k++] = (u32)&qa_lumberjacks;
    p[k++] = (u32)qa_lj_w;
    p[k++] = (u32)&qa_lj_menu;
    p[k++] = (u32)&qa_lj_walk;
    p[k++] = (u32)&qa_lj_p1;
    p[k++] = (u32)&qa_survivor;
    p[k++] = (u32)&qa_sv_elim;
    p[k++] = (u32)&qa_sv_p1;
    p[k++] = (u32)&qa_sv_menu;
    p[k++] = (u32)&qa_sv_rules_co;
    p[k++] = (u32)&qa_sv_size;
    p[k++] = (u32)&qa_sv_mask;
    p[k++] = (u32)&qa_m7_walk;
    p[k++] = (u32)&qa_m7_key;
    p[k++] = (u32)&qa_m7_row;
    p[k++] = (u32)&qa_sameperson;
    p[k++] = (u32)&qa_tl_state;
    p[k++] = (u32)&qa_apron;
    p[k++] = (u32)&qa_gr_p1;
    p[k++] = (u32)&qa_gr_taunt;
    p[k++] = (u32)qa_gr_words;
    p[k++] = (u32)qa_watch;
    p[k++] = (u32)&qa_modes;
    p[k++] = (u32)&qa_ctlmode;
    p[k++] = (u32)&qa_ctlmap;
    p[k++] = (u32)&qa_reg;
    p[k++] = (u32)&qa_reg_right;
    p[k++] = (u32)&qa_reg_player;
    p[k++] = (u32)&qa_reg_order;
    p[k++] = (u32)qa_out_p;
    p[k++] = (u32)&qa_st_own;
    p[k++] = (u32)&qa_st_result;
    p[k++] = (u32)&qa_st_no;
    p[k++] = (u32)&qa_st_p1;
    p[k++] = (u32)&qa_st_row;
    p[k++] = (u32)&qa_op;
    p[k++] = (u32)&qa_op_at;
    p[k++] = (u32)&qa_bind_row;
    p[k++] = (u32)&qa_cam_from;
    p[k++] = (u32)qa_cam;
    p[k++] = (u32)&qa_stage;
    p[k++] = (u32)&qa_done;
    p[k++] = (u32)&dbg_qa_st_lost;
    // External tables, ROM texture ptrs, string pool & cross-module debug counters
    p[k++] = (u32)roster_id;
    p[k++] = (u32)roster_pages_tab;
    p[k++] = (u32)&roster_pages_n;
    p[k++] = (u32)roster_pages_flags;
    p[k++] = (u32)hdr_exhibition;
    p[k++] = (u32)hdr_versus;
    p[k++] = (u32)sizeof(hdr_versus);
    p[k++] = (u32)logic_str_pool;
    p[k++] = (u32)&lj_live;
    p[k++] = (u32)&dbg_pal_wm;
    p[k++] = (u32)&dbg_pal_room;
    p[k++] = (u32)&dbg_pal_calls;
    p[k++] = (u32)&dbg_sv_boxes;
    p[k++] = (u32)&dbg_sv_panel_calls;
    p[k++] = (u32)&dbg_sv_panel_last;
    p[k++] = (u32)&dbg_sv_rules_qa;
    p[k++] = (u32)&dbg_tl_calls;
    p[k++] = (u32)&dbg_tl_dropped;
    p[k++] = (u32)&dbg_tl_partner;
    p[k++] = (u32)dbg_tron;
    p[k++] = (u32)&dbg_zfill;
    p[k++] = (u32)&dbg_jk_sounds;
    p[k++] = (u32)&dbg_story_branch;
    (void)k;
    plat_logic_core_share((u32)logic_core_share_ptrs);
}
#endif
