"""Native overrides (ours) of converted game functions (nativeov, 2026-11-28).

A converted function's way in is its one extern "C" entry in lifted.cpp (func_X / rw_X): converted callers reach it through
lift_call(ctx, n64::X), translated callers by its C symbol, pointer calls (lift_pointer, the state table, ...) through the
runtime's lookup of the same symbol. Converted bodies never call each other directly. So a function listed in
native_overrides.json is released with
  - its converted body unchanged, as game::orig::<name> (still compiled in the one translation unit, still the tester's
    proved text: the tester compiles candidates.json's text, not lifted.cpp), and
  - its extern "C" entry calling native::<native> with the same arguments: our C++ in exe/WWFNoMercyRecomp/src/main/native/,
    which may call game::orig::<name> to keep the game's behaviour where it wants it.
lifted_overrides.h (written here) declares both. Nothing here claims an override does what the game does: the original is
what is proved; the override is ours.

native_overrides.json:
  {"overrides": [{"function": "func_8011D848", "native": "<C++ name>", "file": "<file in src/main/native>", "reason": "...",
                  "tier": "original" or "native" (only for the originals tier, below)}],
   "release_originals": ["func_X", ...]}

The originals tier (origuse, 2026-11-29). A function the mod replaced has no converted text in lifted.cpp; its ORIGINAL is
proved apart (lift.py LIFT_ORIGINALS; with a table base, table_bases.py and LIFT_BASES). Once the mod lets go of it, it reaches
the build through src/game/lifted_origtier.inc, written by `lift.py origtier-release` from those proofs only, never by hand:
  - an override with "tier": "original": its proved original as game::orig::<name>, its entry calling native::<native>;
  - an override with "tier": "native" (wwe13 step 3, 2026-11-29): a function the mod replaced, taken over by a WHOLE
    native::<native> of ours (our own copy of its converted text, changed) -- its entry only, no game::orig; it is proved
    play-identical by lockstep parity in the game, not by the tester (its original need not be proved);
  - a name in "release_originals": its proved original as the function itself (with its listed literals through lift_bases
    where native_overrides.json "bases" lists it), its entry calling game::<name> as every converted function's does.
lifted.cpp is never regenerated for it: `apply` adds one #include line after lifted_changed.inc's, and `undo` takes it out, so
a release's text and its SHA-1 in known_releases.txt are the same with it or without. The .inc has its own known SHA-1
(known_origtier.txt, written by origtier-release): apply refuses any other text. With no functions in it, apply adds nothing.

  python tools/lift/native_overrides.py check-mod <mod folder>   the mod may not hook or patch a listed function (the loader
                                                                  would put its own copy of the ORIGINAL at the entry, past ours)
  python tools/lift/native_overrides.py check-built              the same against the mods as BUILT (lift.py patched_by_mod:
                                                                  mod.S's edited copies and every .nrm's replacements and hooks)
"""
import json, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
LIST = os.path.join(HERE, 'native_overrides.json')
HEADER = 'lifted_overrides.h'
NATIVE_DIR = 'exe/WWFNoMercyRecomp/src/main/native'
IDENT = re.compile(r'[A-Za-z_]\w*')


def load(path=LIST):
    """{function: entry} from the list (empty when there is none). Refuses a malformed list."""
    if not os.path.exists(path):
        return {}
    data = json.load(open(path, encoding='utf8'))
    out = {}
    for e in data.get('overrides', []):
        for k in ('function', 'native', 'file', 'reason'):
            if not isinstance(e.get(k), str) or not e[k].strip():
                raise SystemExit('native_overrides.json: an entry without "%s": %r' % (k, e))
        if not IDENT.fullmatch(e['native']):
            raise SystemExit('native_overrides.json: %s: "native" must be a C++ name: %r' % (e['function'], e['native']))
        if not re.fullmatch(r'[\w.-]+\.cpp', e['file']):
            raise SystemExit('native_overrides.json: %s: "file" is a .cpp file name in %s: %r' % (e['function'], NATIVE_DIR, e['file']))
        if e['function'] in out:
            raise SystemExit('native_overrides.json: %s is listed twice' % e['function'])
        if e.get('tier', 'original') not in ('original', 'native', 'changed'):
            raise SystemExit('native_overrides.json: %s: "tier" is "original", "native", "changed" or left out' % e['function'])
        if e.get('ctx') and e.get('tier') not in ('native', 'changed'):
            raise SystemExit('native_overrides.json: %s: "ctx" is only valid with "tier": "native" or "changed"' % e['function'])
        if e.get('raw') and e.get('tier') != 'native':
            raise SystemExit('native_overrides.json: %s: "raw" is only valid with "tier": "native"' % e['function'])
        out[e['function']] = e
    natives = [e['native'] for e in out.values()]
    for n in set(natives):
        if natives.count(n) > 1:
            raise SystemExit('native_overrides.json: the native name %s is given to two functions' % n)
    return out


