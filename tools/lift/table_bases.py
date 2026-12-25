"""The relocated-table transform (table bases; approved 2026-11-29, docs/NATIVE_MIGRATION.md 5.6).

A game table that we move or enlarge is read by the game's code at its fixed address: a `lui` of the address's high half, then
offsets from it (`lw $t, lo($r)`, `addiu $d, $r, lo`, through an index added in between). The mod points such a `lui` at its own
copy (mod/gen/patches.py: `lui` + `lw` of a pointer). Natively, a converted function reads the same addresses through a BASE the
exe sets: every address literal in its converted text that comes from a listed `lui` is written

    LIFT_BASE(<base>, <default>, <literal>)   =   (u32)(lift_bases.<base> + ((u32)<literal> - (u32)<default>))

and lift_bases.<base> starts as <default>, the table's own address. With the base at its default the value is the literal
itself, so the transformed function is the converted function: proved twice (see `prove` below). The exe moves a table by
setting its base (to a copy it builds in game memory); nothing else changes in the converted code.

The spec, native_overrides.json "bases" (each entry):
  {"base": "<C++ name>", "default": "0x<the table's address, or the high half the listed luis make>",
   "reason": "<one line>", "sites": {"<function>": ["0x<address of a lui>", ...]}}

Which literals move is worked out from the function's MIPS, not guessed from the value: the values each listed `lui` reaches
(followed through the function's flow until its register is written again: memory offsets from it, addiu, an index added to it)
are the MOVED set; the values every other `lui` of the same high half reaches are the KEPT set. A function is refused when the two
meet (one literal both moved and kept: the text can't say which), when a listed address is not a `lui`, or when its converted text
has a literal in a moved base's 64 KB window that is in neither set (a value the flow didn't see: never guessed). The transform
then rewrites exactly the moved literals, and says how many.

    python tools/lift/table_bases.py plan [<function> ...]     the moved / kept sets and the literals each function's text has
    python tools/lift/table_bases.py prove <build folder>      proof 1: machine code identical with the bases fixed at their
                                                               defaults (as check-names); writes candidates_bases.json for proof 2
Proof 2 is the random-input tester on candidates_bases.json (lift.py with LIFT_BASES=1: the transformed text against the
translated original, base at its default, the same bar as every function).
"""
import json, os, re, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SPEC = os.path.join(HERE, 'native_overrides.json')
HEADER = 'lift_bases.h'
IDENT = re.compile(r'[A-Za-z_]\w*')
HEX = re.compile(r'(?<![\w.])0x([0-9A-Fa-f]{1,8})(?![\w.])')
MEMORY = re.compile(r'^\$(\w+),\s*(-?(?:0[xX])?[0-9A-Fa-f]+)\(\$(\w+)\)$')
CLOBBER = {'at', 'v0', 'v1', 'a0', 'a1', 'a2', 'a3', 't0', 't1', 't2', 't3', 't4', 't5', 't6', 't7', 't8', 't9', 'ra'}


def load(path=SPEC):
    """[entry] of the spec's "bases" (none: []). Refuses a malformed list."""
    if not os.path.exists(path):
        return []
    data = json.load(open(path, encoding='utf8'))
    out, seen = [], set()
    for e in data.get('bases', []):
        for k in ('base', 'default', 'reason'):
            if not isinstance(e.get(k), str) or not e[k].strip():
                raise SystemExit('native_overrides.json bases: an entry without "%s": %r' % (k, e))
        if not IDENT.fullmatch(e['base']) or e['base'] in seen:
            raise SystemExit('native_overrides.json bases: "%s" is not a C++ name, or is listed twice' % e['base'])
        seen.add(e['base'])
        if not re.fullmatch(r'0x[0-9A-Fa-f]{8}', e['default']) or not 0x80000000 <= int(e['default'], 16) < 0x80800000:
            raise SystemExit('native_overrides.json bases: %s: "default" is a game address 0x80000000..0x807FFFFF' % e['base'])
        sites = e.get('sites')
        if not isinstance(sites, dict) or not sites:
            raise SystemExit('native_overrides.json bases: %s: "sites" is {function: [lui address, ...]}' % e['base'])
        for fn, addrs in sites.items():
            if not isinstance(addrs, list) or not addrs or not all(isinstance(a, str) and re.fullmatch(r'0x[0-9A-Fa-f]{8}', a) for a in addrs):
                raise SystemExit('native_overrides.json bases: %s: %s: a list of instruction addresses 0x........' % (e['base'], fn))
        out.append(e)
    return out


