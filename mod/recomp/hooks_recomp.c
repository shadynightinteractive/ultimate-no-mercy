// WWF No Mercy: Recompiled platform layer: runtime hooks, keyboard and mod options.
#include "modding.h"
#include "recomp_api.h"
#include "recomp_input.h"
#include "arcade.h"
#include "skel.h"

// recomp_set_config_u32 (this port's): a mod's option is set and saved as the Mods menu would.
RECOMP_IMPORT("*", void recomp_set_config_u32(const char* key, unsigned long value));

// The two modes (2026-11-07): until now every hook below asked the option "enabled" (read live, each call) and with it
// off the mod did almost nothing -- no settings, no F2, no commentary, Titantron or HD men. Now the mod always runs:
// the enhancements in both modes, the coin-op only in Arcade. Which parts are the arcade's is decided in logic.c and
// gameplay.c (nm_arcade(): the mode latched once at start-up, see logic.c "the game's two modes"); the hooks here
// just call through. "enabled" is now read only once, by the settings' migration (an old install's arcade on/off
// becomes its game_mode).

// Early-boot callback from native C++ overrides: publishes mod helper function pointers before
// the first frame or overlay load (e.g. func_8000B004, func_80034618, func_800028B4).
RECOMP_CALLBACK("*", arcade_on_share) void arcade_on_share_cb(void) {
    extern void gameplay_share(void);
    extern void variants_share(void);
    extern void save_share(void);
    extern void slots_share(void);
    extern void teams_rt_share(void);
    extern void lumberjack_share(void);
    extern void tron_share(void);
    extern void story_share(void);
    extern void files_share(void);
    extern void parts_share(void);
    extern void movex_share(void);
    extern void bigshow_share(void);
    extern void media_share(void);
    extern void arena_rt_share(void);
    extern void roster_share(void);
    extern void logic_rt_share(void);
    extern void logic_settings_share(void);
    extern void logic_menus_share(void);
    extern void logic_rumble_share(void);
    extern void logic_core_share(void);
    extern void hands_share(void);
    extern void media_audio_share(void);
    extern void rumble_share(void);
    extern void skel_share(void);
    extern void teams_share(void);
    extern void arena_build_share(void);
    gameplay_share();
    variants_share();
    save_share();
    slots_share();
    teams_rt_share();
    lumberjack_share();
    tron_share();
    story_share();
    files_share();
    parts_share();
    movex_share();
    bigshow_share();
    media_share();
    arena_rt_share();
    roster_share();
    logic_rt_share();
    logic_settings_share();
    logic_menus_share();
    logic_rumble_share();
    logic_core_share();
    hands_share();
    media_audio_share();
    rumble_share();
    skel_share();
    teams_share();
    arena_build_share();
}

// (func_800012B0 frame task submit moved native: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp)
#ifdef ARCADE_TEST
void arcade_on_frame(u32 task) {
    arcade_frame(task);
}
#endif

// The frame's display list (func_80002FA4): func_80002BB4 starts it, func_800028B4 draws the scene
// into it, func_80002DE4 ends it (full sync) and sends it. The arcade's drawing is part of the
// frame: called from the game's list where the scene ends (draw.c, draw_scene_end).
// Skeleton & animation hot path (func_80012BE0, func_80013234, func_800132D8, func_80012F48, func_80012130):
// migrated to native C++ overrides in exe/WWFNoMercyRecomp/src/main/native/native_bones.cpp (tools/lift/native_overrides.json).
RECOMP_IMPORT("*", void recomp_arcade_view_hd_pack(int man, u32 addr));
void plat_view_hd_pack(int man, u32 addr) { recomp_arcade_view_hd_pack(man, addr); }
// (func_80002BB4, func_80002DE4, draw.c moved native: native_hooks.cpp & native_draw.cpp)
// The graphics thread takes the frame (func_80002730: the scene's items made groups, their matrices fixed, for the
// slot): the Titantron's hard camera made for it too (tron.c).
RECOMP_IMPORT("*", void recomp_arcade_view_tron(u32 vp, u32 items));
RECOMP_IMPORT("*", int recomp_arcade_arena_has_screens(void));
void plat_view_tron(u32 vp, u32 items) { recomp_arcade_view_tron(vp, items); }
int plat_arena_has_screens(void) { return recomp_arcade_arena_has_screens(); }
// (2026-11-11) The entrant's own theme / Titantron from common files: the exe answers which native parts play (arcade_media.cpp).
RECOMP_IMPORT("*", int recomp_arcade_entrance_media(u32 id, u32 variant, int on));
int plat_entrance_media(u32 id, u32 variant, int on) { return recomp_arcade_entrance_media(id, variant, on); }
// (func_80002730, hd.c moved native: native_hooks.cpp & native_hd.cpp; HK_FRAME_TAKE_PRE calls tron_hardcam_build directly)
// (func_800028B4 scene_emit moved native: exe/WWFNoMercyRecomp/src/main/native/native_gameplay.cpp)

// (func_8010DD38 invalid-scene >= 25 crash guard moved 100% native: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp)

// (func_80134140, func_8010F0A8, func_8012E9F0, func_8012E934, func_801079B4, func_8010CE74 moved native: native_hooks.cpp;
//  survivor_rules_apply_post + arcade_rules_preset_done called directly in native_hooks.cpp)
#ifdef ARCADE_TEST
void arcade_rules_preset_post(void) {
    { extern void survivor_rules_apply_post(void); survivor_rules_apply_post(); }   // (svfix: a Survivor Series' own RULES, teams.c)
    arcade_rules_preset_done();
}
#endif

// (ovl_e func_800F03F0 CPU pre/post and func_800FD970 plan0_done moved native:
//  exe/WWFNoMercyRecomp/src/main/native/native_logic_menus.cpp, called directly by native_ringstage.cpp & native_hooks.cpp)
#ifdef ARCADE_TEST
static s32 cpu_slot = -1;
void arcade_cpu_pre(s32 slot) {
    cpu_slot = slot;
    { extern void teams_cpu_pre(s32 s); teams_cpu_pre(slot); }
}
void arcade_cpu_post(void) {
    arcade_rumble_ai(cpu_slot);
    { extern int ms_live; extern void match_slots_cpu(s32 s); if (ms_live) match_slots_cpu(cpu_slot); }
    { extern void teams_dodge(s32 s, int from_hook); teams_dodge(cpu_slot, 0); }
    { extern void teams_dodge_watch(s32 s); teams_dodge_watch(cpu_slot); }
    { extern void teams_taunt_note(s32 s); teams_taunt_note(cpu_slot); }
    { extern void apron_audit_cpu(s32 s); apron_audit_cpu(cpu_slot); }
}
void arcade_sv_plan0_done(void) {
    extern void teams_dodge(s32 s, int from_hook); teams_dodge(cpu_slot, 1);
}
#endif

// (func_8010F624 rope rebound, func_8013BB78/8013B0B4 dives, func_8013874C tagged-in handover moved native:
//  exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp)

