"""wwe13crowd step 11 (2026-12-02): our own copy of the entrance's step picker, func_80109F88 (ovl_b, pick_entrance_step), made
from its proved converted text (tools/lift/candidates_orig.json, the originals tier) and changed only where the mod's MIPS edits
(mod/gen/patches.py, until this step) changed it:

  - its test of the video step (steps 4 / 10 / 16 / 22: the call at 0x8010A070 asks func_8010C998 for the entering Superstar's
    video): the mod's edit called logic.c's entrance_video_step there, which asked media.c's media_video_select (the mod's
    RECOMP_PATCH of func_8010C998) for the video's list and answered "none" with FULL SCREEN TITANTRONS off. The copy calls the
    game's func_8010C998 entry -- which the mod's patch still answers with media_video_select -- and takes its answer through
    ent::video_step_answer (native_entrance.cpp: "none" with the option off, read from the mod's settings at the step);
  - the close shot's byte (0x80106518, at sub-step 3) from the arena's own table (ent::close_byte: arena.c's arena_close_tab,
    told with the arena's other variables), where the mod's edit read it through that variable.

And the full-arena entrances (wwe13crowd step 11: the close shots show the arena in play -- its stage, set, ramp and crowd --
and the close set is not built for them; docs/WWE13.md "Entrances in the full arena"; what each ent:: call does is
native_entrance.cpp's):

  - func_80109F88 also: each step picked ends the close shot's frame (ent::frame_off); the close shot (sub-step 3) has its
    effect sets set up by ent::close_shot_effects and is shown by ent::close_shot_shown (the arena, not the close scene, in a
    full-arena entrance; the game's own calls otherwise);
  - func_8011D2F8 (the entrance effect sets) -> native::entrance_effect_sets_full: the sets from ent::fx_table (the arena's own
    table with its close sets placed at the stage), the stage's own set where it stands (not moved by -0xA28 toward the close
    scene);
  - func_8010B778 (run_entrance_step, the entrance player's frame): step 1 begins the entrances through ent::entrances_begin
    (the close scene -- the game's switch_venue_scene(venue + 10) -- built only where the entrance has no stage in the arena)
    and step 0x1F ends them through ent::entrances_end, before the game's switch_venue_scene(venue) (and step 0x1E: a Royal
    Rumble leaves its entrances for the match there);
  - func_800E6274 (a scene actor's frame): his pose and shadow lifted by the ground under him while the close shot's frame is
    in the arena (ent::pose, ent::shadow_y; his place stays the game's);
  - func_800E5F64 (the point a scene shot looks at): an actor's height lifted the same way (ent::lift_of_place).

Writes exe/WWFNoMercyRecomp/src/main/native/native_entrance_copies.inc (included by native_entrance.cpp). Run it again when the
text is proved again (a conversion night).
usage: python tools/lift/entrance_native_copies.py <source tree>"""
import json
import os
import re
import sys

W = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
HERE = os.path.join(W, 'tools', 'lift')
ORIG = json.load(open(os.path.join(HERE, 'candidates_orig.json')))
CONV = json.load(open(os.path.join(HERE, 'candidates.json')))
COPIES = []     # (function, native name, its source, the text)


def edit(fn, text, old, new):
    if text.count(old) != 1:
        raise SystemExit('%s: the text to change is there %d times, not once: %s' % (fn, text.count(old), old))
    return text.replace(old, new)


def copy(fn, name, edits, source=ORIG, source_name='candidates_orig.json'):
    t = source[fn]['cpp']
    if not re.match(r'(\w[\w<> *]*?) %s\(' % fn, t):
        raise SystemExit('%s: no definition at the text\'s head' % fn)
    t = t.replace(' %s(' % fn, ' %s(' % name, 1)
    for old, new in edits:
        t = edit(fn, t, old, new)
    COPIES.append((fn, name, source_name, t))