def release_originals(path=LIST):
    """[function] the list releases from the originals tier as themselves (see the module's text)."""
    if not os.path.exists(path):
        return []
    names = json.load(open(path, encoding='utf8')).get('release_originals', [])
    if not isinstance(names, list) or not all(isinstance(n, str) and IDENT.fullmatch(n) for n in names) or len(set(names)) != len(names):
        raise SystemExit('native_overrides.json: "release_originals" is a list of function names, each once')
    clash = sorted(set(names) & set(load(path)))
    if clash:
        raise SystemExit('native_overrides.json: %s both overridden and released as itself' % ', '.join(clash))
    return names


def lifted_cpp_overrides(overrides):
    """The overrides of functions converted in lifted.cpp (not the originals tier's or lifted_changed.inc's)."""
    return {fn: e for fn, e in overrides.items() if e.get('tier') not in ('original', 'native', 'changed')}


def changed_cpp_overrides(overrides):
    """The overrides of functions converted in lifted_changed.inc (previously hooked by the mod, now native)."""
    return {fn: e for fn, e in overrides.items() if e.get('tier') == 'changed'}


def check(overrides, cands, proved, in_changed_file):
    """The listed functions must be converted, proved and released, and plain: not hooked by the mods, not a mod copy, without
    the port's additions, not in lifted_changed.inc (the mod has a hand in those)."""
    bad = []
    for name in sorted(lifted_cpp_overrides(overrides)):
        v = cands.get(name, {})
        why = ('not converted' if 'cpp' not in v else 'not proved (not in this release)' if name not in proved else
               'the mods hook it (hooks.py)' if v.get('hooks') else 'it is a copy of the mod\'s (modrep.py)' if v.get('modrep') else
               'the port\'s additions are in it (port_additions.py)' if v.get('port') else
               'the mod has a hand in it (lifted_changed.inc)' if in_changed_file(name, v) else None)
        if why:
            bad.append('%s: %s' % (name, why))
    if bad:
        raise SystemExit('native_overrides.json: refused --\n  ' + '\n  '.join(bad))


def signature(text, shown):
    """(return type, parameter list) of function `shown` from its released C++ text."""
    m = re.search(r'^(\w[\w<> *:]*?)\s+%s\((.*)\) \{$' % re.escape(shown), text, re.M)
    if not m:
        raise SystemExit('native_overrides: no definition of %s in its released text' % shown)
    ret, params = m.group(1).strip(), m.group(2)
    if 'field::' in ret or 'field::' in params:
        raise SystemExit('native_overrides: %s takes or returns a named field type (%s(%s)): not supported yet' % (shown, ret, params))
    return ret, params


