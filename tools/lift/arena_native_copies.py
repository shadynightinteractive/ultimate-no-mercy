"""wwe13crowd step 10 (2026-12-01; PLAN_step11 11a-11d): our own copies of the arena functions the mod's MIPS edits changed
(mod/gen/patches.py), made from their proved converted texts -- tools/lift/candidates_bases.json (the relocated-table transform's
proved texts) or tools/lift/candidates_orig.json (the originals tier) -- changed only where the mod's edit changed them:

  - func_80021980, 8001F2D8, 8001FFA8, 80020B58: the relocated-table transform refuses them (m2c folds the bare `lui 0x8005`
    of both a moved and a kept table into one literal, 0x80050000, with the field offset after it). Here each literal of the
    text is placed by the address it reads -- the literal plus the field offset that follows it -- against the transform's own
    plan from the MIPS (table_bases.plan: the values the listed luis reach are the moved set, every other lui's the kept set; the
    two never meet as addresses in these four). A moved one reads through its base (LIFT_BASE), a kept one stays the game's. A
    literal whose address can't be read from the text, or that is in neither set, stops the script. Every placement is listed
    in the copy's head.
  - func_8001E488: the table's text through the arena_table base (proved), and the game's own test for "no announce table" (the
    rules bit 0x100000 / the cage) also true for an arena without one -- what the mod's edit or-ed into it. Its two siblings, the
    table's set-up (func_8001DB4C) and its every frame (func_8001DF38), the same way (wwe13crowd step 10 S5: JR and King are the
    exe's now, native_announce.cpp, which runs these copies and then the announcers' own work -- the mod hooked their returns).
  - func_8001DA24: the stage set freed -- the arena's parts array and the count built (the set is larger than the game's array).
  - func_8000A470, 8011D2F8, 80116194, 8011649C: the game's tables by the venue byte (the nameplate font, the entrance effect
    sets, the VS screen's pieces and values) read from the arena's own table.

Writes exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.inc (included by native_arena_copies.cpp, which says where each
value comes from). Run it again when the texts are proved again (a conversion night).
usage: python tools/lift/arena_native_copies.py <source tree>"""
import json
import os
import re
import sys

W = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
HERE = os.path.join(W, 'tools', 'lift')
sys.path.insert(0, HERE)
import table_bases   # noqa: E402
import to_asm        # noqa: E402

BASES = json.load(open(os.path.join(HERE, 'candidates_bases.json')))
ORIG = json.load(open(os.path.join(HERE, 'candidates_orig.json')))
HEX = re.compile(r'(?<![\w.])0x([0-9A-Fa-f]{1,8})(?![\w.])')
FIELD_AFTER = re.compile(r'\), P<[^;]*?> , (-?(?:0x[0-9A-Fa-f]+|\d+))\)')


def split(fn, text):
    """The literals of the arena data (0x8005xxxx) in `text` placed by the transform's plan: (new text, [(line, literal,
    address read, 'moved' | 'kept')], {base: count})."""
    here = table_bases.by_function(table_bases.load())[fn]
    functions = to_asm.read_functions()
    moved, kept = table_bases.plan(fn, functions[fn], here)
    owner = {}
    for base, (default, vals) in moved.items():
        for v in vals:
            owner[v] = (base, default)
    placed, counts, bad = [], {b: 0 for b in moved}, []
    out, at = [], 0
    for m in HEX.finditer(text):
        v = int(m.group(1), 16)
        if v >> 16 != 0x8005:
            continue
        addr = v
        if v == 0x80050000:                 # (the folded high half: the address is it plus the field offset after it)
            f = FIELD_AFTER.match(text, m.end())
            if not f:
                bad.append('line %d: 0x80050000 with no field offset after it' % (text.count('\n', 0, m.start()) + 1))
                continue
            addr = (v + int(f.group(1), 0)) & 0xFFFFFFFF
        line = text.count('\n', 0, m.start()) + 1
        if addr in owner and addr not in kept:
            base, default = owner[addr]
            out.append(text[at:m.start()] + 'LIFT_BASE(%s, 0x%08X, 0x%08X)' % (base, default, v))
            at = m.end()
            counts[base] += 1
            placed.append((line, v, addr, 'moved'))
        elif addr in kept and addr not in owner:
            placed.append((line, v, addr, 'kept'))
        else:
            bad.append('line %d: 0x%08X reads 0x%08X, %s' % (line, v, addr, 'in both sets' if addr in kept else 'in neither set'))
    if bad:
        raise SystemExit('%s: refused --\n  %s' % (fn, '\n  '.join(bad)))
    out.append(text[at:])
    return ''.join(out), placed, counts


def edit(fn, text, old, new):
    if text.count(old) != 1:
        raise SystemExit('%s: the text to change is there %d times, not once: %s' % (fn, text.count(old), old))
    return text.replace(old, new)


RULES = '(*(P<s32> )0x800A9950 & 0x100000)'
COPIES = []     # (function, its text's source, native name, the head's lines, the text)


def copy(fn, source, name, prologue, change=None):
    v = (BASES if source == 'bases' else ORIG)[fn]
    t = v['cpp']
    m = re.match(r'(\w[\w<> *]*?) %s\(' % fn, t)
    if not m:
        raise SystemExit('%s: no definition at the text\'s head' % fn)
    t = t.replace(' %s(' % fn, ' %s(' % name, 1)
    head = []
    if change:
        t, head = change(t)
    first = t.index('{') + 1
    t = t[:first] + ''.join('\n    ' + p for p in prologue) + t[first:]
    COPIES.append((fn, source, name, head, t))


