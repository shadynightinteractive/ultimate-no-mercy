"""wwe13 (2026-11-29): the ring's own path for an arena with its own pieces, made from the proved transformed texts of
func_8001B548 (the ring built) and func_8001C62C (made again in place) in tools/lift/candidates_bases.json: the same text,
changed only where it loads the group the arena has of its own: the barricade's ten bones from 0x80079BCC (meshes 0x54E-0x557)
take the arena's own empty records and no list of No Mercy's, and (2026-11-30, the outside at the men's true scale) so does the
floor's group (0x8007A228, its two parts 0x55B / 0x55C): the arena's own floor art reaches from the ring to its own barricade,
past No Mercy's floor (+-530), and is its set's. (wwe13crowd step 9, the ring's art) For an arena with its own ring art (its
arena.json "ring": arcade_arenas_own_ring) the mat's group (0x8007A048, one part) and the aprons' (0x8007A080, eight) take the
arena's own records and a list naming its ring pieces (own_group_piece: PIECE_RING_MAT / PIECE_RING_APRON), and each corner's three
bones (No Mercy's post, pads and straps: set_up_bone_part + set_part_picture) take own_corner_part, a list naming the corner piece
k (PIECE_RING_POST + k: WWE '13's post, pads, turnbuckle hardware) -- nothing of No Mercy's ring art loaded; without it the
text's own loads, as before. The ring's size, ropes, bones, their places and turns, the order and the flags stay the text's.
Writes the two functions into exe/WWFNoMercyRecomp/src/main/native/native_arena_build_ring.inc (included by
native_arena_build.cpp). Run it again when the texts are proved again (a conversion night).
usage: tools/lift/arena_own_ring.py <source tree>"""
import json
import re
import sys

W = sys.argv[1]
b = json.load(open(W + '/tools/lift/candidates_bases.json'))


def change(fn, name, loop_part, loop_lines, corner_lines):
    t = b[fn]['cpp']
    t = t.replace('void %s(recomp_context* ctx' % fn, 'void %s(recomp_context* ctx' % name, 1)
    # (step 9) the corners' three bones a corner (k = var_s5_2: No Mercy's post, pads, straps): the arena's corner pieces
    lines = t.split('\n')
    a, c = corner_lines
    assert 'func_8000C58C' in lines[a] and 'func_8000CA18' in lines[c] and 'var_s5_2' in t, (fn, lines[a], lines[c])
    head, args = lines[a].split('::func_8000C58C)(', 1)
    args = args.rsplit(');', 1)[0].split(', ')
    assert len(args) == 7, args
    ind = head[:len(head) - len(head.lstrip())]
    lines[a] = ind + 'if (own_ring) own_corner_part(ctx, (u32)(%s), (u32)(%s), (u32)(%s), PIECE_RING_POST + (u32)var_s5_2);' % (args[0], args[1], args[6]) + \
        chr(10) + ind + 'else ' + lines[a].lstrip()
    lines[c] = ind + 'if (!own_ring) ' + lines[c].lstrip()
    t = chr(10).join(lines)
    t = t.replace('void %s(recomp_context* ctx' % name, 'void %s(recomp_context* ctx' % name, 1)
    first = t.index('{') + 1
    t = t[:first] + chr(10) + '    const bool own_ring = arcade_arenas_own_ring(nullptr);   // (step 9: the arena has its own ring art)' + t[first:]
    n = 0
    for parts, count in (('0x8007A228', 2),):   # (the floor x2)
        pat = re.compile(r'lift_call<s32>\(ctx, ::func_80010314\)\(%s, [^;]*?, %d\)' % (parts, count))
        t, k = pat.subn('own_group(ctx, %su, %d)' % (parts, count), t)
        n += k
    # (step 9) the mat x1 and the aprons x8: the arena's own ring pieces when it has its own ring art
    for parts, count, piece in (('0x8007A048', 1, 'PIECE_RING_MAT'), ('0x8007A080', 8, 'PIECE_RING_APRON')):
        pat = re.compile(r'lift_call<s32>\(ctx, ::func_80010314\)\(%s, [^;]*?, %d\)' % (parts, count))
        t, k = pat.subn(lambda m: '(own_ring ? own_group_piece(ctx, %su, %d, %s) : %s)' % (parts, count, piece, m.group(0)), t)
        assert k >= 1, (fn, parts)
        n += k
    # the barricade's bones: set_up_bone_part (its mesh loaded) -> own_bone_part; set_part_picture (its picture loaded) -> none
    lines = t.split('\n')
    a, c = loop_lines[0] + 1, loop_lines[1] + 1                # (+1: the own_ring line)
    assert 'func_8000C58C' in lines[a] and 'func_8000CA18' in lines[c], (fn, lines[a], lines[c])
    head, args = lines[a].split('::func_8000C58C)(', 1)
    args = args.rsplit(');', 1)[0].split(', ')
    assert len(args) == 7, args
    lines[a] = re.sub(r'(\w+ = )?lift_call<s32>\(ctx, $', '', head) + 'own_bone_part(ctx, (u32)(%s), (u32)(%s), (u32)(%s));' % (args[0], args[1], args[6])
    lines[c] = re.sub(r'(\w+ = )?lift_call<s32>\(ctx, ::func_8000CA18\)\(.*\);', '/* (its picture: the arena\'s own, in its pieces) */', lines[c])
    t = '\n'.join(lines)
    t = re.sub(r'(\btemp_ret_\d+ = )own_bone_part', 'own_bone_part', t)
    # (no No Mercy overhead light flares on own-pieces arenas: skip build_arena_light_flares and clear arena_light_flares_built)
    if fn == 'func_8001B548':
        old_flare = '            lift_call<s32>(ctx, ::func_8001EB18)();'
        assert t.count(old_flare) == 1, fn
        t = t.replace(old_flare, '            *(P<s32> )0x80077EC0 = 0;   // (no No Mercy overhead light flares on own-pieces arenas)')
    return t, n


b548, n1 = change('func_8001B548', 'ring_build_own', None, (154, 157), (185, 187))
c62c, n2 = change('func_8001C62C', 'ring_rebuild_own', None, (140, 143), (165, 167))
callees = sorted(set(re.findall(r'::(func_[0-9A-F]{8})\b', b548 + c62c)))
out = ['// native_arena_build_ring.inc -- WRITTEN BY tools/lift/arena_own_ring.py from tools/lift/candidates_bases.json (the proved',
       '// transformed texts of func_8001B548 and func_8001C62C): the ring\'s own path for an arena with its own pieces (see',
       '// native_arena_build.cpp). Changed only at the loads of the groups the arena has of its own: the barricade\'s ten bones',
       '// (0x80079BCC on): own_bone_part, nothing of No Mercy\'s loaded for them; the floor\'s two parts (0x8007A228): own_group;',
       '// (step 9) with the arena\'s own ring art (own_ring), the mat\'s and the aprons\' groups (own_group_piece) and each corner\'s',
       '// three bones (own_corner_part): the arena\'s ring pieces. Everything else (the ropes\' bones, the props, the order) is the text\'s.',
       '']
out += ['extern "C" void %s(uint8_t* rdram, recomp_context* ctx);' % c for c in callees] + ['']
out += [b548, '', c62c, '']
open(W + '/exe/WWFNoMercyRecomp/src/main/native/native_arena_build_ring.inc', 'w', newline='\n').write('\n'.join(out))
print('groups changed: B548 %d, C62C %d; callees %d' % (n1, n2, len(callees)))
