"""wwe13crowd step 10 S3 (2026-12-01; notes PLAN_step11 11f): our own copies of the game functions the ring-and-stage feature
(every arena's ring and stage one fightable area: docs/WWE13.md, data/ringstage/RINGSTAGE.md) changes, made from their proved
converted texts (tools/lift/candidates_orig.json, the originals tier) and changed only where the mod's MIPS edits
(mod/gen/patches.py, until this step) changed them. What each change does is native_ringstage.cpp's (the rs:: helpers):

  - func_8012F9CC (a man's pose for the frame): the y handed to the animation driver (func_80012130) is his y plus the lift of
    the ground under him (rs::pose_lift), and the lift is taken off the y that comes back -- his y stays the game's 0 / 90;
  - func_8013140C (the replay's pose): the recorded place lifted the same way before it is used (rs::replay_lift);
  - func_801166B8 (the count-out): a man past the old door line (rs::counted) is not counted, as in the stage area;
  - func_80014494 (a man's shadow): its heights the ground he's lifted by (rs::shadow_call);
  - func_800E1E60 (the frame's men): the camera step (rs::camera_step: the ring's camera blended into the stage area's by how
    far up the ramp the men are; a Guest Referee match a computer referees framed as the match between its competitors), and
    the shadow's height the ground he's lifted by where the arena has a map (the game's own ray test everywhere else);
  - func_80110D7C (a whipped man at a wall): a door wall opens only with someone else on the stage (rs::door_open); else the
    game's own bounce (state 0x15), as at a wall;
  - func_800F6154 (the CPU's back-to-the-ring): the area as he is to see it (rs::ai_area: not the ring's with his man up the
    aisle);
  - func_80142B28, func_80141508 (a weapon in reach / picked up): the man's real height (his y plus his lift: rs::lift_of).
(func_800F03F0, the CPU's step, and func_80115000, arrival in an area, are hooked by the mod's own features -- hooks_recomp.c:
the Royal Rumble's and Survivor Series' CPU, the Rumble's match set-up -- and a native override can't share a function with a
hook: their ring-and-stage edits stay mod/gen/patches.py's, calling the exe through recomp_arcade_ringstage_ai / _ai_post and
reading the arrival spots the exe hands mod/src/arena.c.)

Writes exe/WWFNoMercyRecomp/src/main/native/native_ringstage_copies.inc (included by native_ringstage.cpp). Run it again when
the texts are proved again (a conversion night).
usage: python tools/lift/ringstage_native_copies.py <source tree>"""
import json
import os
import re
import sys

W = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
HERE = os.path.join(W, 'tools', 'lift')
ORIG = json.load(open(os.path.join(HERE, 'candidates_orig.json')))
COPIES = []     # (function, native name, the text)


def edit(fn, text, old, new):
    if text.count(old) != 1:
        raise SystemExit('%s: the text to change is there %d times, not once: %s' % (fn, text.count(old), old))
    return text.replace(old, new)


def copy(fn, name, edits):
    t = ORIG[fn]['cpp']
    if not re.match(r'(\w[\w<> *]*?) %s\(' % fn, t):
        raise SystemExit('%s: no definition at the text\'s head' % fn)
    t = t.replace(' %s(' % fn, ' %s(' % name, 1)
    for old, new in edits:
        t = edit(fn, t, old, new)
    COPIES.append((fn, name, t))


copy('func_8012F9CC', 'ringstage_pose', [
    ('    sp24 = M2C_FIELD(arg0, P<f32> , 0x100);',
     '    const f32 lift = rs::pose_lift(arg0.a);   // (ringstage: the ground under him)\n'
     '    sp24 = lift + M2C_FIELD(arg0, P<f32> , 0x100);'),
    ('    temp_f0_2 = sp24;', '    temp_f0_2 = sp24 - lift;')])
copy('func_8013140C', 'ringstage_replay_pose', [
    ('                temp_v0_26 = M2C_FIELD(temp_s1, P<u16> , 0xA);',
     '                rs::replay_lift(frame.at(0x20));   // (ringstage: the recorded place lifted the same way)\n'
     '                temp_v0_26 = M2C_FIELD(temp_s1, P<u16> , 0xA);')])
copy('func_801166B8', 'ringstage_count_out', [
    ('                            if (temp_v0_9 < 0xA) {\n                                var_s1 = 1;',
     '                            if (!rs::counted(var_v1)) {   // (ringstage: past the old door line, not counted)\n'
     '                                goto block_22;\n'
     '                            }\n'
     '                            if (temp_v0_9 < 0xA) {\n                                var_s1 = 1;')])