def header_text(entries):
    """lifted_overrides.h. entries: [(function, entry, shown name, return type, parameters)], sorted by function."""
    out = ['// lifted_overrides.h: the native overrides (ours) of converted game functions. WRITTEN BY tools/lift/lift.py from',
           '// tools/lift/native_overrides.json (tools/lift/native_overrides.py): change that, not this.',
           '//',
           '// Each listed function\'s extern "C" entry in lifted.cpp calls native::<name> (our code, in src/main/native/), and its',
           '// converted body is game::orig::<name>, the original as converted and proved. Our code may call the original.',
           '#pragma once',
           '#include "lift_call.h"',
           '']
    if not entries:
        return '\n'.join(out + ['// (none in this release)', ''])
    out += ['namespace game { namespace orig {']
    for fn, e, shown, ret, params in entries:
        if e.get('tier') == 'native':
            continue        # (a whole native override: no converted original in the build)
        src = ORIG_FILE if e.get('tier') == 'original' else 'lifted_changed.inc' if e.get('tier') == 'changed' else 'lifted.cpp'
        out += ['// %s, the converted original (%s)' % (fn, src), '%s %s(%s);' % (ret, shown, params)]
    out += ['} }  // namespace game::orig', '', 'namespace native {']
    for fn, e, shown, ret, params in entries:
        nparams = params
        if e.get('tier') == 'changed' and e.get('ctx') and 'recomp_context*' not in params:
            nparams = ('recomp_context* ctx, ' + params) if params.strip() else 'recomp_context* ctx'
        out += ['// %s: %s/%s -- %s' % (fn, NATIVE_DIR, e['file'], e['reason']), '%s %s(%s);' % (ret, e['native'], nparams)]
    out += ['}  // namespace native', '']
    return '\n'.join(out)


COMMENT = '// Native override (ours): '
OPEN = 'namespace orig {   // (native override: the converted original, game::orig -- tools/lift/native_overrides.json)'
CLOSE = '}  // namespace orig (native override)'
ENTRY = '   // (native override: the original is game::orig::%s)'
INCLUDE = '#include "lifted_overrides.h"   // (native overrides: tools/lift/native_overrides.json)'
HEAD = "// Native overrides (ours): %d converted functions' entries run our code (src/main/native/), not the converted original"
WAY_IN = "// The way in from code that's still translated: from the N64's registers to parameters, and the result back."
ORIG_FILE = 'lifted_origtier.inc'
INCLUDE_ORIG = '#include "%s"   // (the originals tier: tools/lift/lift.py origtier-release)' % ORIG_FILE
CHANGED_INCLUDE = '#include "lifted_changed.inc"'
KNOWN_ORIG = os.path.join(HERE, 'known_origtier.txt')
ORIG_ENTRY = re.compile(r'^extern "C" void (\w+)\(uint8_t\* rdram, recomp_context\* ctx\) \{$', re.M)


def origtier_functions(orig_text):
    """The functions lifted_origtier.inc releases (its extern "C" entries)."""
    return ORIG_ENTRY.findall(orig_text or '')


def origtier_hash(orig_text):
    import hashlib
    return hashlib.sha1(orig_text.encode('utf8')).hexdigest()


def known_origtier():
    if not os.path.exists(KNOWN_ORIG):
        return set()
    return {l.split()[0] for l in open(KNOWN_ORIG, encoding='utf8') if l.strip() and not l.startswith('#')}


def read_origtier(game_dir):
    """lifted_origtier.inc's text ('' when there is none). Refuses one origtier-release did not write (its SHA-1 not in
    known_origtier.txt): a hand-changed copy is never built on."""
    path = os.path.join(game_dir, ORIG_FILE)
    if not os.path.exists(path):
        return ''
    text = open(path, encoding='utf8').read()     # (universal newlines, as release_hash reads lifted.cpp)
    if origtier_hash(text) not in known_origtier():
        raise SystemExit('native_overrides: %s (SHA-1 %s) is not one tools/lift/lift.py origtier-release wrote (%s): refused '
                         '(a hand-changed copy is never built on)' % (ORIG_FILE, origtier_hash(text), os.path.basename(KNOWN_ORIG)))
    return text


def origtier_overridden(orig_text, fn):
    """Whether lifted_origtier.inc's entry of fn calls native code (an override) rather than its own converted body."""
    m = re.search(r'^extern "C" void %s\(uint8_t\* rdram, recomp_context\* ctx\) \{\n(.*?)\n\}' % re.escape(fn), orig_text, re.M | re.S)
    return bool(m) and 'native::' in m.group(1)