def by_function(entries):
    """{function: [(base, default, [site addresses])]}."""
    out = {}
    for e in entries:
        for fn, addrs in e['sites'].items():
            out.setdefault(fn, []).append((e['base'], int(e['default'], 16), sorted(int(a, 16) for a in addrs)))
    return out


def _imm(text):
    return int(text, 0) if not text.startswith('-') else -int(text[1:], 0)


def reached_values(f, site):
    """The address values the `lui` at `site` reaches in f, followed through its flow (see the module's text). (high half,
    {values}, {values left in a register at a return}) -- or raises ValueError when `site` is not a lui or its value goes
    somewhere the flow can't follow. A value left at a return is what a caller may read after the call: it stays the game's
    (the converted original leaves what the translated one does), so the plan keeps it."""
    import mips
    mn, ops = f['ins'].get(site, (None, ''))
    m = re.fullmatch(r'\$(\w+),\s*(-?(?:0[xX])?[0-9A-Fa-f]+)', ops.strip()) if mn == 'lui' else None
    if not m:
        raise ValueError('0x%08X is not a lui (%s %s)' % (site, mn, ops))
    reg, hi = m.group(1), (_imm(m.group(2)) & 0xFFFF) << 16
    addrs, succ = mips.cfg(f)
    call_slot = {addrs[i + 1] for i, a in enumerate(addrs[:-1]) if f['ins'][a][0] in ('jal', 'jalr')}
    return_slot = {addrs[i + 1] for i, a in enumerate(addrs[:-1]) if f['ins'][a][0] == 'jr' and '$ra' in f['ins'][a][1]}
    exits = set()
    values = set()       # (the lui's value itself only where it is used whole: see below)
    first_offset = {}
    # (state: {register: (constant offset from the lui's value, whether an unknown index was added)})
    work = [(n, {reg: (0, False)}) for n in succ.get(site, [])]
    seen = set()
    while work:
        a, state = work.pop()
        key = (a, tuple(sorted(state.items())))
        if key in seen or not state:
            continue
        seen.add(key)
        mn, ops = f['ins'][a]
        state = dict(state)
        uses, defs = mips.uses_defs(mn, ops)
        regs = [r for r in mips.REG.findall(ops)]
        whole = lambda r: (hi + state[r][0]) & 0xFFFFFFFF      # (the value as a whole: the lui's plus the offsets added)
        kept_def = None      # (the register this instruction leaves carrying the value, if any)
        mm = MEMORY.match(ops.strip())
        if mm and mm.group(3) in state:
            # (an address made from it: the value plus the offset -- a load or store through the table)
            values.add((whole(mm.group(3)) + _imm(mm.group(2))) & 0xFFFFFFFF)
            if mn in mips.STORES and mm.group(1) in state:
                values.add(whole(mm.group(1)))       # (and the value itself stored: as a whole)
        elif mm and mn in mips.STORES and mm.group(1) in state:
            values.add(whole(mm.group(1)))           # (the value stored, through another base: as a whole)
        else:
            carried = [r for r in (regs[1:] if mn not in mips.BRANCH else regs) if r in state]
            if carried:
                if mn == 'addiu' and len(regs) == 2:
                    c, idx = state[regs[1]]
                    c += _imm(ops.split(',')[-1].strip())
                    if a in first_offset and first_offset[a] != c:
                        # (a step in a loop -- p += 4 -- reached again with another offset: a moving pointer, which the
                        #  converted text keeps in a variable; its offsets are no longer known, its first value was noted)
                        state[regs[0]] = (first_offset[a], True)
                    else:
                        first_offset[a] = c
                        if not idx:
                            values.add((hi + c) & 0xFFFFFFFF)
                        state[regs[0]] = (c, idx)
                    kept_def = regs[0]
                elif mn in ('addu', 'or') and len(regs) == 3 and regs[2] == 'zero' and carried == [regs[1]]:
                    state[regs[0]] = state[regs[1]]      # (a move)
                    kept_def = regs[0]
                elif mn in ('addu', 'add') and len(regs) == 3 and len(carried) == 1:
                    values.add(whole(carried[0]))
                    state[regs[0]] = (state[carried[0]][0], True)    # (an index added: its offsets still from the value)
                    kept_def = regs[0]
                elif mn in mips.BRANCH:
                    values.update(whole(r) for r in carried)       # (compared as a whole)
                else:
                    raise ValueError('0x%08X: the value of the lui at 0x%08X goes into %s %s' % (a, site, mn, ops))
            elif mn in ('jr', 'jalr') and any(r in state for r in regs):
                raise ValueError('0x%08X: jumps through the value of the lui at 0x%08X' % (a, site))
        for d in defs:
            if d != kept_def:
                state.pop(d, None)
        if a in return_slot:
            exits.update((hi + c) & 0xFFFFFFFF for c, idx in state.values() if not idx)
        if a in call_slot:
            for r in list(state):
                if r in CLOBBER:
                    del state[r]
        for n in succ.get(a, []):
            work.append((n, state))
    return hi, values, exits