copy('func_80014494', 'ringstage_place_shadow', [
    ('    lift_call<s32>(ctx, ::func_80015540)(temp_s0, temp_s1, arg1, arg2);',
     '    rs::shadow_call(ctx, temp_s0, temp_s1, arg1, arg2);   // (ringstage: func_80015540 with the ground he\'s lifted by)')])
copy('func_800E1E60', 'ringstage_match_frame', [
    ('    temp_ret = lift_call<s32>(ctx, ::func_800E2344)(temp_s0);',
     '    temp_ret = rs::camera_step(ctx, temp_s0);   // (ringstage: func_800E2344, the ring\'s camera and the stage area\'s)'),
    ('            var_f0 = 0.0f;\n            if (M2C_FIELD(',
     '            var_f0 = 0.0f;\n'
     '            if (rs::on_map(var_s1)) {   // (ringstage: the ground he\'s lifted by)\n'
     '                var_f0 = rs::lift_of_slot(var_s1);\n'
     '            } else if (M2C_FIELD(')])
copy('func_80110D7C', 'ringstage_running_wall_step', [
    ('                                temp_ret_5 = lift_call<s32>(ctx, ::func_800EDCF4)(temp_s0, 0);',
     '                                if (!rs::door_open(lift_address_bits(temp_s0))) {   // (ringstage: the game\'s own bounce, as at a wall)\n'
     '                                    lift_call<s32>(ctx, ::func_800EB6D4)(temp_s0, 0x15);\n'
     '                                    return 1;\n'
     '                                }\n'
     '                                temp_ret_5 = lift_call<s32>(ctx, ::func_800EDCF4)(temp_s0, 0);')])
copy('func_800F6154', 'ringstage_ai_back_to_ring', [
    ('        if (*(P<s32> )0x80159628 < 0xA) {', '        if (rs::ai_area() < 0xA) {   // (ringstage: the area as he is to see it)')])
copy('func_80142B28', 'ringstage_weapon_pull', [
    ('(var_f2 - M2C_FIELD(temp_a0_2, P<f32> , 0x100))',
     '(var_f2 - (f32) (M2C_FIELD(temp_a0_2, P<f32> , 0x100) + rs::lift_of(lift_address_bits(temp_a0_2))))')])
copy('func_80141508', 'ringstage_thrown_object_hits', [
    ('                temp_f2 = M2C_FIELD(temp_s1, P<f32> , 0x100);',
     '                temp_f2 = M2C_FIELD(temp_s1, P<f32> , 0x100) + rs::lift_of(lift_address_bits(temp_s1));   // (ringstage: his real height)')])

callees = sorted(set(re.findall(r'::((?:func|rw)_\w+?)\)', ''.join(c[2] for c in COPIES))))


def call_helpers(all_text):
    """The helpers lift.py compiles a converted text with when it uses them (lift.py compiles(): abi.py's CPP_HELPERS for the
    calling-rule mirrors, OVERLAY_HELPER / POINTER_HELPER / TAIL_HELPER for its calls), read from their own sources -- the copies
    get exactly what the tester's texts are compiled with."""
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


out = ['// native_ringstage_copies.inc -- WRITTEN BY tools/lift/ringstage_native_copies.py from tools/lift/candidates_orig.json (the',
       '// proved converted texts of the originals): our own copies of the game functions the ring-and-stage feature changes,',
       '// changed only where the mod\'s MIPS edits changed them (see the script and native_ringstage.cpp). Never edit it by hand.',
       '']
out += ['extern "C" void %s(uint8_t* rdram, recomp_context* ctx);' % c for c in callees] + ['']
out += call_helpers(''.join(c[2] for c in COPIES))
out += helpers(''.join(c[2] for c in COPIES))
out += ['namespace native {', '']
for fn, name, t in COPIES:
    out += ['// %s -> native::%s (its original\'s proved text, candidates_orig.json)' % (fn, name), t, '']
out += ['}  // namespace native', '']
dst = os.path.join(W, 'exe', 'WWFNoMercyRecomp', 'src', 'main', 'native', 'native_ringstage_copies.inc')
open(dst, 'w', newline='\n').write('\n'.join(out))
print('%d copies, %d callees -> %s' % (len(COPIES), len(callees), dst))