def origtier_entries(orig_text, overrides):
    """[(function, entry, shown, return type, parameters)] of the originals tier's overrides in lifted_origtier.inc, for
    lifted_overrides.h. Refuses a tier override the .inc does not have, and an .inc whose overrides are not the list's."""
    have = set(origtier_functions(orig_text))
    out = []
    for fn, e in sorted(overrides.items()):
        if e.get('tier') not in ('original', 'native'):
            continue
        if fn not in have:
            raise SystemExit('native_overrides: %s ("tier": "%s") is not in %s: run lift.py origtier-release' % (fn, e['tier'], ORIG_FILE))
        if e['tier'] == 'native':
            m = re.search(r'^// whole native override: (.+?) %s\((.*)\);$' % re.escape(fn), orig_text, re.M)
            if not m:
                raise SystemExit('native_overrides: %s: %s has no signature line for it: run lift.py origtier-release' % (fn, ORIG_FILE))
            out.append((fn, e, fn, m.group(1), m.group(2)))
            continue
        ret, params = signature(orig_text, fn)
        out.append((fn, e, fn, ret, params))
    for fn in sorted(have):
        if origtier_overridden(orig_text, fn) != (overrides.get(fn, {}).get('tier') in ('original', 'native')):
            raise SystemExit('native_overrides: %s: %s and native_overrides.json disagree on its override: run lift.py '
                             'origtier-release' % (fn, ORIG_FILE))
    return out


def comment_line(fn, e):
    return COMMENT + '%s. Its extern "C" entry runs native::%s (%s/%s); this is the converted original, game::orig.' % (
        e['reason'].rstrip('.'), e['native'], NATIVE_DIR, e['file'])


def undo(text):
    """A release's text with every override this module put in taken out again (the release as lift.py wrote it)."""
    out, lines, i = [], text.split('\n'), 0
    while i < len(lines):
        l = lines[i]
        if l in (INCLUDE, INCLUDE_ORIG) and i + 1 < len(lines) and lines[i + 1] == '':
            i += 2
            continue
        if l in (OPEN, CLOSE) or l.startswith(COMMENT) or l.startswith(HEAD.split('%d')[0]):
            i += 1
            continue
        m = re.match(r'^(.*)\bnative::\w+\((.*)' + re.escape(ENTRY.split('%s')[0]) + r'(\w+)\)$', l)
        if m:
            args = m.group(2)
            if args.startswith('ctx, /*ctx*/ '):
                args = args[len('ctx, /*ctx*/ '):]
            l = m.group(1) + 'game::' + m.group(3) + '(' + args
        out.append(l)
        i += 1
    return '\n'.join(out)


