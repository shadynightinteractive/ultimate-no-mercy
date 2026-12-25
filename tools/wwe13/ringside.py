"""Developer twin of src/main/wwe13/wwe13_ringside.cpp: WWE '13's (Wii) ringside 3D audience -- the front rows round the ring,
seated from the stage's "Haich" (placement) file, part 21100, as the game's own reader seats them (main.dol 80119928), then
turned to the ring's centre with their distance shade (80102F58's tail), or toward a point the match sets (80104C60). The
game's C++ must give the same members (test/wwe13_ringside_test.cpp prints them in the format below).

Nothing of the disc is in this file: the seats come from the disc's arena pack (pac/bg/bg.pac, the stage's part 21100), every
constant from the disc's own sys/main.dol (crowd_fill.K, the bowl's: the shade's and the angle's).

usage: ringside.py <bg.pac> <main.dol> <stage, or file:PATH a seat file's text> <out.txt> [--check <the exe's .txt>] [--wii <rs_dump.json>] [--turn x y z]
  out.txt: one line a member: "g i x y z word sign" (x y z the floats' hex bits), then each group's n.
  --wii: WWE '13's own groups (mgr+0xDC / +0x114 / +0x184), dumped from an emulator (research only): places, words, signs.
  --turn: before writing (and comparing), turn every member toward the point (80104C60 with the match's point, 8011A9D8).
  exit 0: the same as each file given.
"""
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import crowd_fill as cf  # noqa: E402
import ypac  # noqa: E402

MAX_GROUP = 6
DRAWN = 6
MAX_PER_ROW = 30
EMPTY_Y = -1000.0


def lines_of(t):
    """80119928's tokenizer: spaces and tabs dropped, ';' to the line's end a comment, a line kept when it has a character; the
    data's end stands for the NUL the game reads to (a last line with no line end isn't kept)."""
    out, cur, i = [], bytearray(), 0
    def line_end():
        nonlocal i, cur
        while i < len(t) and t[i] in (13, 10):
            i += 1
        if cur:
            out.append(bytes(cur))
        cur = bytearray()
    while i < len(t):
        c = t[i]; i += 1
        if c == 0:
            break
        if c in (32, 9):
            continue
        if c == 59:
            while i < len(t) and t[i] not in (13, 10):
                i += 1
            line_end(); continue
        if c in (13, 10):
            line_end(); continue
        cur.append(c)
        if len(cur) >= 0x80:
            raise ValueError('a seat file line longer than 127 characters')
    if len(out) > 0x500:
        raise ValueError('more than 1280 lines')
    return out


def is_letter(c): return 97 <= c <= 122 or 65 <= c <= 90
def row_of(c): return c - 65 if c < 97 else c - 97 + 26


def scan_number(s, p, intg):
    """sscanf's %f / %d at p: (value, new p) or None. (The files' numbers are plain decimals.)"""
    q = p
    if q < len(s) and s[q:q + 1] in (b'+', b'-'):
        q += 1
    d0 = q
    while q < len(s) and 48 <= s[q] <= 57:
        q += 1
    if not intg and q < len(s) and s[q] == 46:
        q += 1
        while q < len(s) and 48 <= s[q] <= 57:
            q += 1
    if not intg and q > d0 and q < len(s) and s[q] in (101, 69):
        r = q + 1
        if r < len(s) and s[r:r + 1] in (b'+', b'-'):
            r += 1
        if r < len(s) and 48 <= s[r] <= 57:
            while r < len(s) and 48 <= s[r] <= 57:
                r += 1
            q = r
    txt = s[p:q].decode()
    if txt in ('', '+', '-', '.', '+.', '-.'):
        return None
    return (int(txt) if intg else cf.f32(float(txt))), q


def parse(text):
    """80119928 on the seat file: groups[g] = (n, members [x, y, z, word], signs)."""
    L = lines_of(text)
    groups = [(0, [], []) for _ in range(MAX_GROUP + 1)]
    rows = [[0.0] * 4 for _ in range(52)]
    i = 0
    while i < len(L) and L[i][0] != 123:
        i += 1
    i += 1
    f = [0.0, 0.0, 0.0, 0.0]
    while i < len(L):
        s = L[i]
        if s[0] == 125:
            break
        c = s[0]; p = 1
        if p < len(s) and s[p] == 40:
            p += 1
            for k in range(4):
                r = scan_number(s, p, False)
                if r is None:
                    break
                f[k], p = r
                if k < 3:
                    if p < len(s) and s[p] == 44:
                        p += 1
                    else:
                        break
        if is_letter(c):
            rows[row_of(c)] = list(f)
        i += 1
    while i < len(L):
        s = L[i]
        if s[0] == 48:
            break
        if s[0] != 91:
            i += 1; continue
        r = scan_number(s, 1, True)
        if r is None or r[1] >= len(s) or s[r[1]] != 93:
            i += 1; continue
        g, p = r
        r = scan_number(s, p + 1, True)
        if r is None:
            i += 1; continue
        n = r[0]
        if g > MAX_GROUP or n > MAX_PER_ROW:
            i += 1; continue
        if g < 0 or n < 0:
            raise ValueError('a seat file group out of range')
        count = n * (3 if g < 6 else 2)
        members = [[0.0, 0.0, 0.0, 0] for _ in range(count)]
        signs = [0xFF] * count if g < 6 else []
        at = 0
        i += 1
        while i < len(L):
            m = L[i]
            if m[0] == 125:
                break
            if not is_letter(m[0]) or len(m) < 3 or not (48 <= m[1] <= 57) or not (48 <= m[2] <= 57) or at >= count:
                i += 1; continue
            seat = (m[1] - 48) * 10 + (m[2] - 48)
            rw = rows[row_of(m[0])]
            x = cf.f32(seat * rw[2] + rw[0])        # (fmadds: the exact product and sum, rounded once)
            z = cf.f32(seat * rw[3] + rw[1])
            if len(m) > 3 and m[3] == 40:
                if len(m) > 4 and m[4] == 98:
                    ch = lambda q: (m[q] if m[q] < 128 else m[q] - 256) if q < len(m) else 0
                    if g < 6:
                        signs[at] = ((ch(5) - 48) * 10 + ch(6) - 48) & 0xFF
                    members[at] = [x, 0.0, z, 0x3F800000]
                else:
                    members[at][1] = EMPTY_Y
            else:
                members[at] = [x, 0.0, z, 0x3F800000]
            at += 1
            i += 1
        groups[g] = (n, members, signs)
        i += 1
    return groups