// osContGetReadData (fills the controller array at 0x80063350) returned. Big Show (bigshow.c), the new Superstars
// and NM+'s media are the roster's options in both modes (until 2026-11-07 the arcade off put Benoit back and
// took them out); then the mod's input handling (logic.c: the universal part, then the arcade's in Arcade).
RECOMP_IMPORT("*", void recomp_arcade_cont_read(u32 data));
RECOMP_IMPORT("*", u32 recomp_arcade_pack_reserve(u32 bytes));
u32 plat_reserve(u32 bytes) { return recomp_arcade_pack_reserve(bytes); }
// (menus, 2026-11-29) the menu system's block for the exe: its address and size (logic.c menus_share; exe arcade_menus.cpp)
RECOMP_IMPORT("*", void recomp_arcade_menus_share(u32 at, u32 bytes));
void plat_menus_share(u32 at, u32 bytes) { recomp_arcade_menus_share(at, bytes); }
// (auditfix, 2026-12-03) eliminated slot mask and shared team state for native_teams.cpp
RECOMP_IMPORT("*", void recomp_arcade_teams_elim_mask(u32 mask));
void plat_teams_elim_mask(u32 mask) { recomp_arcade_teams_elim_mask(mask); }
RECOMP_IMPORT("*", void recomp_arcade_teams_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_teams_eliminate(s32 slot, u32 how));
void plat_teams_share(u32 ptrs) { recomp_arcade_teams_share(ptrs); }
void plat_teams_eliminate(s32 slot, u32 how) { recomp_arcade_teams_eliminate(slot, how); }
// FAST GET UP toggle & Rumble AI for native_gameplay.cpp (logic.c / gameplay.c)
RECOMP_IMPORT("*", void recomp_arcade_gameplay_set_fast_getup(s32 on));
RECOMP_IMPORT("*", void recomp_arcade_gameplay_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_gameplay_rumble_ai(s32 slot, s32 on));
void plat_gameplay_fast_getup(int on) { recomp_arcade_gameplay_set_fast_getup(on); }
void plat_gameplay_share(u32 ptrs) { recomp_arcade_gameplay_share(ptrs); }
void plat_gameplay_rumble_ai(s32 slot, int on) { recomp_arcade_gameplay_rumble_ai(slot, on); }
// Native overlay renderer (draw.c -> native_draw.cpp)
RECOMP_IMPORT("*", void recomp_arcade_draw_begin(void));
RECOMP_IMPORT("*", void recomp_arcade_draw_menu_frame(void));
RECOMP_IMPORT("*", void recomp_arcade_draw_gtext(u32 str, u32 style, s32 cx, s32 y, u32 rgba));
RECOMP_IMPORT("*", void recomp_arcade_draw_ptext(u32 str, s32 x, s32 y, s32 size, u32 rgba));
RECOMP_IMPORT("*", void recomp_arcade_draw_fill(s32 x, s32 y, s32 w, s32 h, u32 rgba));
RECOMP_IMPORT("*", void recomp_arcade_draw_gtext_service(void));
RECOMP_IMPORT("*", void recomp_arcade_draw_flush(u32 task));
void plat_draw_begin(void) { recomp_arcade_draw_begin(); }
void plat_draw_menu_frame(void) { recomp_arcade_draw_menu_frame(); }
void plat_draw_gtext(const char* s, u32 style, int cx, int y, u32 rgba) { recomp_arcade_draw_gtext((u32)s, style, cx, y, rgba); }
void plat_draw_ptext(const char* s, int x, int y, int size, u32 rgba) { recomp_arcade_draw_ptext((u32)s, x, y, size, rgba); }
void plat_draw_fill(int x, int y, int w, int h, u32 rgba) { recomp_arcade_draw_fill(x, y, w, h, rgba); }
void plat_draw_gtext_service(void) { recomp_arcade_draw_gtext_service(); }
void plat_draw_flush(u32 task) { recomp_arcade_draw_flush(task); }
// Native arcade controls (arcctl.c -> native_arcctl.cpp)
RECOMP_IMPORT("*", void recomp_arcade_arcctl_reset(void));
RECOMP_IMPORT("*", void recomp_arcade_arcctl_port(s32 port, u32 in_packed, u32 ob, u32 ox, u32 oy));
RECOMP_IMPORT("*", void recomp_arcade_arcctl_frame(s32 on));
RECOMP_IMPORT("*", void recomp_arcade_arcctl_draw(s32 port, u32 rgb));
void plat_arcctl_reset(void) { recomp_arcade_arcctl_reset(); }
void plat_arcctl_port(int port, u32 in_packed, u16* ob, u8* ox, u8* oy) { recomp_arcade_arcctl_port(port, in_packed, (u32)ob, (u32)ox, (u32)oy); }
void plat_arcctl_frame(int on) { recomp_arcade_arcctl_frame(on); }
void plat_arcctl_draw(int port, u32 rgb) { recomp_arcade_arcctl_draw(port, rgb); }
// Native Guest Referee QA pad driver (guestref.c -> native_guestref.cpp)
RECOMP_IMPORT("*", void recomp_arcade_guestref_qa_pad(u32 pad, s32 p1, s32 taunt, u32 words));
void plat_guestref_qa_pad(u32 pad, int p1, int taunt, u32* words) { recomp_arcade_guestref_qa_pad(pad, p1, taunt, (u32)words); }
// Native commentary observer (commentary.c -> native_commentary.cpp)
RECOMP_IMPORT("*", void recomp_arcade_comm_frame(s32 dbg_on, s32 arena_cur, s32 rr_offset));
RECOMP_IMPORT("*", void recomp_arcade_comm_settings(s32 on, s32 volume, s32 talk));
void plat_comm_frame(int dbg_on, int arena_cur, int rr_offset) { recomp_arcade_comm_frame(dbg_on, arena_cur, rr_offset); }
void plat_comm_settings(int on, int volume, int talk) { recomp_arcade_comm_settings(on, volume, talk); }
// Native HD folder model queries (hd.c -> native_hd.cpp)
RECOMP_IMPORT("*", s32 recomp_arcade_hd_zbuf_wanted(void));
RECOMP_IMPORT("*", u32 recomp_arcade_hd_zdl_orig(u32 dl));
RECOMP_IMPORT("*", u32 recomp_arcade_hd_dbg_pose(void));
int plat_hd_zbuf_wanted(void) { return recomp_arcade_hd_zbuf_wanted(); }
u32 plat_hd_zdl_orig(u32 dl) { return recomp_arcade_hd_zdl_orig(dl); }
u32 plat_hd_dbg_pose(void) { return recomp_arcade_hd_dbg_pose(); }
// Native Lumberjack match engine (lumberjack.c -> native_lumberjack.cpp)
RECOMP_IMPORT("*", void recomp_arcade_lj_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_lj_menu_set(s32 count, s32 pick, s32 variant));
RECOMP_IMPORT("*", void recomp_arcade_lj_arm(s32 on));
RECOMP_IMPORT("*", void recomp_arcade_lj_arm_qa(s32 n));
RECOMP_IMPORT("*", s32 recomp_arcade_lj_armed(void));
RECOMP_IMPORT("*", s32 recomp_arcade_lj_variant(void));
RECOMP_IMPORT("*", s32 recomp_arcade_lj_competitors(void));
RECOMP_IMPORT("*", s32 recomp_arcade_lj_select_picks(void));
RECOMP_IMPORT("*", void recomp_arcade_lj_finalize_pre(void));
RECOMP_IMPORT("*", void recomp_arcade_lj_finalize_post(void));
RECOMP_IMPORT("*", s32 recomp_arcade_lj_on_records(void));
RECOMP_IMPORT("*", void recomp_arcade_lj_lead_in(void));
RECOMP_IMPORT("*", void recomp_arcade_lj_setup(void));
RECOMP_IMPORT("*", void recomp_arcade_lj_after(void));
RECOMP_IMPORT("*", void recomp_arcade_lj_area_change(s32 ring));
RECOMP_IMPORT("*", void recomp_arcade_lj_step(void));
RECOMP_IMPORT("*", void recomp_arcade_lj_cpu(s32 s));
RECOMP_IMPORT("*", void recomp_arcade_lj_qa_pad(u32 pad));
RECOMP_IMPORT("*", void recomp_arcade_lj_qa(u32 q));
RECOMP_IMPORT("*", u32 recomp_arcade_lj_qa_word(void));
RECOMP_IMPORT("*", void recomp_arcade_lj_qa2(u32 q));
void plat_lj_share(u32 ptrs) { recomp_arcade_lj_share(ptrs); }
void plat_lj_menu_set(int count, int pick, int variant) { recomp_arcade_lj_menu_set(count, pick, variant); }
void plat_lj_arm(int on) { recomp_arcade_lj_arm(on); }
void plat_lj_arm_qa(int n) { recomp_arcade_lj_arm_qa(n); }
int plat_lj_armed(void) { return recomp_arcade_lj_armed(); }
int plat_lj_variant(void) { return recomp_arcade_lj_variant(); }
int plat_lj_competitors(void) { return recomp_arcade_lj_competitors(); }
int plat_lj_select_picks(void) { return recomp_arcade_lj_select_picks(); }
void plat_lj_finalize_pre(void) { recomp_arcade_lj_finalize_pre(); }
void plat_lj_finalize_post(void) { recomp_arcade_lj_finalize_post(); }
int plat_lj_on_records(void) { return recomp_arcade_lj_on_records(); }
void plat_lj_lead_in(void) { recomp_arcade_lj_lead_in(); }
void plat_lj_setup(void) { recomp_arcade_lj_setup(); }
void plat_lj_after(void) { recomp_arcade_lj_after(); }
void plat_lj_area_change(int ring) { recomp_arcade_lj_area_change(ring); }
void plat_lj_step(void) { recomp_arcade_lj_step(); }
void plat_lj_cpu(s32 s) { recomp_arcade_lj_cpu(s); }
void plat_lj_qa_pad(u32 pad) { recomp_arcade_lj_qa_pad(pad); }
void plat_lj_qa(u32 q) { recomp_arcade_lj_qa(q); }
u32 plat_lj_qa_word(void) { return recomp_arcade_lj_qa_word(); }
void plat_lj_qa2(u32 q) { recomp_arcade_lj_qa2(q); }
// Native N-on-N tag / Survivor Series runtime (teams.c -> native_teams_rt.cpp)
RECOMP_IMPORT("*", void recomp_arcade_tm_rt_share(u32 ptrs));
RECOMP_IMPORT("*", s32 recomp_arcade_tm_arm(s32 n, s32 elim, u32 ids, u32 looks));
RECOMP_IMPORT("*", void recomp_arcade_tm_disarm(void));
RECOMP_IMPORT("*", void recomp_arcade_tm_sv_arm(s32 on));
RECOMP_IMPORT("*", void recomp_arcade_tm_sv_menu_set(s32 size, s32 pick));
RECOMP_IMPORT("*", s32 recomp_arcade_tm_sv_armed(void));
RECOMP_IMPORT("*", s32 recomp_arcade_tm_sv_size(void));
RECOMP_IMPORT("*", s32 recomp_arcade_tm_sv_select_picks(void));
RECOMP_IMPORT("*", void recomp_arcade_tm_sv_select_step(s32 on_select, s32 scr));
RECOMP_IMPORT("*", void recomp_arcade_tm_sv_rules_load_pre(s32 e, u32 dst));
RECOMP_IMPORT("*", void recomp_arcade_tm_sv_rules_load_post(void));
RECOMP_IMPORT("*", void recomp_arcade_tm_sv_rules_apply_pre(s32 apply));
RECOMP_IMPORT("*", void recomp_arcade_tm_sv_rules_apply_post(void));
RECOMP_IMPORT("*", void recomp_arcade_tm_sv_finalize_pre(void));
RECOMP_IMPORT("*", void recomp_arcade_tm_sv_finalize_post(void));
RECOMP_IMPORT("*", s32 recomp_arcade_tm_on_records(void));
RECOMP_IMPORT("*", s32 recomp_arcade_tm_armed(void));
RECOMP_IMPORT("*", s32 recomp_arcade_tm_live(void));
RECOMP_IMPORT("*", s32 recomp_arcade_tm_elim_live(void));
RECOMP_IMPORT("*", s32 recomp_arcade_tm_qa_on(void));
RECOMP_IMPORT("*", void recomp_arcade_tm_sv_panel_args(u32 area));
RECOMP_IMPORT("*", void recomp_arcade_tm_zone_reset(void));
RECOMP_IMPORT("*", void recomp_arcade_tm_setup(s32 slots));
RECOMP_IMPORT("*", void recomp_arcade_tm_area_change(void));
RECOMP_IMPORT("*", s32 recomp_arcade_tm_co_call(void));
RECOMP_IMPORT("*", s32 recomp_arcade_tm_on_elim(s32 slot));
RECOMP_IMPORT("*", void recomp_arcade_tm_cpu(s32 s));
RECOMP_IMPORT("*", void recomp_arcade_tm_cpu_pre(s32 s));
RECOMP_IMPORT("*", void recomp_arcade_tm_step(void));
RECOMP_IMPORT("*", void recomp_arcade_tm_after(void));
RECOMP_IMPORT("*", s32 recomp_arcade_tm_hud(void));
RECOMP_IMPORT("*", void recomp_arcade_tm_qa(u32 q));
RECOMP_IMPORT("*", void recomp_arcade_tm_qa_more(u32 q));
RECOMP_IMPORT("*", void recomp_arcade_tm_qa_pad(u32 pad));
RECOMP_IMPORT("*", void recomp_arcade_tm_dodge(s32 s, s32 from_hook));
RECOMP_IMPORT("*", void recomp_arcade_tm_dodge_watch(s32 s));
RECOMP_IMPORT("*", void recomp_arcade_tm_aa_cpu(s32 s));
RECOMP_IMPORT("*", void recomp_arcade_tm_aa_step(void));
RECOMP_IMPORT("*", void recomp_arcade_tm_aa_qa(u32 q));
RECOMP_IMPORT("*", void recomp_arcade_tm_aa_pad(u32 pad, s32 q));
RECOMP_IMPORT("*", void recomp_arcade_tm_taunt_note(s32 s));
RECOMP_IMPORT("*", void recomp_arcade_tm_taunt_measure(void));
void plat_tm_rt_share(u32 ptrs) { recomp_arcade_tm_rt_share(ptrs); }
int plat_tm_arm(int n, int elim, const u16* ids, const u8* looks) { return recomp_arcade_tm_arm(n, elim, (u32)ids, (u32)looks); }
void plat_tm_disarm(void) { recomp_arcade_tm_disarm(); }
void plat_tm_sv_arm(int on) { recomp_arcade_tm_sv_arm(on); }
void plat_tm_sv_menu_set(int size, int pick) { recomp_arcade_tm_sv_menu_set(size, pick); }
int plat_tm_sv_armed(void) { return recomp_arcade_tm_sv_armed(); }
int plat_tm_sv_size(void) { return recomp_arcade_tm_sv_size(); }
int plat_tm_sv_select_picks(void) { return recomp_arcade_tm_sv_select_picks(); }
void plat_tm_sv_select_step(int on_select, s32 scr) { recomp_arcade_tm_sv_select_step(on_select, scr); }
void plat_tm_sv_rules_load_pre(s32 e, u32 dst) { recomp_arcade_tm_sv_rules_load_pre(e, dst); }
void plat_tm_sv_rules_load_post(void) { recomp_arcade_tm_sv_rules_load_post(); }
void plat_tm_sv_rules_apply_pre(s32 apply) { recomp_arcade_tm_sv_rules_apply_pre(apply); }
void plat_tm_sv_rules_apply_post(void) { recomp_arcade_tm_sv_rules_apply_post(); }
void plat_tm_sv_finalize_pre(void) { recomp_arcade_tm_sv_finalize_pre(); }
void plat_tm_sv_finalize_post(void) { recomp_arcade_tm_sv_finalize_post(); }
int plat_tm_on_records(void) { return recomp_arcade_tm_on_records(); }
int plat_tm_armed(void) { return recomp_arcade_tm_armed(); }
int plat_tm_live(void) { return recomp_arcade_tm_live(); }
int plat_tm_elim_live(void) { return recomp_arcade_tm_elim_live(); }
int plat_tm_qa_on(void) { return recomp_arcade_tm_qa_on(); }
void plat_tm_sv_panel_args(u32 area) { recomp_arcade_tm_sv_panel_args(area); }
void plat_tm_zone_reset(void) { recomp_arcade_tm_zone_reset(); }
void plat_tm_setup(int slots) { recomp_arcade_tm_setup(slots); }
void plat_tm_area_change(void) { recomp_arcade_tm_area_change(); }
int plat_tm_co_call(void) { return recomp_arcade_tm_co_call(); }
int plat_tm_on_elim(s32 slot) { return recomp_arcade_tm_on_elim(slot); }
void plat_tm_cpu(s32 s) { recomp_arcade_tm_cpu(s); }
void plat_tm_cpu_pre(s32 s) { recomp_arcade_tm_cpu_pre(s); }
void plat_tm_step(void) { recomp_arcade_tm_step(); }
void plat_tm_after(void) { recomp_arcade_tm_after(); }
int plat_tm_hud(void) { return recomp_arcade_tm_hud(); }
void plat_tm_qa(u32 q) { recomp_arcade_tm_qa(q); }
void plat_tm_qa_more(u32 q) { recomp_arcade_tm_qa_more(q); }
void plat_tm_qa_pad(u32 pad) { recomp_arcade_tm_qa_pad(pad); }
void plat_tm_dodge(s32 s, int from_hook) { recomp_arcade_tm_dodge(s, from_hook); }
void plat_tm_dodge_watch(s32 s) { recomp_arcade_tm_dodge_watch(s); }
void plat_tm_aa_cpu(s32 s) { recomp_arcade_tm_aa_cpu(s); }
void plat_tm_aa_step(void) { recomp_arcade_tm_aa_step(); }
void plat_tm_aa_qa(u32 q) { recomp_arcade_tm_aa_qa(q); }
void plat_tm_aa_pad(u32 pad, int q) { recomp_arcade_tm_aa_pad(pad, q); }
void plat_tm_taunt_note(s32 s) { recomp_arcade_tm_taunt_note(s); }
void plat_tm_taunt_measure(void) { recomp_arcade_tm_taunt_measure(); }
// Native family/variant manager (variants.c -> native_variants.cpp)
RECOMP_IMPORT("*", void recomp_arcade_var_share(u32 ptrs));
RECOMP_IMPORT("*", int recomp_arcade_var_wrestler_hidden(u32 id));
RECOMP_IMPORT("*", int recomp_arcade_var_any_hidden(void));
RECOMP_IMPORT("*", u32 recomp_arcade_var_slot_heir(u32 id));
RECOMP_IMPORT("*", u32 recomp_arcade_var_listed_base(u32 id));
RECOMP_IMPORT("*", int recomp_arcade_var_removed_with(u32 base));
RECOMP_IMPORT("*", u32 recomp_arcade_var_base_of(u32 id));
RECOMP_IMPORT("*", int recomp_arcade_var_family_n(u32 id));
RECOMP_IMPORT("*", u32 recomp_arcade_var_family_at(u32 id, int j));
RECOMP_IMPORT("*", int recomp_arcade_var_hidden(u32 id));
RECOMP_IMPORT("*", int recomp_arcade_var_same_person(u32 a, u32 b));
RECOMP_IMPORT("*", int recomp_arcade_var_same_man(u32 a, u32 b));
RECOMP_IMPORT("*", u32 recomp_arcade_var_pick_member(u32 id, u32 r));
RECOMP_IMPORT("*", u32 recomp_arcade_var_cursor_box(void));
RECOMP_IMPORT("*", u32 recomp_arcade_var_box_for(u32 id, int look));
RECOMP_IMPORT("*", s32 recomp_arcade_var_sel_type_step(u32 id, s32 c, s32 dir, u32 row));
RECOMP_IMPORT("*", void recomp_arcade_var_random_pick(u32 id, u32 page));
RECOMP_IMPORT("*", void recomp_arcade_var_select_frame(u32 rec));
RECOMP_IMPORT("*", int recomp_arcade_var_shown_look(u32 id, int look));
void plat_var_share(u32 ptrs) { recomp_arcade_var_share(ptrs); }
int plat_var_wrestler_hidden(u16 id) { return recomp_arcade_var_wrestler_hidden(id); }
int plat_var_any_hidden(void) { return recomp_arcade_var_any_hidden(); }
u16 plat_var_slot_heir(u16 id) { return (u16)recomp_arcade_var_slot_heir(id); }
u16 plat_var_listed_base(u16 id) { return (u16)recomp_arcade_var_listed_base(id); }
int plat_var_removed_with(u16 base) { return recomp_arcade_var_removed_with(base); }
u32 plat_var_base_of(u16 id) { return recomp_arcade_var_base_of(id); }
int plat_var_family_n(u16 id) { return recomp_arcade_var_family_n(id); }
u16 plat_var_family_at(u16 id, int j) { return (u16)recomp_arcade_var_family_at(id, j); }
int plat_var_hidden(u16 id) { return recomp_arcade_var_hidden(id); }
int plat_var_same_person(u16 a, u16 b) { return recomp_arcade_var_same_person(a, b); }
int plat_var_same_man(u16 a, u16 b) { return recomp_arcade_var_same_man(a, b); }
u16 plat_var_pick_member(u16 id, u32 r) { return (u16)recomp_arcade_var_pick_member(id, r); }
u16 plat_var_cursor_box(void) { return (u16)recomp_arcade_var_cursor_box(); }
u16 plat_var_box_for(u16 id, int look) { return (u16)recomp_arcade_var_box_for(id, look); }
s32 plat_var_sel_type_step(u32 id, s32 c, s32 dir, u32 row) { return recomp_arcade_var_sel_type_step(id, c, dir, row); }
void plat_var_random_pick(u32 id, u32 page) { recomp_arcade_var_random_pick(id, page); }
void plat_var_select_frame(u32 rec) { recomp_arcade_var_select_frame(rec); }
int plat_var_shown_look(u16 id, int look) { return recomp_arcade_var_shown_look(id, look); }
// Native save sanitizer & sidecar (save.c -> native_save.cpp)
RECOMP_IMPORT("*", void recomp_arcade_save_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_save_removal_report(void));
RECOMP_IMPORT("*", void recomp_arcade_save_removal_frame(void));
RECOMP_IMPORT("*", void recomp_arcade_save_sanitize(void));
RECOMP_IMPORT("*", void recomp_arcade_save_restore(void));
RECOMP_IMPORT("*", void recomp_arcade_save_sidecar_loaded(void));
RECOMP_IMPORT("*", int recomp_arcade_save_sidecar_read(void));
RECOMP_IMPORT("*", int recomp_arcade_save_vacate_due(void));
RECOMP_IMPORT("*", void recomp_arcade_save_sidecar_frame(void));
void plat_save_share(u32 ptrs) { recomp_arcade_save_share(ptrs); }
void plat_save_removal_report(void) { recomp_arcade_save_removal_report(); }
void plat_save_removal_frame(void) { recomp_arcade_save_removal_frame(); }
void plat_save_sanitize(void) { recomp_arcade_save_sanitize(); }
void plat_save_restore(void) { recomp_arcade_save_restore(); }
void plat_save_sidecar_loaded(void) { recomp_arcade_save_sidecar_loaded(); }
int plat_save_sidecar_read(void) { return recomp_arcade_save_sidecar_read(); }
int plat_save_vacate_due(void) { return recomp_arcade_save_vacate_due(); }
void plat_save_sidecar_frame(void) { recomp_arcade_save_sidecar_frame(); }
// Native per-slot match model (slots.c -> native_slots.cpp)
RECOMP_IMPORT("*", void recomp_arcade_slots_share(u32 ptrs));
RECOMP_IMPORT("*", int recomp_arcade_slots_add_at(int base, int n, u32 ids, u32 looks, int rule, int wait, int job));
RECOMP_IMPORT("*", int recomp_arcade_slots_add(int n, u32 ids, u32 looks, int rule, int wait));
RECOMP_IMPORT("*", void recomp_arcade_slots_on_records(void));
RECOMP_IMPORT("*", void recomp_arcade_slots_on_memory(void));
RECOMP_IMPORT("*", void recomp_arcade_slots_setup(void));
RECOMP_IMPORT("*", void recomp_arcade_slots_after(void));
RECOMP_IMPORT("*", void recomp_arcade_slots_cpu(s32 s));
RECOMP_IMPORT("*", void recomp_arcade_slots_step(void));
RECOMP_IMPORT("*", void recomp_arcade_slots_hud(void));
RECOMP_IMPORT("*", void recomp_arcade_slots_qa(u32 q));
RECOMP_IMPORT("*", int recomp_arcade_slots_count(void));
RECOMP_IMPORT("*", int recomp_arcade_slots_competitors(void));
RECOMP_IMPORT("*", int recomp_arcade_slots_is_extra(int s));
RECOMP_IMPORT("*", int recomp_arcade_slots_steps(void));
void plat_slots_share(u32 ptrs) { recomp_arcade_slots_share(ptrs); }
int plat_slots_add_at(int base, int n, const u16* ids, const u8* looks, int rule, int wait, int job) { return recomp_arcade_slots_add_at(base, n, (u32)ids, (u32)looks, rule, wait, job); }
int plat_slots_add(int n, const u16* ids, const u8* looks, int rule, int wait) { return recomp_arcade_slots_add(n, (u32)ids, (u32)looks, rule, wait); }
void plat_slots_on_records(void) { recomp_arcade_slots_on_records(); }
void plat_slots_on_memory(void) { recomp_arcade_slots_on_memory(); }
void plat_slots_setup(void) { recomp_arcade_slots_setup(); }
void plat_slots_after(void) { recomp_arcade_slots_after(); }
void plat_slots_cpu(s32 s) { recomp_arcade_slots_cpu(s); }
void plat_slots_step(void) { recomp_arcade_slots_step(); }
void plat_slots_hud(void) { recomp_arcade_slots_hud(); }
void plat_slots_qa(u32 q) { recomp_arcade_slots_qa(q); }
int plat_slots_count(void) { return recomp_arcade_slots_count(); }
int plat_slots_competitors(void) { return recomp_arcade_slots_competitors(); }
int plat_slots_is_extra(int s) { return recomp_arcade_slots_is_extra(s); }
int plat_slots_steps(void) { return recomp_arcade_slots_steps(); }
// Native Titantron & hard-camera pipeline (tron.c -> native_tron.cpp)
RECOMP_IMPORT("*", void recomp_arcade_tron_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_tron_frame_begin(u32 picture));
RECOMP_IMPORT("*", void recomp_arcade_tron_scene_begin(u32 gfxp, s32 slot, s32 first));
RECOMP_IMPORT("*", void recomp_arcade_tron_scene_end(u32 gfxp));
RECOMP_IMPORT("*", void recomp_arcade_tron_hardcam_build(s32 slot));
RECOMP_IMPORT("*", void recomp_arcade_tron_forget_patches(void));
RECOMP_IMPORT("*", void recomp_arcade_tron_native_cancel(void));
RECOMP_IMPORT("*", int recomp_arcade_tron_ring_song(u32 id));
RECOMP_IMPORT("*", int recomp_arcade_tron_music(int on));
RECOMP_IMPORT("*", void recomp_arcade_tron_video_picked(s32 v));
RECOMP_IMPORT("*", void recomp_arcade_tron_story(s32 v));
RECOMP_IMPORT("*", int recomp_arcade_tron_story_on(void));
RECOMP_IMPORT("*", void recomp_arcade_tron_story_arena(int a));
RECOMP_IMPORT("*", int recomp_arcade_tron_screen_place(int a, u32 xyz, u32 width));
RECOMP_IMPORT("*", u32 recomp_arcade_tron_qa(void));
RECOMP_IMPORT("*", void recomp_arcade_tron_main(void));
void plat_tron_share(u32 ptrs) { recomp_arcade_tron_share(ptrs); }
void plat_tron_frame_begin(u32 picture) { recomp_arcade_tron_frame_begin(picture); }
void plat_tron_scene_begin(u32 gfxp, s32 slot, s32 first) { recomp_arcade_tron_scene_begin(gfxp, slot, first); }
void plat_tron_scene_end(u32 gfxp) { recomp_arcade_tron_scene_end(gfxp); }
void plat_tron_hardcam_build(s32 slot) { recomp_arcade_tron_hardcam_build(slot); }
void plat_tron_forget_patches(void) { recomp_arcade_tron_forget_patches(); }
void plat_tron_native_cancel(void) { recomp_arcade_tron_native_cancel(); }
int plat_tron_ring_song(u32 id) { return recomp_arcade_tron_ring_song(id); }
int plat_tron_music(int on) { return recomp_arcade_tron_music(on); }
void plat_tron_video_picked(s32 v) { recomp_arcade_tron_video_picked(v); }
void plat_tron_story(s32 v) { recomp_arcade_tron_story(v); }
int plat_tron_story_on(void) { return recomp_arcade_tron_story_on(); }
void plat_tron_story_arena(int a) { recomp_arcade_tron_story_arena(a); }
int plat_tron_screen_place(int a, float* xyz, float* width) { return recomp_arcade_tron_screen_place(a, (u32)xyz, (u32)width); }
u32 plat_tron_qa(void) { return recomp_arcade_tron_qa(); }
void plat_tron_main(void) { recomp_arcade_tron_main(); }
// Native Custom Story runtime (story.c -> native_story_rt.cpp)
RECOMP_IMPORT("*", void recomp_arcade_story_rt_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_story_install(void));
RECOMP_IMPORT("*", int recomp_arcade_story_xarena(void));
RECOMP_IMPORT("*", void recomp_arcade_story_save_swap(int before));
RECOMP_IMPORT("*", void recomp_arcade_story_stop(void));
RECOMP_IMPORT("*", int recomp_arcade_story_start(u32 pack));
RECOMP_IMPORT("*", void recomp_arcade_story_frame(int keep));
RECOMP_IMPORT("*", void recomp_arcade_story_qa(u32 q));
RECOMP_IMPORT("*", s32 recomp_arcade_story_co_call(u32 how, s32 a1));
void plat_story_rt_share(u32 ptrs) { recomp_arcade_story_rt_share(ptrs); }
void plat_story_install(void) { recomp_arcade_story_install(); }
int plat_story_xarena(void) { return recomp_arcade_story_xarena(); }
void plat_story_save_swap(int before) { recomp_arcade_story_save_swap(before); }
void plat_story_stop(void) { recomp_arcade_story_stop(); }
int plat_story_start(u32 pack) { return recomp_arcade_story_start(pack); }
void plat_story_frame(int keep) { recomp_arcade_story_frame(keep); }
void plat_story_qa(u32 q) { recomp_arcade_story_qa(q); }
s32 plat_story_co_call(u32 how, s32 a1) { return recomp_arcade_story_co_call(how, a1); }
// Custom folder model size override for native::skel_textures (parts.c; exe native_skel.cpp)
RECOMP_IMPORT("*", void recomp_arcade_skel_set_slot_size(s32 slot, s32 size_plus_one));
RECOMP_IMPORT("*", void recomp_arcade_skel_pal_share(u32 ptrs));
void plat_skel_set_slot_size(s32 slot, s32 size_plus_one) { recomp_arcade_skel_set_slot_size(slot, size_plus_one); }
void plat_skel_pal_share(u32 ptrs) { recomp_arcade_skel_pal_share(ptrs); }
// WM2000 hand tables & RDRAM buffers shared once for native::hands_frame (hands.c; exe native_hands.cpp)
RECOMP_IMPORT("*", void recomp_arcade_hands_share(u32 ptrs));
void plat_hands_share(u32 ptrs) { recomp_arcade_hands_share(ptrs); }
// Movex tables & metadata buffers shared once for native_movex.cpp (movex.c)
RECOMP_IMPORT("*", void recomp_arcade_movex_share(u32 ptrs));
void plat_movex_share(u32 ptrs) { recomp_arcade_movex_share(ptrs); }
// Audio DMA theme state shared once for native_audio_dma.cpp (media.c)
RECOMP_IMPORT("*", void recomp_arcade_audio_dma_share(u32 ptrs));
void plat_audio_dma_share(u32 ptrs) { recomp_arcade_audio_dma_share(ptrs); }
// Royal Rumble entrant clock state shared once for native_rumble.cpp (logic.c)
RECOMP_IMPORT("*", void recomp_arcade_rumble_share(u32 ptrs));
void plat_rumble_share(u32 ptrs) { recomp_arcade_rumble_share(ptrs); }
// Native logic.c runtime & QA match services (logic.c -> native_logic_rt.cpp)
RECOMP_IMPORT("*", void recomp_arcade_logic_rt_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_logic_heap_service(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_ring_void_guard(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_rr_hud(void));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_qa_move_entry(u32 w, s32 owner, s32 entry));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_qa_table_input(s32 slot, u32 held, u32 pressed));
RECOMP_IMPORT("*", void recomp_arcade_logic_qa_bs_frame(s32 s));
RECOMP_IMPORT("*", void recomp_arcade_logic_qa_pspecial_pad(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_qa_pspecial_state(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_qa_ringstage_pad(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_qa_move_log(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_qa_camera_probe(u32 q));
void plat_logic_rt_share(u32 ptrs) { recomp_arcade_logic_rt_share(ptrs); }
void plat_logic_heap_service(void) { recomp_arcade_logic_heap_service(); }
void plat_logic_ring_void_guard(void) { recomp_arcade_logic_ring_void_guard(); }
void plat_logic_rr_hud(void) { recomp_arcade_logic_rr_hud(); }
s32 plat_logic_qa_move_entry(u32 w, s32 owner, s32 entry) { return recomp_arcade_logic_qa_move_entry(w, owner, entry); }
int plat_logic_qa_table_input(s32 slot, u16* held, u16* pressed) { return recomp_arcade_logic_qa_table_input(slot, (u32)held, (u32)pressed); }
void plat_logic_qa_bs_frame(int s) { recomp_arcade_logic_qa_bs_frame(s); }
void plat_logic_qa_pspecial_pad(void) { recomp_arcade_logic_qa_pspecial_pad(); }
void plat_logic_qa_pspecial_state(void) { recomp_arcade_logic_qa_pspecial_state(); }
void plat_logic_qa_ringstage_pad(void) { recomp_arcade_logic_qa_ringstage_pad(); }
void plat_logic_qa_move_log(void) { recomp_arcade_logic_qa_move_log(); }
void plat_logic_qa_camera_probe(u32 q) { recomp_arcade_logic_qa_camera_probe(q); }
RECOMP_IMPORT("*", void recomp_arcade_parts_share(u32 ptrs));
void plat_parts_share(u32 ptrs) { recomp_arcade_parts_share(ptrs); }
RECOMP_IMPORT("*", void recomp_arcade_roster_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_roster_ext_build_all(void));
RECOMP_IMPORT("*", int recomp_arcade_roster_seat_take(int f));
RECOMP_IMPORT("*", int recomp_arcade_roster_removed_n(void));
RECOMP_IMPORT("*", int recomp_arcade_roster_removed_qa(void));
RECOMP_IMPORT("*", int recomp_arcade_roster_id_removed(u32 id));
RECOMP_IMPORT("*", int recomp_arcade_roster_id_on(u32 id));
RECOMP_IMPORT("*", u32 recomp_arcade_roster_stand_in(u32 id, int nth));
RECOMP_IMPORT("*", u32 recomp_arcade_roster_folder_number(u32 id));
RECOMP_IMPORT("*", int recomp_arcade_roster_class(u32 id));
RECOMP_IMPORT("*", int recomp_arcade_roster_not_drawn(u32 id));
RECOMP_IMPORT("*", int recomp_arcade_roster_rivals(u32 a, u32 b));
RECOMP_IMPORT("*", int recomp_arcade_roster_folder_of_ord(u32 ord));
RECOMP_IMPORT("*", s32 recomp_arcade_roster_ord_of_folder(int f));
RECOMP_IMPORT("*", u32 recomp_arcade_roster_folder_id_at(u32 r));
RECOMP_IMPORT("*", int recomp_arcade_roster_is_folder_id(u32 id));
RECOMP_IMPORT("*", s32 recomp_arcade_roster_random_ord(s32 r));
RECOMP_IMPORT("*", int recomp_arcade_roster_pages_from_file(void));
RECOMP_IMPORT("*", int recomp_arcade_roster_boxes_to_rumble(void));
RECOMP_IMPORT("*", void recomp_arcade_roster_frame(u32 mask_hi, u32 mask_lo, s32 media));
RECOMP_IMPORT("*", void recomp_arcade_roster_menus_frame(void));
void plat_roster_share(u32 ptrs) { recomp_arcade_roster_share(ptrs); }
void plat_roster_ext_build_all(void) { recomp_arcade_roster_ext_build_all(); }
int plat_roster_seat_take(int f) { return recomp_arcade_roster_seat_take(f); }
int plat_roster_removed_n(void) { return recomp_arcade_roster_removed_n(); }
int plat_roster_removed_qa(void) { return recomp_arcade_roster_removed_qa(); }
int plat_roster_id_removed(u32 id) { return recomp_arcade_roster_id_removed(id); }
int plat_roster_id_on(u32 id) { return recomp_arcade_roster_id_on(id); }
u16 plat_roster_stand_in(u32 id, int nth) { return (u16)recomp_arcade_roster_stand_in(id, nth); }
u32 plat_roster_folder_number(u32 id) { return recomp_arcade_roster_folder_number(id); }
int plat_roster_class(u16 id) { return recomp_arcade_roster_class(id); }
int plat_roster_not_drawn(u16 id) { return recomp_arcade_roster_not_drawn(id); }
int plat_roster_rivals(u16 a, u16 b) { return recomp_arcade_roster_rivals(a, b); }
int plat_roster_folder_of_ord(u32 ord) { return recomp_arcade_roster_folder_of_ord(ord); }
s32 plat_roster_ord_of_folder(int f) { return recomp_arcade_roster_ord_of_folder(f); }
u16 plat_roster_folder_id_at(u32 r) { return (u16)recomp_arcade_roster_folder_id_at(r); }
int plat_roster_is_folder_id(u32 id) { return recomp_arcade_roster_is_folder_id(id); }
s32 plat_roster_random_ord(s32 r) { return recomp_arcade_roster_random_ord(r); }
int plat_roster_pages_from_file(void) { return recomp_arcade_roster_pages_from_file(); }
int plat_roster_boxes_to_rumble(void) { return recomp_arcade_roster_boxes_to_rumble(); }
void plat_roster_frame(u64 mask, int media) { recomp_arcade_roster_frame((u32)(mask >> 32), (u32)mask, media); }
void plat_roster_menus_frame(void) { recomp_arcade_roster_menus_frame(); }
RECOMP_IMPORT("*", void recomp_arcade_media_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_media_video_picked(s32 v));
RECOMP_IMPORT("*", void recomp_arcade_media_frame(s32 on, s32 bs, s32 media, u32 late));
void plat_media_share(u32 ptrs) { recomp_arcade_media_share(ptrs); }
void plat_media_video_picked(s32 v) { recomp_arcade_media_video_picked(v); }
void plat_media_frame(int on, int bs, int media, u32 late) { recomp_arcade_media_frame(on, bs, media, late); }
RECOMP_IMPORT("*", void recomp_arcade_arena_rt_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_arena_raw_anim(void));
RECOMP_IMPORT("*", void recomp_arcade_arena_choose(s32 a));
RECOMP_IMPORT("*", void recomp_arcade_arena_frame(void));
RECOMP_IMPORT("*", void recomp_arcade_arena_page_frame(s32 menus_on, s32 on_page));
RECOMP_IMPORT("*", void recomp_arcade_arena_page_pad(u32 ob, u32 oe, s32 ports));
RECOMP_IMPORT("*", s32 recomp_arcade_arena_page_in_sub(void));
RECOMP_IMPORT("*", s32 recomp_arcade_arena_page_at_arenas(void));
RECOMP_IMPORT("*", void recomp_arcade_arena_ring_qa(u32 q));
void plat_arena_rt_share(u32 ptrs) { recomp_arcade_arena_rt_share(ptrs); }
void plat_arena_raw_anim(void) { recomp_arcade_arena_raw_anim(); }
void plat_arena_choose(int a) { recomp_arcade_arena_choose(a); }
void plat_arena_frame(void) { recomp_arcade_arena_frame(); }
void plat_arena_page_frame(int menus_on, int on_page) { recomp_arcade_arena_page_frame(menus_on, on_page); }
void plat_arena_page_pad(u16* ob, u16* oe, int ports) { recomp_arcade_arena_page_pad((u32)ob, (u32)oe, ports); }
int plat_arena_page_in_sub(void) { return recomp_arcade_arena_page_in_sub(); }
int plat_arena_page_at_arenas(void) { return recomp_arcade_arena_page_at_arenas(); }
void plat_arena_ring_qa(u32 q) { recomp_arcade_arena_ring_qa(q); }
RECOMP_IMPORT("*", void recomp_arcade_bigshow_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_bigshow_story_tables(void));
void plat_bigshow_share(u32 ptrs) { recomp_arcade_bigshow_share(ptrs); }
void plat_bigshow_story_tables(void) { recomp_arcade_bigshow_story_tables(); }
RECOMP_IMPORT("*", void recomp_arcade_files_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_files_media_post(void));
void plat_files_share(u32 ptrs) { recomp_arcade_files_share(ptrs); }
void plat_files_media_post(void) { recomp_arcade_files_media_post(); }
RECOMP_IMPORT("*", void recomp_arcade_story_share(u32 ptrs));
void plat_story_share(u32 ptrs) { recomp_arcade_story_share(ptrs); }
RECOMP_IMPORT("*", int recomp_arcade_wrestler_hd_count(void));
RECOMP_IMPORT("*", void recomp_arcade_wrestler_hd_meta(int i, u32 dst));
int plat_wrestler_hd_count(void) { return recomp_arcade_wrestler_hd_count(); }
void plat_wrestler_hd_meta(int i, u32 dst) { recomp_arcade_wrestler_hd_meta(i, dst); }
// (wwe13crowd step 10 S4) the arenas from folders: the exe's arena choice (mod src/arena.c, exe src/main/arcade_arenas.cpp)
RECOMP_IMPORT("*", int recomp_arcade_wrestler_video_count(void));
RECOMP_IMPORT("*", void recomp_arcade_wrestler_video_get(int i, u32 dst));
int plat_wrestler_video_count(void) { return recomp_arcade_wrestler_video_count(); }
void plat_wrestler_video_get(int i, u32 dst) { recomp_arcade_wrestler_video_get(i, dst); }
RECOMP_IMPORT("*", int recomp_arcade_wrestler_theme_count(void));
RECOMP_IMPORT("*", void recomp_arcade_wrestler_theme_get(int i, u32 dst));
int plat_wrestler_theme_count(void) { return recomp_arcade_wrestler_theme_count(); }
void plat_wrestler_theme_get(int i, u32 dst) { recomp_arcade_wrestler_theme_get(i, dst); }
RECOMP_IMPORT("*", int recomp_arcade_wrestler_count(void));
RECOMP_IMPORT("*", void recomp_arcade_wrestler_get(int i, u32 dst));
int plat_wrestler_count(void) { return recomp_arcade_wrestler_count(); }
// (2026-11-13, nmhandler) The stock Superstars' folders (exe arcade_wrestlers.cpp "stock folders", mod roster.c).
RECOMP_IMPORT("*", int recomp_arcade_stock_count(void));
RECOMP_IMPORT("*", void recomp_arcade_stock_get(int i, u32 dst));
RECOMP_IMPORT("*", int recomp_arcade_stock_photo(int i, int c, u32 dst));
RECOMP_IMPORT("*", void recomp_arcade_stock_note(int i, int what_costume, int a, u32 b));
RECOMP_IMPORT("*", int recomp_arcade_stock_slots(int i, u32 dst));   // (folderdata 2026-11-26: his folder's moves.json)
int plat_stock_count(void) { return recomp_arcade_stock_count(); }
void plat_stock_get(int i, u32 dst) { recomp_arcade_stock_get(i, dst); }
int plat_stock_photo(int i, int c, u32 dst) { return recomp_arcade_stock_photo(i, c, dst); }
void plat_stock_note(int i, int what, int c, int a, u32 b) { recomp_arcade_stock_note(i, what << 8 | (c & 0xFF), a, b); }
int plat_stock_slots(int i, u32 dst) { return recomp_arcade_stock_slots(i, dst); }
// (2026-11-13, removal) The stock Superstars whose folders were deleted (exe arcade_wrestlers.cpp), and the mod's lines about
// what it did with whatever still names one (mod roster.c "removed").
RECOMP_IMPORT("*", int recomp_arcade_removed_count(void));
RECOMP_IMPORT("*", int recomp_arcade_removed_get(int i));
RECOMP_IMPORT("*", void recomp_arcade_removal_text(u32 text));
int plat_removed_count(void) { return recomp_arcade_removed_count(); }
int plat_removed_get(int i) { return recomp_arcade_removed_get(i); }
void plat_removal_text(const char* text) { recomp_arcade_removal_text((u32)text); }
// (2026-11-14, families) The families -- one select box, an ordered list of variants -- as the exe read them (exe
// arcade_wrestlers.cpp "families": families.json, or the default data), and the mod's lines about them (mod variants.c).
RECOMP_IMPORT("*", int recomp_arcade_family_of(u32 id));
RECOMP_IMPORT("*", int recomp_arcade_family_size(int f));
RECOMP_IMPORT("*", u32 recomp_arcade_family_variant(int f, int k));
RECOMP_IMPORT("*", void recomp_arcade_family_text(u32 text));
int plat_family_of(u32 id) { return recomp_arcade_family_of(id); }
int plat_family_size(int f) { return recomp_arcade_family_size(f); }
u32 plat_family_variant(int f, int k) { return recomp_arcade_family_variant(f, k); }
void plat_family_text(const char* text) { recomp_arcade_family_text((u32)text); }
RECOMP_IMPORT("*", u32 recomp_arcade_family_slot(int f));
RECOMP_IMPORT("*", u32 recomp_arcade_hidden(u32 id));
u32 plat_family_slot(int f) { return recomp_arcade_family_slot(f); }
u32 plat_hidden(u32 id) { return recomp_arcade_hidden(id); }
// (rostertags, 2026-11-21: a folder's "class" and the rivals.json pairs -- exe arcade_wrestlers.cpp; mod roster.c roster tags)
RECOMP_IMPORT("*", u32 recomp_arcade_wrestler_class(u32 id));
RECOMP_IMPORT("*", int recomp_arcade_rivals(u32 a, u32 b));
u32 plat_wrestler_class(u32 id) { return recomp_arcade_wrestler_class(id); }
int plat_rivals(u32 a, u32 b) { return recomp_arcade_rivals(a, b); }
RECOMP_IMPORT("*", int recomp_arcade_family_rest(u32 id));
int plat_family_rest(u32 id) { return recomp_arcade_family_rest(id); }
// (sameperson, 2026-11-27: the person a Superstar is -- equal for two versions of one man: exe arcade_wrestlers.cpp person_of_id)
RECOMP_IMPORT("*", int recomp_arcade_person_of(u32 id));
int plat_person_of(u32 id) { return recomp_arcade_person_of(id); }
// (2026-11-12, handlers: a folder wrestler's own low-detail model -- exe arcade_wrestlers.cpp, mod parts.c / files.c)
RECOMP_IMPORT("*", u32 recomp_arcade_wrestler_file(u32 file, u32 dest));
RECOMP_IMPORT("*", int recomp_arcade_wrestler_model(int i, int costume, u32 model));
RECOMP_IMPORT("*", void recomp_arcade_wrestler_model_note(int i, int costume, int bytes_differ, u32 files));
u32 plat_wrestler_file(u32 file, u32 dest) { return recomp_arcade_wrestler_file(file, dest); }
int plat_wrestler_model(int i, int costume, u32 model) { return recomp_arcade_wrestler_model(i, costume, model); }
void plat_wrestler_model_note(int i, int costume, int bytes_differ, u32 files) { recomp_arcade_wrestler_model_note(i, costume, bytes_differ, files); }
// (2026-11-13, handlers1: the model's game file numbers given on demand -- where the game keeps what holds them; the QA
//  check of a model with no built-in twin)
RECOMP_IMPORT("*", void recomp_arcade_wrestler_model_where(u32 slots, u32 slot_count, u32 shared_list));
RECOMP_IMPORT("*", u32 recomp_arcade_wrestler_model_check(int i, int costume, u32 model));
void plat_wrestler_model_where(u32 slots, u32 slot_count, u32 shared_list) { recomp_arcade_wrestler_model_where(slots, slot_count, shared_list); }
u32 plat_wrestler_model_check(int i, int costume, u32 model) { return recomp_arcade_wrestler_model_check(i, costume, model); }
// (2026-11-13, filepool) The numbers a folder model's files can have (files.c files_pool_send), and the end of a slot's
// load (func_80016464 below): the exe gives his files numbers only for the load.
RECOMP_IMPORT("*", void recomp_arcade_wrestler_file_pool(u32 ranges, u32 count));
RECOMP_IMPORT("*", void recomp_arcade_wrestler_model_loaded(u32 desc));
void plat_wrestler_file_pool(u32 ranges, u32 count) { recomp_arcade_wrestler_file_pool(ranges, count); }
void plat_wrestler_get(int i, u32 dst) { recomp_arcade_wrestler_get(i, dst); }
// (2026-11-13, movesets) Folder wrestler i's moveset as a list of slots (his moves.json), into dst (none if 0): 1 if he has
// one. And a QA note about a moveset unpacked, for the exe's log (roster.c moves_twin).
RECOMP_IMPORT("*", int recomp_arcade_wrestler_slots(int i, u32 dst));
RECOMP_IMPORT("*", void recomp_arcade_moves_note(u32 what, u32 id, u32 a, u32 b));
int plat_wrestler_slots(int i, u32 dst) { return recomp_arcade_wrestler_slots(i, dst); }
void plat_moves_note(u32 what, u32 id, u32 a, u32 b) { recomp_arcade_moves_note(what, id, a, b); }
// (2026-11-13, movelib) Moves of other games and of folders (movex.c): a library move or a folder's own by its ID (movelib2:
// the library's too, served by the exe), with its animations' game file numbers given for the match (3 u16 into out; 0: it can't be had, the exe's log says why); how
// many built-in library moves the exe has (the mod's move_lib.h must have as many); a folder animation's header and record
// (40 bytes into dst; 0: the number isn't one), its "ROM" place and its bytes there; and where the slots' animation tables
// and the game's animation players are (the exe gives a folder's numbers to another only once none of them names one).
RECOMP_IMPORT("*", int recomp_arcade_move_own(u32 id, u32 out));
RECOMP_IMPORT("*", u32 recomp_arcade_move_lib_n(void));
RECOMP_IMPORT("*", u32 recomp_arcade_move_lib_stamp(void));   // (2026-11-13, movelib2: the library's stamp, move_lib.h's)
RECOMP_IMPORT("*", int recomp_arcade_anim_meta(u32 file, u32 dst));
RECOMP_IMPORT("*", u32 recomp_arcade_anim_rom(u32 file));
RECOMP_IMPORT("*", void recomp_arcade_anim_read(u32 rom, u32 dst, u32 len));
RECOMP_IMPORT("*", void recomp_arcade_movex_where(u32 files, u32 slots_entries, u32 players, u32 players_stride));
int plat_move_own(u32 id, u32 out) { return recomp_arcade_move_own(id, out); }
u32 plat_move_lib_n(void) { return recomp_arcade_move_lib_n(); }
u32 plat_move_lib_stamp(void) { return recomp_arcade_move_lib_stamp(); }
// (2026-11-13, movelib2) A folder wrestler's moves.json edits ("records", "extra"): how many, and edit k (84 bytes) into dst.
RECOMP_IMPORT("*", int recomp_arcade_wrestler_edit(int i, int k, u32 dst));
int plat_wrestler_edit(int i, int k, u32 dst) { return recomp_arcade_wrestler_edit(i, k, dst); }
int plat_anim_meta(u32 file, u32 dst) { return recomp_arcade_anim_meta(file, dst); }
u32 plat_anim_rom(u32 file) { return recomp_arcade_anim_rom(file); }
void plat_anim_read(u32 rom, u32 dst, u32 len) { recomp_arcade_anim_read(rom, dst, len); }
void plat_movex_where(u32 files, u32 slots_entries, u32 players, u32 players_stride) { recomp_arcade_movex_where(files, slots_entries, players, players_stride); }
// (2026-11-13, seatsroot: staging seats, roster.c -- a folder wrestler found by his game number without fetching every
//  folder, his game number by his folder, and the seats' lines in the game's log)
RECOMP_IMPORT("*", int recomp_arcade_wrestler_find(u32 id));
RECOMP_IMPORT("*", u32 recomp_arcade_wrestler_id(int i));
RECOMP_IMPORT("*", void recomp_arcade_seat_note(int kind, int seat, int folder, int other));
int plat_wrestler_find(u32 id) { return recomp_arcade_wrestler_find(id); }
u32 plat_wrestler_id(int i) { return recomp_arcade_wrestler_id(i); }
void plat_seat_note(int kind, int seat, int folder, int other) { recomp_arcade_seat_note(kind, seat, folder, other); }
// (2026-11-13, seatsroot: the save sidecar, save.c -- the exe keeps it beside the save, by string ID)
RECOMP_IMPORT("*", void recomp_arcade_sidecar_put(u32 buf, int len));
RECOMP_IMPORT("*", int recomp_arcade_sidecar_get(u32 buf, int max));
void plat_sidecar_put(u32 buf, int len) { recomp_arcade_sidecar_put(buf, len); }
int plat_sidecar_get(u32 buf, int max) { return recomp_arcade_sidecar_get(buf, max); }
RECOMP_IMPORT("*", int recomp_arcade_heap_test(void));
RECOMP_IMPORT("*", void recomp_arcade_heap_note(u32 low, u32 high, u32 big));
int plat_heap_test(void) { return recomp_arcade_heap_test(); }
void plat_heap_note(u32 low, u32 high, u32 big) { recomp_arcade_heap_note(low, high, big); }
// (func_80034618 osContGetReadData moved native: exe/WWFNoMercyRecomp/src/main/native/native_input.cpp)

// Controller & rumble libultra overrides (func_800344F0, func_80034590, func_80034570, func_800399D4, func_80039890):
// migrated to native C++ overrides in exe/WWFNoMercyRecomp/src/main/native/native_input.cpp (tools/lift/native_overrides.json).

// (func_800EF478 attract demo setup moved native: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp)
#ifdef ARCADE_TEST
void arcade_on_demo_setup(void) {
    arcade_demo_setup_done();
}
#endif

// (ovl_a func_800E8A14 story page wait moved native: native_hooks.cpp calls native::logic_story_page() directly)
#ifdef ARCADE_TEST
void arcade_page_wait_pre(void) {
    if (arcade_story_page()) RD16(NM_PRESSED) |= BTN_A;
}
#endif

// (func_800DD5A4, func_80117714, func_80117A84, func_8000073C, func_80114514 moved native: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp)

int plat_key_down(int scancode) {
    return recomp_get_key_down((unsigned int)scancode) != 0;
}

// The full-detail models' per-frame work, native (exe: src/main/arcade_hd.cpp; src/hd.c)
RECOMP_IMPORT("*", int recomp_arcade_hd_blend(u32 bones, u32 table, u32 vtx, u32 mats));
RECOMP_IMPORT("*", void recomp_arcade_hd_hand(u32 args));
RECOMP_IMPORT("*", void recomp_arcade_hd_time(int what));
int plat_hd_blend(u32 bones, u32 table, u32 vtx, u32 mats) { return recomp_arcade_hd_blend(bones, table, vtx, mats); }
void plat_hd_hand(u32 args) { recomp_arcade_hd_hand(args); }
void plat_hd_time(int what) { recomp_arcade_hd_time(what); }

// The operator's settings are the mod's options (mod.toml: the same ids). Enum options come back as
// the option's index.
// (ctrlsave, 2026-11-25) continue_secs is told by its whole name. The test was the first three letters, "con", and
// "controls" (F2's CONTROL MODE) starts with them too: CONTROL MODE was read as the continue timer (10 s: not 0, so
// 6-BUTTON at every start) and saved as the timer's fallback index (1: 6-BUTTON) -- the player's N64 never kept.
static int is_continue_secs(const char* key) {
    const char* k = "continue_secs";
    while (*key && *key == *k) { key++; k++; }
    return *key == 0 && *k == 0;
}
u32 plat_config(const char* key, u32 fallback) {
    if (is_continue_secs(key)) {
        u32 i = (u32)recomp_get_config_u32("continue_secs");
        return i < 6 ? 5 * (i + 1) : fallback;            // ("5" .. "30")
    }
    return (u32)recomp_get_config_u32(key);
}

RECOMP_IMPORT("*", void recomp_arcade_picture(u32 v));
void plat_picture(u32 v) { recomp_arcade_picture(v); }
RECOMP_IMPORT("*", void recomp_arcade_host(s32 volume, s32 rumble, s32 deadzone));
void plat_host(s32 volume, s32 rumble, s32 deadzone) { recomp_arcade_host(volume, rumble, deadzone); }
RECOMP_IMPORT("*", void recomp_arcade_view_replace(u32 head, u32 end));
void plat_view_replace(u32 head, u32 end) { recomp_arcade_view_replace(head, end); }
void plat_config_set(const char* key, u32 value) {
    if (is_continue_secs(key)) value = value >= 5 && value <= 30 ? value / 5 - 1 : 1;   // continue_secs: the Enum's index
    recomp_set_config_u32(key, value);
}

// Controllers: the exe's (src/main/arcade_pads.cpp)
RECOMP_IMPORT("*", int recomp_arcade_pad_name(int player, char* buf, int len));
RECOMP_IMPORT("*", unsigned int recomp_arcade_pad_buttons(int player));
RECOMP_IMPORT("*", int recomp_arcade_pad_learn_start(int player));
RECOMP_IMPORT("*", int recomp_arcade_pad_learn_read(int player, char* buf, int len));
RECOMP_IMPORT("*", int recomp_arcade_pad_learn_apply(int player, char* elements));
RECOMP_IMPORT("*", void recomp_arcade_pad_swap(void));
RECOMP_IMPORT("*", void recomp_arcade_quit(void));
RECOMP_IMPORT("*", int recomp_arcade_bind_name(int dev, int row, char* buf, int len));
RECOMP_IMPORT("*", int recomp_arcade_bind_start(int dev, int row));
RECOMP_IMPORT("*", int recomp_arcade_bind_poll(void));
RECOMP_IMPORT("*", void recomp_arcade_bind_clear(int dev, int row));
RECOMP_IMPORT("*", void recomp_arcade_bind_reset(int dev));
RECOMP_IMPORT("*", int recomp_arcade_bind_stick(int dev, int which));
// Commentary: the exe's (src/main/commentary/arcade_commentary.cpp)
RECOMP_IMPORT("*", int recomp_arcade_comm_event(int ev, int a, int b, int arg));
RECOMP_IMPORT("*", int recomp_arcade_comm_tick(int in_match));
RECOMP_IMPORT("*", void recomp_arcade_comm_config(int on, int volume, int talk));
RECOMP_IMPORT("*", void recomp_arcade_comm_reset(void));
RECOMP_IMPORT("*", int recomp_arcade_comm_available(void));
void plat_comm_event(int ev, int a, int b, int arg) { recomp_arcade_comm_event(ev, a, b, arg); }
int plat_comm_tick(int in_match) { return recomp_arcade_comm_tick(in_match); }
void plat_comm_config(int on, int volume, int talk) { recomp_arcade_comm_config(on, volume, talk); }
void plat_comm_reset(void) { recomp_arcade_comm_reset(); }
int plat_comm_available(void) { return recomp_arcade_comm_available(); }
int plat_pad_name(int player, char* buf, int len) { return recomp_arcade_pad_name(player, buf, len); }
u32 plat_pad_buttons(int player) { return recomp_arcade_pad_buttons(player); }
int plat_pad_learn_start(int player) { return recomp_arcade_pad_learn_start(player); }
int plat_pad_learn_read(int player, char* buf, int len) { return recomp_arcade_pad_learn_read(player, buf, len); }
int plat_pad_learn_apply(int player, char* elements) { return recomp_arcade_pad_learn_apply(player, elements); }
void plat_pad_swap(void) { recomp_arcade_pad_swap(); }
void plat_quit(void) { recomp_arcade_quit(); }
int plat_bind_name(int dev, int row, char* buf, int len) { return recomp_arcade_bind_name(dev, row, buf, len); }
int plat_bind_start(int dev, int row) { return recomp_arcade_bind_start(dev, row); }
int plat_bind_poll(void) { return recomp_arcade_bind_poll(); }
void plat_bind_clear(int dev, int row) { recomp_arcade_bind_clear(dev, row); }
void plat_bind_reset(int dev) { recomp_arcade_bind_reset(dev); }
int plat_bind_stick(int dev, int which) { return recomp_arcade_bind_stick(dev, which); }
RECOMP_IMPORT("*", int recomp_arcade_story_scan(void));
RECOMP_IMPORT("*", int recomp_arcade_story_menu(int i, char* buf, int len));
RECOMP_IMPORT("*", int recomp_arcade_story_pack(int i, u8* dst, int maxlen));
int plat_story_scan(void) { return recomp_arcade_story_scan(); }
int plat_story_menu(int i, char* buf, int len) { return recomp_arcade_story_menu(i, buf, len); }
RECOMP_IMPORT("*", int recomp_arcade_story_error(int i, char* buf, int len));
int plat_story_error(int i, char* buf, int len) { return recomp_arcade_story_error(i, buf, len); }
int plat_story_pack(int i, u8* dst, int maxlen) { return recomp_arcade_story_pack(i, dst, maxlen); }
RECOMP_IMPORT("*", int recomp_arcade_pages(u8* dst, int maxlen));
int plat_pages_pack(u8* dst, int maxlen) { return recomp_arcade_pages(dst, maxlen); }

// Game functions (arcade.h's GF_*), by their recompiled names. The menus' ones are ovl_c's; the
// arcade only calls them while that overlay is loaded.
extern void func_8012D2EC(s32);
extern void func_8012D720(void);
extern void func_8012D614(void);
extern void func_8013DA18(void);
extern void func_80110FD0_ovl_c(s32, s32);
extern void func_80132EB4(void);
extern void func_80003714(s32);
extern void func_80133DF8(void);
extern void func_8013437C(void);
extern void func_8014227C(void);
extern void func_80143390(void);
extern void func_80135534(s32);
extern void func_80133CD8(void);
extern s32 func_8010F0A8(s32, u32, u32);
extern void func_80118A20(u32, u32, u32, u32);
extern void func_80134140(s32);
extern void func_80135728(s32);
extern s32 func_80136784(s32);
extern void func_8010D874(s32);
extern void func_80136CC8(s32);
extern s32 func_801199F0(s32);
extern s32 func_800EC484(u32, s32);
extern s32 func_8012EA9C(u32, u32);
extern void func_80114514(void);
extern void func_800159FC(s32, s32);
extern void func_8000B60C(u32, u32);
extern u32 func_8000AEC8(s32, s32);
extern s32 func_80134830(u32);
extern u32 func_8002B12C(u32, s32);
extern void func_800DF5DC(u32);
extern u32 func_800DF3BC(u32, u32);
extern s32 func_801202F4(u32);
extern void func_800EB6D4(u32, s32);
extern u32 func_800DD6F4(u32, s32);
extern u32 func_8010CC10(u32, s32);
extern s32 func_80138360(void);
extern s32 func_800ED958(u32, s32);
extern s32 func_800EDD84(u32);
extern s32 func_800EDE48(u32);
extern void func_800EE084(u32);
extern void func_80017C64(s32, s32, s32);
extern s32 func_8013E870(u32, u32, u32);

#ifdef ARCADE_TEST
s32 plat_game_call(int fn, u32 a0, u32 a1, u32 a2) {
    switch (fn) {
    case GF_PAGE_INIT: func_8012D2EC((s32)a0); return 0;
    case GF_EXH_INIT: func_8012D720(); return 0;
    case GF_INIT_5: func_8012D614(); return 0;
    case GF_INIT_14: func_8013DA18(); return 0;
    case GF_SELECT_INIT: func_80110FD0_ovl_c((s32)a0, (s32)a1); return 0;
    case GF_INIT_17: func_80132EB4(); return 0;
    case GF_80003714: func_80003714((s32)a0); return 0;
    case GF_INIT_21: func_80133DF8(); return 0;
    case GF_INIT_20: func_8013437C(); return 0;
    case GF_INIT_33: func_8014227C(); return 0;
    case GF_INIT_34: func_80143390(); return 0;
    case GF_INIT_25: func_80135534((s32)a0); return 0;
    case GF_INIT_22: func_80133CD8(); return 0;
    case GF_ACTION: return func_8010F0A8((s32)a0, a1, a2);
    case GF_RULES_PRESET: func_80134140((s32)a0); return 0;
    case GF_SELECT_DONE: func_80135728((s32)a0); return 0;
    case GF_FINALIZE: return func_80136784((s32)a0);
    case GF_SETTINGS_SLOT: func_8010D874((s32)a0); return 0;
    case GF_BUILD_RECORDS: func_80136CC8((s32)a0); return 0;
    case GF_RR_ENTRANT: return func_801199F0((s32)a0);
    case GF_ELIMINATE: func_80118A20(a0, a1, a2, 0); return 0;
    case GF_RETARGET: return func_800EC484(a0, (s32)a1);
    case GF_FACING: return func_8012EA9C(a0, a1);
    case GF_MATCH_STEP: func_80114514(); return 0;
    case GF_PLAYER_SHOW: func_800159FC((s32)a0, (s32)a1); return 0;
    case GF_LOOK: func_8000B60C(a0, a1); return 0;
    case GF_ROPES_TEST: return func_801202F4(a0);
    case GF_SET_STATE: func_800EB6D4(a0, (s32)a1); return 0;
    case GF_TEXT_BANK: return (s32)func_800DD6F4(a0, (s32)a1);
    case GF_SCENE_TEXT_BANK: return (s32)func_8010CC10(a0, (s32)a1);
    case GF_RATING: return func_80138360();
    case GF_COND: return func_800ED958(a0, (s32)a1);
    case GF_COND_RANK: return func_800EDD84(a0);
    case GF_COND_STATS: return func_800EDE48(a0);
    case GF_HISTORY_RUMBLE: func_800EE084(a0); return 0;
    case GF_PLAY_SONG: func_80017C64((s32)a0, (s32)a1, (s32)a2); return 0;
    case GF_PAGE_MEMBER: return (s32)func_8000AEC8((s32)a0, (s32)a1);
    case GF_RR_ELIGIBLE: return func_80134830(a0);
    case GF_AUDIO_DMA: return (s32)func_8002B12C(a0, (s32)a1);
    case GF_SPRITE_RELEASE: func_800DF5DC(a0); return 0;
    case GF_MENU_TEXT: return (s32)func_800DF3BC(a0, a1);
    case GF_GROUND_GRAPPLE: return func_8013E870(a0, a1, a2);
    }
    return -1;
}
#endif

extern u32 func_800DF3BC(u32, u32);
extern void func_800DD5A4(u32, s32, s32, u32, u32);
u32 plat_text_sprite(const char* s, u32 style) { return func_800DF3BC((u32)s, style); }
void plat_sprite_request(u32 id, s32 x, s32 y, u32 style, u32 flags) { func_800DD5A4(id, x, y, style, flags); }
extern u32 func_80009F6C(u32, u32);
u32 plat_game_text(const char* s, u32 style) { return func_80009F6C((u32)s, style); }
extern void func_8000A1BC(u32);
void plat_game_text_free(u32 rec) { func_8000A1BC(rec); }
extern u32 func_800173C0(u32);
void plat_sound(u32 id) { func_800173C0(id); }

// ---- the single-player Royal Rumble (see logic.c) ----
// These always call through: each body does nothing unless the arcade's own Rumble is set up (rr_mode, which only
// the arcade's championship-list row -- rr_open -- and its QA bench set), so a Rumble from the game's own Multi Play
// menu is the game's in either mode until the plan's W10 brings the F2 Rumble settings to it.
// (func_80136784, func_8011D400, func_800DEDE0 moved native: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp;
//  ring_void_guard + arcade_rr_frame called directly in native_hooks.cpp)
#ifdef ARCADE_TEST
void arcade_rumble_frame_pre(void) {
    ring_void_guard();                              // (every match: a man left at the mat's height past the apron, logic.c)
    arcade_rr_frame();                              // (nothing unless the arcade's Rumble is live: rr_live())
}
#endif


// (func_800E299C, func_800E2AC0, func_80005EFC, func_8013CBAC moved native: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp)
// (func_80002268 scene_world moved native: exe/WWFNoMercyRecomp/src/main/native/native_gameplay.cpp)
// (func_80130878 movex_anim and func_80011A54/11A78/11AC0/11AE8/11BD8/11D30/11340 animation metadata & streaming
//  moved native: exe/WWFNoMercyRecomp/src/main/native/native_movex.cpp)

// (func_8010C998 media_video_select and func_8000AB64/800037EC/8000AAF4/800E22D8 moved native:
//  exe/WWFNoMercyRecomp/src/main/native/native_media.cpp)
extern s32 tron_stop_fade;   // (2026-11-11: the fade's length reaches the exe, so a native theme fades with the game's song: tron.c)
void arcade_tron_music_stop(s32 fade) { tron_stop_fade = fade; tron_music(0); }   // (func_800037BC moved native: native_hooks.cpp)
// (func_8011E488 moved native: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp)

// (func_8002B0C0 themes_audio_dma moved native: exe/WWFNoMercyRecomp/src/main/native/native_audio_dma.cpp)

// (func_80003BD0 files_info moved native: exe/WWFNoMercyRecomp/src/main/native/native_files.cpp)
// (func_80015D8C skel_setup moved native: exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp)
// JR and King at the announce table: the exe's (exe src/main/native/native_announce.cpp: func_8001DB4C / 8001DF38 taken over
// natively, wwe13crowd step 10 S5). The one interface the mod's features that aren't native yet reach them by (arcade.h):
RECOMP_IMPORT("*", void recomp_arcade_announce_frame(void));
RECOMP_IMPORT("*", u32 recomp_arcade_announce_file(u32 file, u32 dest));
RECOMP_IMPORT("*", int recomp_arcade_announce_where(float* xyz));
RECOMP_IMPORT("*", u32 recomp_arcade_announce_owner(u32 node));
RECOMP_IMPORT("*", int recomp_arcade_announce_free(void));
RECOMP_IMPORT("*", int recomp_arcade_announce_zbuf_wanted(void));
RECOMP_IMPORT("*", u32 recomp_arcade_announce_zdl_orig(u32 dl));
RECOMP_IMPORT("*", void recomp_arcade_announce_qa(u32 out));
RECOMP_IMPORT("*", u32 recomp_arcade_announce_listed(void));
RECOMP_IMPORT("*", void recomp_arcade_announce_table_qa(u32 out));
void plat_announce_frame(void) { recomp_arcade_announce_frame(); }
u32 plat_announce_file(u32 file, u32 dest) { return recomp_arcade_announce_file(file, dest); }
int plat_announce_where(float* xyz) { return recomp_arcade_announce_where(xyz); }
u32 plat_announce_owner(u32 node) { return recomp_arcade_announce_owner(node); }
int plat_announce_free(void) { return recomp_arcade_announce_free(); }
int plat_announce_zbuf_wanted(void) { return recomp_arcade_announce_zbuf_wanted(); }
u32 plat_announce_zdl_orig(u32 dl) { return recomp_arcade_announce_zdl_orig(dl); }
void plat_announce_qa(u32 out) { recomp_arcade_announce_qa(out); }
u32 plat_announce_listed(void) { return recomp_arcade_announce_listed(); }
void plat_announce_table_qa(u32 out) { recomp_arcade_announce_table_qa(out); }
// (func_80014F5C skel_visible and func_80014E44 skel_show moved native: exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp)
// (func_800DD740 story_card_text, func_8010CC38 story_scene_text, func_800EE1F0 story_branch,
//  func_800ED130 story_set_node, func_8010D1E0 story_scene_cond moved native:
//  exe/WWFNoMercyRecomp/src/main/native/native_story.cpp)
// (func_80016464 skel_textures moved native: exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp;
//  func_80016D2C hands_frame moved native: exe/WWFNoMercyRecomp/src/main/native/native_hands.cpp;
//  func_80003C94 files_read moved native: exe/WWFNoMercyRecomp/src/main/native/native_files.cpp)

// The content packs: files in the game's "content" folder, which the program loads into game memory the first time any
// of them is asked for (exe src/main/arcade_packs.cpp). plat_pack gives a pack's address, by PACK_* number (arcade.h).
RECOMP_IMPORT("*", u32 recomp_arcade_pack_load(s32 which));
u32 plat_pack(int which) {
    static u32 known[PACK_COUNT + 16 + FOLDER_THEMES + FOLDER_VIDEOS];     // (Those built in, then from wrestler folders: models, themes, videos.)
    if (!known[which]) known[which] = recomp_arcade_pack_load(which);
    return known[which];
}
// QA: tells the exe which memory holds the packs, so that it can make it read-only and catch anything that writes there.
void plat_guard(u32 at) { RD32(at + 4) = plat_pack(PACK_CONTENT); RD32(at + 8) = recomp_arcade_pack_load(-1); RD32(at) = 0x47415244u; }
u32 plat_wmport_rom(u32 off) { return 0; }
void plat_wmport_read(u32 off, u32 dst, u32 len) {
    const u8* s = (const u8*)plat_pack(PACK_WMPORT) + off; u8* d = (u8*)dst;
    for (u32 i = 0; i < len; i++) d[i] = s[i];
}
void plat_content_read(u32 off, u32 dst, u32 len) {
    const u8* s = (const u8*)plat_pack(PACK_CONTENT) + off; u8* d = (u8*)dst;
    for (u32 i = 0; i < len; i++) d[i] = s[i];
}
// (func_800EC554, func_800EBF70, func_800EC268 moved native: exe/WWFNoMercyRecomp/src/main/native/native_hooks.cpp)
// (func_800EE3EC bigshow_story_rumble moved native: exe/WWFNoMercyRecomp/src/main/native/native_bigshow.cpp)

RECOMP_IMPORT("*", void recomp_arcade_files_pool_send(void));
RECOMP_IMPORT("*", u32 recomp_arcade_files_ext_read(u32 file, u32 dest));
void plat_files_pool_send(void) { recomp_arcade_files_pool_send(); }
u32 plat_files_ext_read(u32 file, u32 dest) { return recomp_arcade_files_ext_read(file, dest); }

RECOMP_IMPORT("*", void recomp_arcade_bigshow_frame(s32 on));
RECOMP_IMPORT("*", void recomp_arcade_bigshow_pack_pre(s32 moves, u32 src));
RECOMP_IMPORT("*", void recomp_arcade_bigshow_pack_post(void));
void plat_bigshow_frame(s32 on) { recomp_arcade_bigshow_frame(on); }
void plat_bigshow_pack_pre(s32 moves, u32 src) { recomp_arcade_bigshow_pack_pre(moves, src); }
void plat_bigshow_pack_post(void) { recomp_arcade_bigshow_pack_post(); }

RECOMP_IMPORT("*", void recomp_arcade_parts_model_post(u32 un, u32 model));
void plat_parts_model_post(u32 un, u32 model) { recomp_arcade_parts_model_post(un, model); }

RECOMP_IMPORT("*", void recomp_arcade_movex_pre(s32 slot, s32 late));
RECOMP_IMPORT("*", void recomp_arcade_movex_post(u32 ids));
RECOMP_IMPORT("*", s32 recomp_arcade_movex_chain_pick(u32 w, s32 owner, s32 entry));
RECOMP_IMPORT("*", void recomp_arcade_movex_chain_step(void));
RECOMP_IMPORT("*", s32 recomp_arcade_movex_legdrop_entry(s32 s));
RECOMP_IMPORT("*", s32 recomp_arcade_movex_qa_entry(s32 late, s32 k));
RECOMP_IMPORT("*", s32 recomp_arcade_movex_qa_subs(s32 s, u32 out, s32 max, s32 specials));
RECOMP_IMPORT("*", s32 recomp_arcade_movex_qa_own(s32 s, u32 out, s32 max));
RECOMP_IMPORT("*", s32 recomp_arcade_movex_qa_same_place(s32 a, s32 b));
void plat_movex_pre(s32 slot, s32 late) { recomp_arcade_movex_pre(slot, late); }
void plat_movex_post(u32 ids) { recomp_arcade_movex_post(ids); }
s32 plat_movex_chain_pick(u32 w, s32 owner, s32 entry) { return recomp_arcade_movex_chain_pick(w, owner, entry); }
void plat_movex_chain_step(void) { recomp_arcade_movex_chain_step(); }
s32 plat_movex_legdrop_entry(s32 s) { return recomp_arcade_movex_legdrop_entry(s); }
s32 plat_movex_qa_entry(s32 late, s32 k) { return recomp_arcade_movex_qa_entry(late, k); }
s32 plat_movex_qa_subs(s32 s, u32 out, s32 max, s32 specials) { return recomp_arcade_movex_qa_subs(s, out, max, specials); }
s32 plat_movex_qa_own(s32 s, u32 out, s32 max) { return recomp_arcade_movex_qa_own(s, out, max); }
s32 plat_movex_qa_same_place(s32 a, s32 b) { return recomp_arcade_movex_qa_same_place(a, b); }

RECOMP_IMPORT("*", void recomp_arcade_logic_rumble_share(u32 ptrs));
RECOMP_IMPORT("*", u32 recomp_arcade_logic_rng(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_flight_event(u32 code, u32 a, u32 b));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_label_text_draw(u32 dst, u32 r));
RECOMP_IMPORT("*", void recomp_arcade_logic_rr_open(s32 rebuild));
RECOMP_IMPORT("*", void recomp_arcade_logic_number_page_defs(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_number_page_frame(s32 hold_limits));
RECOMP_IMPORT("*", void recomp_arcade_logic_full_power(s32 s));
RECOMP_IMPORT("*", void recomp_arcade_logic_rumble_capture(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_rr_offer(u32 box));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_draw_lumberjacks(u32 ids, u32 looks, s32 n, u32 not_these, s32 n_not));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_picked_lumberjacks(u32 ids, u32 looks, s32 from, s32 n));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_not_a_wrestler(u32 id));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_rr_co_call(u32 how, s32 forced));
RECOMP_IMPORT("*", void recomp_arcade_logic_rr_frame(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_rr_match_setup(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_rr_finalize_pre(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_rr_finalize_post(void));
void plat_logic_rumble_share(u32 ptrs) { recomp_arcade_logic_rumble_share(ptrs); }
u32 plat_logic_rng(void) { return recomp_arcade_logic_rng(); }
void plat_logic_flight_event(u32 code, u32 a, u32 b) { recomp_arcade_logic_flight_event(code, a, b); }
s32 plat_logic_label_text_draw(u32 dst, u32 r) { return recomp_arcade_logic_label_text_draw(dst, r); }
void plat_logic_rr_open(s32 rebuild) { recomp_arcade_logic_rr_open(rebuild); }
void plat_logic_number_page_defs(void) { recomp_arcade_logic_number_page_defs(); }
void plat_logic_number_page_frame(s32 hold_limits) { recomp_arcade_logic_number_page_frame(hold_limits); }
void plat_logic_full_power(s32 s) { recomp_arcade_logic_full_power(s); }
void plat_logic_rumble_capture(void) { recomp_arcade_logic_rumble_capture(); }
void plat_logic_rr_offer(u32 box) { recomp_arcade_logic_rr_offer(box); }
s32 plat_logic_draw_lumberjacks(u32 ids, u32 looks, s32 n, u32 not_these, s32 n_not) { return recomp_arcade_logic_draw_lumberjacks(ids, looks, n, not_these, n_not); }
s32 plat_logic_picked_lumberjacks(u32 ids, u32 looks, s32 from, s32 n) { return recomp_arcade_logic_picked_lumberjacks(ids, looks, from, n); }
s32 plat_logic_not_a_wrestler(u32 id) { return recomp_arcade_logic_not_a_wrestler(id); }
s32 plat_logic_rr_co_call(u32 how, s32 forced) { return recomp_arcade_logic_rr_co_call(how, forced); }
void plat_logic_rr_frame(void) { recomp_arcade_logic_rr_frame(); }
void plat_logic_rr_match_setup(void) { recomp_arcade_logic_rr_match_setup(); }
void plat_logic_rr_finalize_pre(void) { recomp_arcade_logic_rr_finalize_pre(); }
void plat_logic_rr_finalize_post(void) { recomp_arcade_logic_rr_finalize_post(); }

RECOMP_IMPORT("*", void recomp_arcade_logic_settings_share(u32 ptrs));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_nm_mode(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_roster_opts_load(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_load_settings(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_save_settings(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_factory_settings(void));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_roster_opt(s32 i));
RECOMP_IMPORT("*", void recomp_arcade_logic_roster_service(s32 on));
RECOMP_IMPORT("*", void recomp_arcade_logic_menu_open(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_menu_close(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_menu_action(s32 act));
RECOMP_IMPORT("*", void recomp_arcade_logic_bind_begin(s32 dev, s32 row));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_bind_pos(s32 row));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_op_menu_frame(u32 task));
void plat_logic_settings_share(u32 ptrs) { recomp_arcade_logic_settings_share(ptrs); }
s32 plat_logic_nm_mode(void) { return recomp_arcade_logic_nm_mode(); }
void plat_logic_roster_opts_load(void) { recomp_arcade_logic_roster_opts_load(); }
void plat_logic_load_settings(void) { recomp_arcade_logic_load_settings(); }
void plat_logic_save_settings(void) { recomp_arcade_logic_save_settings(); }
void plat_logic_factory_settings(void) { recomp_arcade_logic_factory_settings(); }
s32 plat_logic_roster_opt(s32 i) { return recomp_arcade_logic_roster_opt(i); }
void plat_logic_roster_service(s32 on) { recomp_arcade_logic_roster_service(on); }
void plat_logic_menu_open(void) { recomp_arcade_logic_menu_open(); }
void plat_logic_menu_close(void) { recomp_arcade_logic_menu_close(); }
void plat_logic_menu_action(s32 act) { recomp_arcade_logic_menu_action(act); }
void plat_logic_bind_begin(s32 dev, s32 row) { recomp_arcade_logic_bind_begin(dev, row); }
s32 plat_logic_bind_pos(s32 row) { return recomp_arcade_logic_bind_pos(row); }
s32 plat_logic_op_menu_frame(u32 task) { return recomp_arcade_logic_op_menu_frame(task); }

RECOMP_IMPORT("*", void recomp_arcade_logic_menus_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_logic_menu_change(s32 next));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_menu_choose(s32 screen, s32 item_index, s32 action));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_menu_confirm(s32 screen, s32 index));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_menu_choose_action(s32 screen, s32 action));
RECOMP_IMPORT("*", void recomp_arcade_logic_tabs_without_belt(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_champ_rumble_slot(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_champ_survival_defs(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_champ_custom_defs(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_custom_label_lend(void));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_custom_row_on(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_list_rows(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_list_fade_in(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_list_close(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_list_open(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_list_back(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_custom_open(s32 i));
RECOMP_IMPORT("*", void recomp_arcade_logic_custom_frame(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_champ_versus_defs(void));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_champ_versus_on(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_versus_links(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_overlay_loaded(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_exh_rows_fix(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_menus_block_share(s32 tell));
RECOMP_IMPORT("*", void recomp_arcade_logic_menus_frame(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_demo_label_off(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_unlock_everything(void));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_story_card_waits(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_story_card_skip(s32 scr, s32 step));
RECOMP_IMPORT("*", void recomp_arcade_logic_qa_press_start_second(void));
void plat_logic_menus_share(u32 ptrs) { recomp_arcade_logic_menus_share(ptrs); }
void plat_logic_menu_change(s32 next) { recomp_arcade_logic_menu_change(next); }
s32 plat_logic_menu_choose(s32 screen, s32 item_index, s32 action) { return recomp_arcade_logic_menu_choose(screen, item_index, action); }
s32 plat_logic_menu_confirm(s32 screen, s32 index) { return recomp_arcade_logic_menu_confirm(screen, index); }
s32 plat_logic_menu_choose_action(s32 screen, s32 action) { return recomp_arcade_logic_menu_choose_action(screen, action); }
void plat_logic_tabs_without_belt(void) { recomp_arcade_logic_tabs_without_belt(); }
void plat_logic_champ_rumble_slot(void) { recomp_arcade_logic_champ_rumble_slot(); }
void plat_logic_champ_survival_defs(void) { recomp_arcade_logic_champ_survival_defs(); }
void plat_logic_champ_custom_defs(void) { recomp_arcade_logic_champ_custom_defs(); }
void plat_logic_custom_label_lend(void) { recomp_arcade_logic_custom_label_lend(); }
s32 plat_logic_custom_row_on(void) { return recomp_arcade_logic_custom_row_on(); }
void plat_logic_list_rows(void) { recomp_arcade_logic_list_rows(); }
void plat_logic_list_fade_in(void) { recomp_arcade_logic_list_fade_in(); }
void plat_logic_list_close(void) { recomp_arcade_logic_list_close(); }
void plat_logic_list_open(void) { recomp_arcade_logic_list_open(); }
void plat_logic_list_back(void) { recomp_arcade_logic_list_back(); }
void plat_logic_custom_open(s32 i) { recomp_arcade_logic_custom_open(i); }
void plat_logic_custom_frame(void) { recomp_arcade_logic_custom_frame(); }
void plat_logic_champ_versus_defs(void) { recomp_arcade_logic_champ_versus_defs(); }
s32 plat_logic_champ_versus_on(void) { return recomp_arcade_logic_champ_versus_on(); }
void plat_logic_versus_links(void) { recomp_arcade_logic_versus_links(); }
void plat_logic_overlay_loaded(void) { recomp_arcade_logic_overlay_loaded(); }
void plat_logic_exh_rows_fix(void) { recomp_arcade_logic_exh_rows_fix(); }
void plat_logic_menus_block_share(s32 tell) { recomp_arcade_logic_menus_block_share(tell); }
void plat_logic_menus_frame(void) { recomp_arcade_logic_menus_frame(); }
void plat_logic_demo_label_off(void) { recomp_arcade_logic_demo_label_off(); }
void plat_logic_unlock_everything(void) { recomp_arcade_logic_unlock_everything(); }
s32 plat_logic_story_card_waits(void) { return recomp_arcade_logic_story_card_waits(); }
void plat_logic_story_card_skip(s32 scr, s32 step) { recomp_arcade_logic_story_card_skip(scr, step); }
void plat_logic_qa_press_start_second(void) { recomp_arcade_logic_qa_press_start_second(); }

RECOMP_IMPORT("*", void recomp_arcade_logic_core_share(u32 ptrs));
RECOMP_IMPORT("*", void recomp_arcade_logic_frame(u32 task));
RECOMP_IMPORT("*", void recomp_arcade_logic_demo_setup_done(void));
RECOMP_IMPORT("*", void recomp_arcade_logic_qa_demo_flags(void));
RECOMP_IMPORT("*", s32 recomp_arcade_logic_entrant_video(void));
void plat_logic_core_share(u32 ptrs) { recomp_arcade_logic_core_share(ptrs); }
void plat_logic_frame(u32 task) { recomp_arcade_logic_frame(task); }
void plat_logic_demo_setup_done(void) { recomp_arcade_logic_demo_setup_done(); }
void plat_logic_qa_demo_flags(void) { recomp_arcade_logic_qa_demo_flags(); }
s32 plat_logic_entrant_video(void) { return recomp_arcade_logic_entrant_video(); }

// (func_8000AE38/8000AE78/8000B004/8000B4B8/8000B560/8000B834/8000B914/8000B9B0/8000A6DC/8000A758/8000A7D8/
//  800E3020/800E30DC/800E31C4/800E3330/800E5A44/800E4450 moved native: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp;
//  func_800DBA88 moved native: native_media.cpp; func_8001AC44 moved native: native_parts.cpp)