def apply(text, overrides, orig_text=''):
    """(lifted.cpp's text with the overrides in, [(function, entry, shown, return type, parameters)]). The text first has any
    earlier override taken out (undo), so the result depends only on the release and the list; with no overrides it is the
    release itself. orig_text: lifted_origtier.inc's (read_origtier): with any function in it, lifted.cpp gets its #include
    after lifted_changed.inc's, and its tier overrides join the entries (for lifted_overrides.h); with none, nothing."""
    text = undo(text)
    if origtier_functions(orig_text):
        tier = origtier_entries(orig_text, overrides)
    elif any(e.get('tier') in ('original', 'native') for e in overrides.values()):
        raise SystemExit('native_overrides: an override with "tier": "original" and no lifted_origtier.inc with it: run lift.py origtier-release')
    else:
        tier = []
    overrides = lifted_cpp_overrides(overrides)
    if not overrides:
        return with_origtier(text, orig_text), tier
    lines = text.split('\n')
    entry_re = re.compile(r'extern "C" (?:__attribute__\(\(noinline\)\) )?void (\w+)\(uint8_t\* rdram, recomp_context\* ctx\) \{')
    def_re = re.compile(r'^\w[\w<> *:]*?\s+(\w+)\(.*\) \{$')
    entries_by_fn = {}
    defs_by_shown = {}
    for idx, l in enumerate(lines):
        if l.startswith('extern "C" '):
            em = entry_re.fullmatch(l)
            if em:
                entries_by_fn.setdefault(em.group(1), []).append(idx)
        elif l.endswith(') {'):
            dm = def_re.match(l)
            if dm:
                defs_by_shown.setdefault(dm.group(1), []).append(idx)
    entries = []
    insert_before = {}
    replace_at = {}
    for fn in sorted(overrides):
        e = overrides[fn]
        start = entries_by_fn.get(fn, [])
        if len(start) != 1:
            raise SystemExit('native_overrides: %s has %d entries in lifted.cpp (converted, and in lifted.cpp, not lifted_changed.inc?)' % (fn, len(start)))
        k = start[0] + 1
        while lines[k] != '}':
            m = re.search(r'\bgame::(\w+)\(', lines[k])
            if m:
                break
            k += 1
        else:
            raise SystemExit('native_overrides: %s: its entry calls no converted body' % fn)
        shown = m.group(1)
        lines[k] = lines[k][:m.start()] + 'native::%s(' % e['native'] + lines[k][m.end():] + ENTRY % shown
        defs = defs_by_shown.get(shown, [])
        if len(defs) != 1:
            raise SystemExit('native_overrides: %s (%s) has %d definitions in lifted.cpp' % (fn, shown, len(defs)))
        d = defs[0]
        ret, params = signature(lines[d], shown)
        end = d + 1
        while lines[end] != '}':
            end += 1
        insert_before[d] = [comment_line(fn, e), OPEN]
        replace_at[end] = ['}', CLOSE]
        entries.append((fn, e, shown, ret, params))
    rebuilt = []
    for idx, l in enumerate(lines):
        if idx in insert_before:
            rebuilt.extend(insert_before[idx])
        if idx in replace_at:
            rebuilt.extend(replace_at[idx])
        else:
            rebuilt.append(l)
    lines = rebuilt
    way = lines.index(WAY_IN)
    lines[way:way] = [INCLUDE, '']
    lines[1:1] = [HEAD % len(entries)]
    return with_origtier('\n'.join(lines), orig_text), entries + tier


def with_origtier(text, orig_text):
    """lifted.cpp's text with lifted_origtier.inc's #include after lifted_changed.inc's -- only when the .inc has a function."""
    if not origtier_functions(orig_text):
        return text
    lines = text.split('\n')
    at = [k for k, l in enumerate(lines) if l == CHANGED_INCLUDE]
    if len(at) != 1:
        raise SystemExit('native_overrides: lifted.cpp has %d lines %s: no place for %s' % (len(at), CHANGED_INCLUDE, ORIG_FILE))
    lines[at[0] + 1:at[0] + 1] = [INCLUDE_ORIG, '']
    return '\n'.join(lines)


def apply_changed(text, overrides):
    """lifted_changed.inc's text with tier=='changed' overrides applied (idempotent via undo)."""
    text = undo(text)
    chg = changed_cpp_overrides(overrides)
    if not chg:
        return text, []
    lines = text.split('\n')
    entries = []
    for fn in sorted(chg):
        e = chg[fn]
        start = [k for k, l in enumerate(lines) if re.fullmatch(r'extern "C" (?:__attribute__\(\(noinline\)\) )?void %s\(uint8_t\* rdram, recomp_context\* ctx\) \{' % re.escape(fn), l)]
        if len(start) != 1:
            raise SystemExit('native_overrides: %s has %d entries in lifted_changed.inc' % (fn, len(start)))
        k = start[0] + 1
        while lines[k] != '}':
            m = re.search(r'\bgame::(\w+)\(', lines[k])
            if m:
                break
            k += 1
        else:
            raise SystemExit('native_overrides: %s: its entry in lifted_changed.inc calls no converted body' % fn)
        shown = m.group(1)
        defs = [j for j, l in enumerate(lines) if re.match(r'^\w[\w<> *:]*?\s+%s\(.*\) \{$' % re.escape(shown), l)]
        if len(defs) != 1:
            raise SystemExit('native_overrides: %s (%s) has %d definitions in lifted_changed.inc' % (fn, shown, len(defs)))
        d = defs[0]
        ret, params = signature(lines[d], shown)
        ctx_prefix = 'ctx, /*ctx*/ ' if (e.get('ctx') and 'recomp_context*' not in params) else ''
        lines[k] = lines[k][:m.start()] + 'native::%s(%s' % (e['native'], ctx_prefix) + lines[k][m.end():] + ENTRY % shown
        end = d + 1
        while lines[end] != '}':
            end += 1
        lines[end:end + 1] = ['}', CLOSE]
        lines[d:d] = [comment_line(fn, e), OPEN]
        entries.append((fn, e, shown, ret, params))
    return '\n'.join(lines), entries