def plan(name, f, entries_here, every_lui_of=None):
    """The transform's plan for one function: {base: (default, {moved values})}, {kept values}. Raises ValueError to refuse."""
    moved, sites, exits = {}, set(), set()
    for base, default, addrs in entries_here:
        vals = set()
        for s in addrs:
            hi, v, left = reached_values(f, s)
            vals |= v
            exits |= left | {hi}      # (the bare high half too: what the register holds between the lui and its addiu)
            sites.add(s)
        moved[base] = (default, vals)
    # (every lui whose values can land in a moved value's 64 KB windows -- the windows transform checks, v >> 16 and
    #  (v + 0x8000) >> 16 -- reaches the kept set: its high half is one of the windows or the one above)
    wins = {w & 0xFFFF for _, (_, vals) in moved.items() for v in vals for w in (v >> 16, (v + 0x8000) >> 16)}
    his = wins | {(w + 1) & 0xFFFF for w in wins}
    kept = set()
    for a, (mn, ops) in sorted(f['ins'].items()):
        if mn == 'lui' and a not in sites:
            m = re.fullmatch(r'\$(\w+),\s*(-?(?:0[xX])?[0-9A-Fa-f]+)', ops.strip())
            if m and (_imm(m.group(2)) & 0xFFFF) in his:
                try:
                    _, v, left = reached_values(f, a)
                    kept |= v | left
                except ValueError as e:
                    raise ValueError('a lui left the game\'s: %s' % e)
    # (A value both moved and kept -- reached from a listed lui and from another, or left at a return -- is refused by
    #  transform where the converted text has it as a literal: the text can't say which it is. Not here: m2c folds most such
    #  values into the offsets after them, and one that never appears as a literal changes nothing.)
    # (A value left at a return: the table's own address moves with the table -- as with the mod's lui + lw, which leaves its
    #  pointer there -- and anything else stays the game's: the bare high half of an address pair, which the converted text
    #  shows only where it mirrors the register for a caller (abi.py: lift_out_<register> = ...).)
    kept |= exits - set().union(*(vals for _, vals in moved.values()))
    owners = {}
    for base, (_, vals) in moved.items():
        for v in vals:
            if v in owners and owners[v] != base:
                raise ValueError('0x%08X is reached by two bases (%s, %s)' % (v, owners[v], base))
            owners[v] = base
    return moved, kept