copy('func_80109F88', 'pick_entrance_step', [
    # the video step's test (0x8010A070): the game's func_8010C998 entry, its answer through the FULL SCREEN TITANTRONS option
    ('temp_v0_7 = lift_call<s32>(ctx, ::func_8010C998)(lift_call<s32>(ctx, ::func_8000BBD0)(temp_a0_3, temp_a1_2))',
     'temp_v0_7 = ent::video_step_answer(lift_call<s32>(ctx, ::func_8010C998)(lift_call<s32>(ctx, ::func_8000BBD0)(temp_a0_3, temp_a1_2)))'),
    # the close shot's byte (0x8010A6B8..A6C0): the arena's own table
    ('temp_v0_50 = M2C_FIELD(((temp_v1_21 * 3) + 0x80120000), P<u8> , 0x57B8);',
     'temp_v0_50 = ent::close_byte(temp_v1_21);   // (the arena\'s own table: 0x801257B8 for the game\'s arenas)'),
    # (full-arena entrances) every step picked ends the close shot's frame
    ('    var_s1 = arg0;\n', '    ent::frame_off();   // (the close shot\'s frame ends with its step)\n    var_s1 = arg0;\n'),
    # the close shot's effect sets: the arena's own, its close sets placed at its stage, in a full-arena entrance
    ('temp_ret_11 = lift_call<s32>(ctx, ::func_8011D2F8)(temp_a0_12 + 0xA, temp_ret_10 & 0xF, temp_a2_2);',
     'temp_ret_11 = ent::close_shot_effects(ctx, temp_a0_12, temp_ret_10 & 0xF, temp_a2_2);'),
    # the close shot shown: the arena (the close shot's frame at its stage), or the close scene
    ('                lift_call<s32>(ctx, ::func_8001E7A4)(0);\n                lift_call<s32>(ctx, ::func_8002173C)(1);\n',
     '                ent::close_shot_shown(ctx);   // (the arena in a full-arena entrance; else show_arena(0), show_closeup_scene(1))\n'),
    # (Full Continuous Entrances) tag teams walk out together (skip odd entrants when even partner is active)
    ('            if (var_s0 != 5) {\n',
     '            if ((var_s0 != 5) && !fullent::skip_tag_odd_entrant(var_s2)) {\n'),
    # (Full Continuous Entrances) keep sub-step 4 (steps 6/0xC/0x12/0x18) when FULL ENTRANCES is ON
    ('lift_out_v1 = temp_v1_2, (temp_v1_2 == 0)) && (lift_out_v1 = var_s1 ^ 0x12, temp_v1_3 = var_s1 == 0x12, lift_out_v1 = temp_v1_3, lift_out_v0 = var_s1 ^ 0x18, temp_v0_9 = var_s1 == 0x18, lift_out_v0 = temp_v0_9, temp_v1_4 = temp_v1_3 | temp_v0_9, lift_out_v1 = temp_v1_4, (temp_v1_4 == 0))',
     'lift_out_v1 = temp_v1_2, ((temp_v1_2 == 0) || !fullent::skip_ring_walk_steps())) && (lift_out_v1 = var_s1 ^ 0x12, temp_v1_3 = var_s1 == 0x12, lift_out_v1 = temp_v1_3, lift_out_v0 = var_s1 ^ 0x18, temp_v0_9 = var_s1 == 0x18, lift_out_v0 = temp_v0_9, temp_v1_4 = temp_v1_3 | temp_v0_9, lift_out_v1 = temp_v1_4, ((temp_v1_4 == 0) || !fullent::skip_ring_walk_steps()))'),
    # (Full Continuous Entrances) set PARTNER_COUNT_ADDR = 1 on even tag-team entrants when partner slot is active
    ('            temp_v0_24 = ((temp_v1_10 ^ 1) & 1) & temp_v1_11;\n',
     '            temp_v0_24 = (((temp_v1_10 ^ 1) & 1) & temp_v1_11) | (s32) fullent::tag_partner_together(temp_v1_10);\n'),
    # (Full Continuous Entrances) configure fog, Kane ringpost fire, paired ramp paths, and zero-flash state per step
    ('        lift_call<s32>(ctx, ::func_8011B674)();\n        lift_call<s32>(ctx, ::func_801089E8)(0xFF);\n',
     '        fullent::on_step_picked(ctx, var_s1, var_s0, var_s2);\n        lift_call<s32>(ctx, ::func_8011B674)();\n        lift_call<s32>(ctx, ::func_801089E8)(0xFF);\n'),
    ('    if (var_s1 == 0x1A) {\n        var_s1 = 0x1D;\n    }\n',
     '    if (var_s1 == 0x1A) {\n        var_s1 = 0x1D;\n        fullent::on_step_picked(ctx, var_s1, -1, -1);\n    }\n'),
])
copy('func_8011D2F8', 'entrance_effect_sets_full', [
    ('            if (arg1 >= 0) {\n                sp10 = arg0;',
     '            if ((arg1 >= 0) && !arcade_arenas_own_pieces()) {   // (no No Mercy stage spotlight flares on WWE \'13 stages)\n                sp10 = arg0;'),
    ('(temp_a0 * 8) + 0x80132CC0', '(temp_a0 * 8) + ent::fx_table()'),
    ('                sp24 = -0xA28;\n', '                sp24 = 0;   // (the stage\'s own set where it stands: the close sets are placed at the stage)\n'),
])
copy('func_8010B778', 'run_entrance_step', [
    ('lift_call<s32>(ctx, ::func_8001B3E4)(temp_a0 + 0xA);', 'ent::entrances_begin(ctx, temp_a0);   // (the close scene, venue + 10, only without a stage)'),
    ('lift_call<s32>(ctx, ::func_8001B3E4)((s32) temp_a0_8);',
     'ent::entrances_end(ctx);\n        lift_call<s32>(ctx, ::func_8001B3E4)((s32) temp_a0_8);'),
    ('        lift_call<s32>(ctx, ::func_80018248)();\n        *(P<s32> )0x801056D0 = 0xFF;\n',
     '        lift_call<s32>(ctx, ::func_80018248)();\n        ent::entrances_end(ctx);   // (leaving the entrances for the match: a Royal Rumble\'s way)\n        *(P<s32> )0x801056D0 = 0xFF;\n'),
    ('    temp_ret = lift_call<s32>(ctx, ::func_8010B6F0)();\n',
     '    temp_ret = lift_call<s32>(ctx, ::func_8010B6F0)();\n    if (fullent::run_step_pre(ctx, arg0)) {\n        return;\n    }\n'),
    ('    temp_a0_9 = *(P<s32> )0x80133B80;\n',
     '    fullent::run_step_post(ctx, arg0);\n    temp_a0_9 = *(P<s32> )0x80133B80;\n'),
], CONV, 'candidates.json')
copy('func_800E6274', 'scene_actor_frame', [
    ('temp_ret_3 = lift_call<s32>(ctx, ::func_80012130)(temp_s1, (s32) M2C_FIELD(temp_s0, P<s16> , 0x2F4), (s32) M2C_FIELD(temp_s0, P<s16> , 0x2F6), (s32) (temp_s0 + 0x254), 0, (s32) M2C_FIELD(temp_s0, P<s8> , 0x301), 0, 0);',
     'temp_ret_3 = ent::pose(ctx, temp_s1, (s32) M2C_FIELD(temp_s0, P<s16> , 0x2F4), (s32) M2C_FIELD(temp_s0, P<s16> , 0x2F6), (s32) (temp_s0 + 0x254), (s32) M2C_FIELD(temp_s0, P<s8> , 0x301));'),
    ('temp_ret_5 = lift_call<s32>(ctx, ::func_80014494)(temp_s1, var_a1, var_a2);',
     'temp_ret_5 = lift_call<s32>(ctx, ::func_80014494)(temp_s1, ent::shadow_y((s32) temp_s0, var_a1), ent::shadow_y((s32) temp_s0, var_a2));'),
], CONV, 'candidates.json')
copy('func_800E5F64', 'scene_look_point', [
    ('M2C_FIELD(arg1, P<f32> , 4) = (f32) (M2C_FIELD(temp_v0, P<f32> , 0x258) + 140.0f);',
     'M2C_FIELD(arg1, P<f32> , 4) = (f32) (M2C_FIELD(temp_v0, P<f32> , 0x258) + 140.0f + ent::lift_of_place((u32) (temp_v0 + 0x254)));'),
], CONV, 'candidates.json')