def apply_texts(texts, overrides, game_dir=None):
    """release_texts' {file: text} with the overrides in lifted.cpp; refuses one whose function is in lifted_changed.inc.
    The committed lifted_origtier.inc (game_dir's; read_origtier) goes in as `apply` puts it."""
    orig_text = read_origtier(game_dir or GAME_DIR)
    for fn in list(lifted_cpp_overrides(overrides)) + origtier_functions(orig_text):
        for other, t in texts.items():
            if other != 'lifted.cpp' and re.search(r'^extern "C" (?:__attribute__\(\(noinline\)\) )?void %s\(' % re.escape(fn), t, re.M):
                raise SystemExit('native_overrides: %s is in %s (the mod has a hand in it): refused' % (fn, other))
    text, entries = apply(texts['lifted.cpp'], overrides, orig_text)
    out = dict(texts, **{'lifted.cpp': text})
    if 'lifted_changed.inc' in out and changed_cpp_overrides(overrides):
        chg_new, chg_entries = apply_changed(out['lifted_changed.inc'], overrides)
        out['lifted_changed.inc'] = chg_new
        entries = entries + chg_entries
    return out, entries


KNOWN = os.path.join(HERE, 'known_releases.txt')


def release_hash(text):
    """The SHA-1 of a lifted.cpp release without overrides (undo first): what known_releases.txt lists."""
    import hashlib
    return hashlib.sha1(undo(text).encode('utf8')).hexdigest()


def known_releases():
    if not os.path.exists(KNOWN):
        return set()
    return {l.split()[0] for l in open(KNOWN, encoding='utf8') if l.strip() and not l.startswith('#')}


def note_release(base_text):
    """lift.py release: the release it wrote (without overrides) is a known one, which `apply` may take."""
    h = release_hash(base_text)
    if h not in known_releases():
        import datetime
        with open(KNOWN, 'a', newline='\n', encoding='utf8') as f:
            f.write('%s  lift.py release %s\n' % (h, datetime.date.today().isoformat()))


def write(game_dir, entries):
    open(os.path.join(game_dir, HEADER), 'w', newline='\n', encoding='utf8').write(header_text(entries))
    for fn, e, shown, ret, params in entries:
        print('native override (ours): %s -> native::%s (%s/%s): %s' % (fn, e['native'], NATIVE_DIR, e['file'], e['reason']))
    print('native overrides (ours): %d' % len(entries))


def listed_functions(game_dir=None):
    """Every function the port takes over from the mod's reach: the overrides, the names released from the originals tier, and
    the functions lifted_origtier.inc has (whatever the list says)."""
    path = os.path.join(game_dir or GAME_DIR, ORIG_FILE)
    inc = origtier_functions(open(path, encoding='utf8').read()) if os.path.exists(path) else []
    return sorted(set(load()) | set(release_originals()) | set(inc))


def check_built(listed=None):
    """Lines naming each listed function the mods AS BUILT replace or hook: lift.py patched_by_mod -- the mod's C
    (RECOMP_PATCH / RECOMP_HOOK), its edited MIPS copies (mod/build/patches/mod.S) and every .nrm the game loads (its
    replacements and hooks, from the .nrm's own symbol file). The sources' check (check-mod) cannot see the generated copies."""
    sys.path.insert(0, HERE)
    import lift
    listed = listed_functions() if listed is None else listed
    patched = lift.patched_by_mod()
    return ['%s: the mods as built %s it, and the port takes it over (tools/lift/native_overrides.json, %s)' % (
        fn, 'replace' if fn in lift.REPLACED_BY_MOD else 'hook', ORIG_FILE) for fn in listed if fn in patched]