def transform(cpp, moved, kept):
    """(the converted text with the moved literals through their bases, {base: how many rewritten}). Raises ValueError for a
    literal in a moved base's window that the plan doesn't place."""
    owner = {}
    for base, (default, vals) in moved.items():
        for v in vals:
            owner[v] = (base, default)
    windows = {v >> 16 for v in owner} | {(v + 0x8000) >> 16 for v in owner}
    counts = {b: 0 for b in moved}
    bad = []

    def one(m):
        v = int(m.group(1), 16)
        if v in owner and v not in kept:
            base, default = owner[v]
            counts[base] += 1
            return 'LIFT_BASE(%s, 0x%08X, 0x%08X)' % (base, default, v)
        if v not in kept and v >= 0x80000000 and ((v >> 16) in windows or ((v + 0x8000) >> 16) in windows):
            bad.append(v)
        return m.group(0)
    both = set().union(*(vals for _, vals in moved.values())) & kept if moved else set()
    found = {int(m.group(1), 16) for m in HEX.finditer(cpp)}
    if both & found:
        raise ValueError('both moved and kept, and a literal in the text: %s' % ', '.join('0x%08X' % v for v in sorted(both & found)))
    out = HEX.sub(one, cpp)
    if bad:
        raise ValueError('literals in a moved window, neither moved nor kept: %s' % ', '.join('0x%08X' % v for v in sorted(set(bad))))
    return out, counts


def header_text(entries):
    """lift_bases.h: the bases, each starting at its default (the game's own table)."""
    out = ['// lift_bases.h: the table bases of the relocated-table transform. WRITTEN BY tools/lift/table_bases.py from',
           '// tools/lift/native_overrides.json "bases": change that, not this.',
           '//',
           '// A converted function reads a listed table through LIFT_BASE: its base plus the address\'s place in the table. Each base',
           '// starts at the table\'s own address, so the converted code reads the game\'s table until the exe moves it.',
           '#pragma once',
           '#include <cstdint>',
           '']
    out += ['#ifdef LIFT_BASES_FIXED',
            '// (the proof build: every base a constant at its default -- the machine code must be the untransformed code\'s)',
            'namespace lift_bases_fixed {']
    out += ['inline constexpr uint32_t %s = 0x%08Xu;' % (e['base'], int(e['default'], 16)) for e in entries]
    out += ['}',
            '#define LIFT_BASE(base, start, address) ((uint32_t)(lift_bases_fixed::base + ((uint32_t)(address) - (uint32_t)(start))))',
            '#else',
            'struct LiftBases {']
    out += ['    uint32_t %s = 0x%08Xu;   // %s' % (e['base'], int(e['default'], 16), e['reason']) for e in entries]
    out += ['};',
            'extern LiftBases lift_bases;',
            '#define LIFT_BASE(base, start, address) ((uint32_t)(lift_bases.base + ((uint32_t)(address) - (uint32_t)(start))))',
            '#endif',
            '']
    return '\n'.join(out)


def transformed_candidates(cands, functions, entries):
    """{function: (its candidate with the transformed text and 'bases', or None), why} for every function the spec lists."""
    out = {}
    for fn, here in sorted(by_function(entries).items()):
        v = cands.get(fn)
        if not v or 'cpp' not in v:
            out[fn] = (None, 'not converted (%s)' % ((v or {}).get('why') or 'no candidate'))
            continue
        try:
            moved, kept = plan(fn, functions[fn], here)
            text, counts = transform(v['cpp'], moved, kept)
        except ValueError as e:
            out[fn] = (None, str(e))
            continue
        missing = [b for b, k in counts.items() if not k]
        if missing:
            out[fn] = (None, 'no literal of %s in its text' % ', '.join(missing))
            continue
        out[fn] = (dict(v, cpp=text, bases=counts), None)
    return out