callees = sorted(set(re.findall(r'::((?:func|rw)_\w+?)\)', ''.join(c[3] for c in COPIES))))


def call_helpers(all_text):
    """The helpers lift.py compiles a converted text with when it uses them (lift.py compiles(): abi.py's CPP_HELPERS for the
    calling-rule mirrors, OVERLAY_HELPER / POINTER_HELPER / TAIL_HELPER for its calls), read from their own sources -- as
    tools/lift/ringstage_native_copies.py takes them."""
    import ast
    sys.path.insert(0, HERE)
    import abi
    src = open(os.path.join(HERE, 'lift.py'), encoding='utf8').read()

    def listed(name):
        m = re.search(r'^%s = (\[.*?\n\])' % name, src, re.M | re.S)
        if not m:
            raise SystemExit('lift.py has no %s' % name)
        return ast.literal_eval(m.group(1))
    use = re.search(r"^TAIL_USE = '(.*?)'$", src, re.M).group(1)
    got = [abi.CPP_HELPERS] if 'LiftAbi' in all_text else []
    got += listed('OVERLAY_HELPER') if 'lift_lookup<' in all_text else []
    got += listed('POINTER_HELPER') if 'lift_pointer<' in all_text else []
    got += listed('TAIL_HELPER') if use in all_text else []
    return got