def faced(k, m, p, low24):
    v = cf.facing(k, m, p)
    return ((v << 19) & 0xFF000000) | (low24 & 0x00FFFFFF)


def setup(k, groups):
    """80102F58's tail: groups 0-5's members face the ring's centre; their words the shade in each colour byte and the facing."""
    for g in range(min(DRAWN, len(groups))):
        for m in groups[g][1]:
            if m[1] == EMPTY_Y:
                continue
            v = cf.shade(k, m) & 0xFF
            m[3] = faced(k, m, (0.0, 0.0, 0.0), v | v << 8 | v << 16)


def turn(k, groups, p):
    """80104C60's turn toward the match's point: groups 0-11, the shade kept."""
    for g in range(min(12, len(groups))):
        for m in groups[g][1]:
            if m[1] != EMPTY_Y:
                m[3] = faced(k, m, p, m[3])


def seat_file(bg, sid):
    text = None
    for tag, name, off, size in ypac.epac(bg):
        if tag == 'STG' and name == sid:
            for i, raw in ypac.pach(bg[off:off + size]):
                d = ypac.maybe_unpack(raw)[0]
                if d[:4] == b'PACH':
                    for j, r2 in ypac.pach(d):
                        if j == 21100:
                            text = ypac.maybe_unpack(r2)[0]
    return text


def hexf(v): return '%08x' % struct.unpack('<I', struct.pack('<f', v))[0]


def dump(groups):
    out = []
    for g, (n, members, signs) in enumerate(groups):
        out.append('group %d n %d count %d' % (g, n, len(members)))
        for i, m in enumerate(members):
            out.append('%d %d %s %s %s %08x %d' % (g, i, hexf(m[0]), hexf(m[1]), hexf(m[2]), m[3], signs[i] if signs else 255))
    return '\n'.join(out) + '\n'


def main():
    a = sys.argv[1:]
    opts = {}
    for o, n in (('--check', 1), ('--wii', 1), ('--turn', 3)):
        if o in a:
            i = a.index(o)
            opts[o] = a[i + 1:i + 1 + n]
            del a[i:i + 1 + n]
    if len(a) != 4:
        raise SystemExit(__doc__)
    bg, dolp, sid, out = a
    text = open(sid[5:], 'rb').read() if sid.startswith('file:') else seat_file(open(bg, 'rb').read(), sid)
    if text is None:
        raise SystemExit('stage %s has no part 21100' % sid)
    k = cf.K(cf.Dol(open(dolp, 'rb').read()))
    groups = parse(text)
    setup(k, groups)
    if '--turn' in opts:
        turn(k, groups, [cf.f32(float(v)) for v in opts['--turn']])
    txt = dump(groups)
    open(out, 'w').write(txt)
    print('%s: %s members in groups %s' % (sid, sum(len(x[1]) for x in groups), [len(x[1]) for x in groups]))
    bad = 0
    if '--check' in opts:
        same = open(opts['--check'][0]).read() == txt
        print('exe %s: %s' % (opts['--check'][0], 'THE SAME' if same else 'NOT THE SAME'))
        bad |= not same
    if '--wii' in opts:
        w = json.load(open(opts['--wii'][0]))
        n = exact = 0
        diffs = []
        for e in w['groups']:
            g = e['g']
            ours = groups[g][1] if g < len(groups) else []
            if e['n'] != len(ours):
                diffs.append('group %d: %d members in WWE \'13, %d here' % (g, e['n'], len(ours)))
                continue
            for i, wm in enumerate(e.get('m', [])):
                n += 1
                o = ours[i]
                same = [cf.f32(wm[0]), cf.f32(wm[1]), cf.f32(wm[2])] == [o[0], o[1], o[2]] and int(wm[3], 16) & 0x7FFFFFFF == o[3]
                if 'signs' in e:
                    same = same and e['signs'][i] == groups[g][2][i]
                exact += same
                if not same and len(diffs) < 8:
                    diffs.append('group %d member %d: WWE \'13 %s, here %s %s' % (g, i, wm, [o[0], o[1], o[2], '%08x' % o[3]], groups[g][2][i] if groups[g][2] else ''))
        print("WWE '13's own ringside groups: %d of %d members the same (place, word but the frame's cull bit, sign)" % (exact, n))
        for d in diffs:
            print('  ' + d)
        bad |= exact != n or n == 0 or bool(diffs)
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