def main():
    sys.path.insert(0, HERE)
    import to_asm
    what = sys.argv[1] if len(sys.argv) > 1 else ''
    entries = load()
    functions = to_asm.read_functions()
    cands = json.load(open(os.path.join(HERE, 'candidates_orig.json')))
    if what == 'plan':
        wanted = set(sys.argv[2:])
        for fn, here in sorted(by_function(entries).items()):
            if wanted and fn not in wanted:
                continue
            try:
                moved, kept = plan(fn, functions[fn], here)
            except ValueError as e:
                print('%s: REFUSED: %s' % (fn, e))
                continue
            for b, (d, vals) in moved.items():
                print('%s: %s moves %d values: %s' % (fn, b, len(vals), ' '.join('0x%08X' % x for x in sorted(vals))))
            print('%s: kept %d values: %s' % (fn, len(kept), ' '.join('0x%08X' % x for x in sorted(kept))))
            v = cands.get(fn, {})
            if 'cpp' in v:
                try:
                    _, counts = transform(v['cpp'], moved, kept)
                    print('%s: literals rewritten: %s' % (fn, counts))
                except ValueError as e:
                    print('%s: REFUSED: %s' % (fn, e))
        return
    if what == 'prove':
        build = sys.argv[2]
        os.makedirs(build, exist_ok=True)
        done = transformed_candidates(cands, functions, entries)
        good = {fn: v for fn, (v, why) in done.items() if v}
        for fn, (v, why) in sorted(done.items()):
            if why:
                print('%s: not transformed: %s' % (fn, why))
        if not good:
            raise SystemExit('nothing to prove')
        open(os.path.join(build, HEADER), 'w', newline='\n').write(header_text(entries))
        same, diff = identity_check(good, cands, build)
        for fn in same:
            print('%s: IDENTICAL machine code with the bases fixed at their defaults (%s)' % (fn, good[fn]['bases']))
        for fn, why in diff:
            print('%s: DIFFERENT: %s' % (fn, why))
        json.dump({fn: good[fn] for fn in same}, open(os.path.join(HERE, 'candidates_bases.json'), 'w'), indent=0)
        print('candidates_bases.json: %d transformed functions (proof 2: lift.py fuzz with LIFT_BASES=1)' % len(same))
        sys.exit(1 if diff else 0)
    raise SystemExit(__doc__)


def identity_check(good, cands, build):
    """Proof 1: each function's converted text and its transformed text, each compiled alone in the release's translation unit
    (lift.py release_text, no names), the transformed one with LIFT_BASES_FIXED: the functions' machine code must be identical,
    byte for byte. Returns ([identical], [(function, why)])."""
    import lift
    clang = lift.CLANG
    tool = os.path.join(os.path.dirname(clang), 'llvm-objcopy.exe')
    same, diff = [], []
    for fn in sorted(good):
        texts = {}
        for label, v in (('plain', cands[fn]), ('based', good[fn])):
            sub = {fn: v}
            os.environ['LIFT_SPLIT'] = '0'
            text = lift.release_text(sub, {fn: ''}, {}, {})
            if label == 'based':
                text = '#include "%s"\n' % HEADER + text
            texts[label] = text
        sections = {}
        for label, text in texts.items():
            path = os.path.join(build, '%s_%s.cpp' % (fn, label))
            open(path, 'w', newline='\n', encoding='utf8').write(text)
            obj = path[:-4] + '.o'
            command = [clang, '-std=c++20', '-O3', '-DNDEBUG', '-fwrapv', '-fno-strict-aliasing', '-ffp-contract=off',
                       '-DLIFT_BUILT_WITH_FWRAPV', '-DLIFT_BASES_FIXED', '-Wno-everything', '-c', '-o', obj, path,
                       '-I', build, '-I', os.path.join(lift.PORT, 'lib', 'N64ModernRuntime', 'N64Recomp', 'include'),
                       '-I', os.path.join(lift.PORT, 'include'), '-I', lift.GAME]
            p = subprocess.run(command, capture_output=True, text=True)
            if p.returncode != 0:
                diff.append((fn, 'does not compile (%s): %s' % (label, p.stderr[:600])))
                break
            dump = obj + '.text'
            p = subprocess.run([tool, '--dump-section', '.text=' + dump, obj], capture_output=True, text=True)
            if p.returncode != 0:
                diff.append((fn, 'objcopy: %s' % p.stderr[:300]))
                break
            sections[label] = open(dump, 'rb').read()
        else:
            if sections['plain'] == sections['based']:
                same.append(fn)
            else:
                diff.append((fn, '%d bytes against %d' % (len(sections['plain']), len(sections['based']))))
    return same, diff


if __name__ == '__main__':
    main()