def check_mod(mod_dir, overrides=None):
    """Lines naming each hook or patch the mod's C has on a listed function (none: fine)."""
    overrides = {fn: {} for fn in listed_functions()} if overrides is None else overrides
    found = []
    for sub in ('recomp', 'src'):
        d = os.path.join(mod_dir, sub)
        for f in sorted(os.listdir(d)) if os.path.isdir(d) else []:
            if not f.endswith(('.c', '.h')):
                continue
            text = open(os.path.join(d, f), encoding='utf8', errors='replace').read()
            for fn in overrides:
                for m in re.finditer(r'RECOMP_HOOK(?:_RETURN)?\(\s*"%s"\s*\)|RECOMP_PATCH\b[^;{]*\b%s\s*\(' % (fn, fn), text):
                    found.append('%s/%s line %d: %s on %s, a native override (tools/lift/native_overrides.json)' % (
                        sub, f, text.count('\n', 0, m.start()) + 1, m.group(0).split('(')[0], fn))
    return found


GAME_DIR = os.path.join(HERE, '..', '..', 'exe', 'WWFNoMercyRecomp', 'src', 'game')

if __name__ == '__main__':
    if len(sys.argv) == 2 and sys.argv[1] == 'apply':
        # (between releases: the list applied to the committed lifted.cpp, which is the release with any earlier list in it.
        #  lift.py release applies the same, so the next release has them as well. Not candidates.json's checks: lift.py's.)
        path = os.path.join(GAME_DIR, 'lifted.cpp')
        text = open(path, encoding='utf8').read()
        # (only on a release lift.py wrote: its text without overrides must be a known release -- never on a file changed by hand)
        if release_hash(text) not in known_releases():
            raise SystemExit('native_overrides.py apply: lifted.cpp (without its overrides, SHA-1 %s) is not a release in %s: '
                             'refused (a hand-changed lifted.cpp is never built on)' % (release_hash(text), os.path.basename(KNOWN)))
        overrides = load()
        cands = json.load(open(os.path.join(HERE, 'candidates.json'))) if overrides else {}
        released = set(re.findall(r'^extern "C" (?:__attribute__\(\(noinline\)\) )?void (\w+)\(uint8_t\* rdram, recomp_context\* ctx\) \{', text, re.M))
        check(overrides, cands, released, lambda n, v: False)    # (lifted_changed.inc's: apply_texts / apply refuse those)
        # (the originals tier's file, as origtier-release wrote it, and none of its functions converted in lifted.cpp already)
        orig_text = read_origtier(GAME_DIR)
        twice = sorted(set(origtier_functions(orig_text)) & released)
        if twice:
            raise SystemExit('native_overrides.py apply: %s converted in lifted.cpp and in %s: refused' % (', '.join(twice), ORIG_FILE))
        new, entries = apply(text, overrides, orig_text)
        if new != text:
            open(path, 'w', newline='\n', encoding='utf8').write(new)
        chg_path = os.path.join(GAME_DIR, 'lifted_changed.inc')
        if os.path.exists(chg_path):
            chg_text = open(chg_path, encoding='utf8').read()
            chg_new, chg_entries = apply_changed(chg_text, overrides)
            if chg_new != chg_text:
                open(chg_path, 'w', newline='\n', encoding='utf8').write(chg_new)
                print('lifted_changed.inc rewritten')
            entries = entries + chg_entries
        write(GAME_DIR, entries)
        print('lifted.cpp %s' % ('rewritten' if new != text else 'unchanged'))
        sys.exit(0)
    if len(sys.argv) == 3 and sys.argv[1] == 'check-mod':
        bad = check_mod(sys.argv[2])
        for line in bad:
            print('REFUSED ' + line)
        print('%d functions taken over natively; the mod hooks or patches none of them' % len(listed_functions()) if not bad else
              'the mod may not hook or patch a function the port overrides natively')
        sys.exit(1 if bad else 0)
    if len(sys.argv) == 2 and sys.argv[1] == 'check-built':
        bad = check_built()
        for line in bad:
            print('REFUSED ' + line)
        print('%d functions taken over natively; the mods as built hook or replace none of them' % len(listed_functions())
              if not bad else 'the mods as built may not hook or replace a function the port takes over')
        sys.exit(1 if bad else 0)
    raise SystemExit(__doc__)