def helpers(all_text):
    """The helpers lift.py writes before converted texts that use them (its UNALIGNED_HELPERS / DIVISION_HELPERS, read from its
    own source, with its own tests of use), as tools/lift/arena_native_copies.py takes them."""
    src = open(os.path.join(HERE, 'lift.py'), encoding='utf8').read()
    got = []
    for name, use in (('UNALIGNED_HELPERS', 'UNALIGNED_USE'), ('DIVISION_HELPERS', 'DIVISION_USE')):
        u = re.search(r"^%s = re\.compile\(r'(.*?)'\)$" % use, src, re.M)
        h = re.search(r'^%s = r"""(.*?)"""\.split' % name, src, re.M | re.S)
        if not u or not h:
            raise SystemExit('lift.py has no %s / %s' % (name, use))
        if re.search(u.group(1), all_text):
            got += h.group(1).split('\n') + ['']
    return got


out = ['// native_entrance_copies.inc -- WRITTEN BY tools/lift/entrance_native_copies.py from tools/lift/candidates_orig.json (the',
       '// proved converted texts): our own copies of the entrances\' game functions, changed only where the script says (see it',
       '// and native_entrance.cpp). Never edit it by hand.',
       '']
out += ['extern "C" void %s(uint8_t* rdram, recomp_context* ctx);' % c for c in callees] + ['']
out += call_helpers(''.join(c[3] for c in COPIES))
out += helpers(''.join(c[3] for c in COPIES))
out += ['namespace native {', '']
for fn, name, source_name, t in COPIES:
    out += ['// %s -> native::%s (its proved text, %s)' % (fn, name, source_name), t, '']
out += ['}  // namespace native', '']
dst = os.path.join(W, 'exe', 'WWFNoMercyRecomp', 'src', 'main', 'native', 'native_entrance_copies.inc')
open(dst, 'w', newline='\n').write('\n'.join(out))
print('%d copies, %d callees -> %s' % (len(COPIES), len(callees), dst))