def split_change(fn):
    def change(t):
        t, placed, counts = split(fn, t)
        head = ['the arena data\'s literals placed (line of the converted text, literal, address read, where): %s' %
                ', '.join('%s %d' % kv for kv in sorted(counts.items()))]
        head += ['  %4d  0x%08X  0x%08X  %s' % p for p in placed]
        return t, head
    return change


copy('func_80021980', 'orig', 'ring_side_rope_points', ['lists_base();'], split_change('func_80021980'))
copy('func_8001F2D8', 'orig', 'close_scene_build', ['close_base();'], split_change('func_8001F2D8'))
copy('func_8001FFA8', 'orig', 'close_scene_frame', ['close_base();'], split_change('func_8001FFA8'))
copy('func_80020B58', 'orig', 'close_scene_rebuild', ['close_base();'], split_change('func_80020B58'))
copy('func_8001E488', 'bases', 'table_again', ['table_base();'],
     lambda t: (edit('func_8001E488', t, 'if (%s || ' % RULES, 'if (%s || arena_no_table() || ' % RULES), []))


def da24(t):
    t = edit('func_8001DA24', t, 'temp_a2 = M2C_FIELD(((*(P<s16> )0x8007D798 * 2) + 0x80050000), P<s16> , 0x84C);',
             'temp_a2 = (s32)arena_set_built();   // (the count built: the arena\'s set is larger than the game\'s array)')
    t = edit('func_8001DA24', t, '::func_800105B4)(0x8007B8A0, ', '::func_800105B4)((s32)arena_set_parts(), ')
    return t, []


copy('func_8001DB4C', 'bases', 'table_setup_game', ['table_base();'],
     lambda t: (edit('func_8001DB4C', t, 'if (%s || ' % RULES, 'if (%s || arena_no_table() || ' % RULES), []))
copy('func_8001DF38', 'bases', 'table_frame_game', ['table_base();'],
     lambda t: (edit('func_8001DF38', t, 'if (!%s && ' % RULES, 'if (!%s && !arena_no_table() && ' % RULES), []))
copy('func_8001DA24', 'orig', 'stage_set_free', [], da24)
copy('func_8000A470', 'orig', 'nameplate_font', [],
     lambda t: (edit('func_8000A470', t, '* 2) + 0x80040000), P<u16> , 0x5980)', '* 2) + arena_table_of(T_FONT)), P<u16> , 0)'), []))
def d2f8(t):
    t = edit('func_8011D2F8', t, '            if (arg1 >= 0) {\n                sp10 = arg0;',
             '            if ((arg1 >= 0) && !arcade_arenas_own_pieces()) {   // (no No Mercy stage spotlight flares on WWE \'13 stages)\n                sp10 = arg0;')
    t = edit('func_8011D2F8', t, '(temp_a0 * 8) + 0x80132CC0', '(temp_a0 * 8) + arena_table_of(T_FX)')
    return t, []


copy('func_8011D2F8', 'orig', 'entrance_effect_sets', [], d2f8)
copy('func_80116194', 'orig', 'vs_screen_pieces', [],
     lambda t: (edit('func_80116194', t, '((temp_a0 * 4) + 0x80150000), P<P<s16>> , -0x6804)',
                     '((temp_a0 * 4) + arena_table_of(T_VS_PIECES)), P<P<s16>> , 0)'), []))


def vs(t):
    t = edit('func_8011649C', t, 'var_a0 = 0x80149E80;', 'var_a0 = (s32)arena_table_of(T_VS_B);')
    t = edit('func_8011649C', t, 'var_a0 = 0x80149D68;', 'var_a0 = (s32)arena_table_of(T_VS_A);')
    return t, []


copy('func_8011649C', 'orig', 'vs_screen_card', [], vs)

callees = sorted(set(re.findall(r'::(func_[0-9A-F]{8}(?:_ovl_\w+)?)\b', ''.join(c[4] for c in COPIES))))
out = ['// native_arena_copies.inc -- WRITTEN BY tools/lift/arena_native_copies.py from tools/lift/candidates_bases.json and',
       '// candidates_orig.json (the proved converted texts): our own copies of the arena functions the mod\'s MIPS edits changed,',
       '// changed only where those edits changed them (see the script and native_arena_copies.cpp). Never edit it by hand.',
       '']
out += ['extern "C" void %s(uint8_t* rdram, recomp_context* ctx);' % c for c in callees] + ['']


def helpers(all_text):
    """The helpers lift.py writes before converted texts that use them (its UNALIGNED_HELPERS / DIVISION_HELPERS, read from its
    own source, with its own tests of use): the copies get exactly what a release gives their texts."""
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


out += helpers(''.join(c[4] for c in COPIES))
out += ['namespace native {', '']
for fn, source, name, head, t in COPIES:
    out += ['// %s -> native::%s (its %s text)' % (fn, name, 'transformed (candidates_bases.json)' if source == 'bases' else
                                                   'original (candidates_orig.json)')]
    out += ['// ' + h for h in head]
    out += [t, '']
out += ['}  // namespace native', '']
dst = os.path.join(W, 'exe', 'WWFNoMercyRecomp', 'src', 'main', 'native', 'native_arena_copies.inc')
open(dst, 'w', newline='\n').write('\n'.join(out))
print('%d copies, %d callees -> %s' % (len(COPIES), len(callees), dst))
for fn, source, name, head, t in COPIES:
    if head:
        print('  %s: %s' % (fn, head[0]))
