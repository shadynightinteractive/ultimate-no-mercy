"""Developer twin of src/main/wwe13/wwe13_signs.cpp (wwe13crowd step 12, 2026-12-02): WWE '13's (Wii) crowd signs as our game
makes and runs them -- the signs file the arena maker writes (byte for byte), the match's choice of the 16 sign slots
(80107560 + 80107228), a man's sign put up in the presentation (8032126C), a held sign's colour (80102BD4 + 80102B58) and the
board's points held up in the hand (801051A0's matrix). The rules and what is ours (DESIGN) are in wwe13_signs.h.

    signs.py make <main.dol> <bg.pac> <audience.pac> <stage> <signs.json> <out.w13g> [--check <the exe's .w13g>]
    signs.py choose <file.w13g> <cases.json> <out.json> [--check <the exe's .json>]
    signs.py held <file.w13g> <captures.json> <out.json> [--check <the exe's .json>]
    signs.py dolphin <mat.jsonl> <captures.json> <expected.json>   (research captures -> the held test's input and WWE '13's points)
    signs.py compare <ours.json> <expected.json>                     (held points against WWE '13's, largest difference)

The exe's side: test/wwe13_signs_test.cpp (the same arguments). exit 0: the same. Nothing of the disc is in this file."""
import json
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import crowd_fill as CF  # noqa: E402
import tpl               # noqa: E402
import yobj              # noqa: E402
import ypac              # noqa: E402

SLOTS, RECORD = 16, 4
SDA2 = 0x808F32A0


def f32(x): return struct.unpack('<f', struct.pack('<f', x))[0]
def fbits(x): return struct.unpack('<I', struct.pack('<f', x))[0]
def p32(v): return struct.pack('<I', v & 0xFFFFFFFF)
def pf(v): return struct.pack('<f', v)
def ps(s): b = s.encode('latin1'); return p32(len(b)) + b
def chunk(tag, b): return tag.encode() + p32(len(b)) + b


class Code:
    def __init__(self, dol): self.D = CF.Dol(dol); self.ok = True
    def word(self, a): return struct.unpack('>I', self.D.at(a, 4))[0]
    def imm(self, a, top):
        w = self.word(a)
        if w >> 16 != top: self.ok = False; return 0
        v = w & 0xFFFF
        return v - 0x10000 if v & 0x8000 else v
    def is_(self, a, w):
        if self.word(a) != w: self.ok = False
    def pair(self, lis, lt, addi, at): return (self.imm(lis, lt) * 0x10000 + self.imm(addi, at)) & 0xFFFFFFFF


def read_rules(dol, stage):
    c = Code(dol)
    r = {}
    r['stage_lo'] = c.imm(0x8013E7F8, 0x2C03); c.is_(0x8013E7FC, 0x41800014)
    r['stage_hi'] = c.imm(0x8013E800, 0x2C03); c.is_(0x8013E804, 0x4181000C)
    modern, attitude = c.pair(0x80107230, 0x3CA0, 0x8010723C, 0x38A5), c.pair(0x80107278, 0x3C60, 0x80107280, 0x3863)
    for a, w in ((0x80107238, 0x38000008), (0x8010727C, 0x38000008), (0x8010726C, 0x48037569), (0x80107350, 0x1C60000A), (0x80107354, 0x38030001)):
        c.is_(a, w)
    r['k_default'] = c.imm(0x801076B0, 0x3AE0)
    r['n_a'], r['k_a'] = c.imm(0x801076DC, 0x2C1E), c.imm(0x801076E4, 0x3AE0)
    r['n_b'], r['k_b'] = c.imm(0x801076EC, 0x2C1E), c.imm(0x801076F4, 0x3AE0)
    r['max_men'] = c.imm(0x8010769C, 0x2C1E)
    for a, w in ((0x80321328, 0x5464103A), (0x80321330, 0x7C802670), (0x80321340, 0x54002036)):
        c.is_(a, w)
    r['slot_mul'], r['slot_mod'] = 4, 16
    assert c.ok, "main.dol's sign code isn't WWE '13 USA's"
    r['stage_no'] = int(stage, 10)
    r['pool_at'] = attitude if r['stage_lo'] <= r['stage_no'] <= r['stage_hi'] else modern
    r['pool'] = list(struct.unpack('>16I', c.D.at(r['pool_at'], 64)))
    return r


def nested(bg, sid, want):
    """a part nested in the stage's PACH parts (the last found): wwe13_crowd::nested_part"""
    out = None
    for tag, name, off, size in ypac.epac(bg):
        if tag == 'STG' and name == sid:
            for i, raw in ypac.pach(bg[off:off + size]):
                d = ypac.maybe_unpack(raw)[0]
                if d[:4] == b'PACH':
                    for j, r2 in ypac.pach(d):
                        if j == want:
                            out = ypac.maybe_unpack(r2)[0]
    return out


def first_picture(tl):
    """the texture list's pictures: each name's first supported one (wwe13_arena take_pictures); the first by name"""
    pics = {}
    for name, t in tpl.tex_list(tl):
        if t[:4] != b'\x00\x20\xaf\x30':
            continue
        for w, h, fmt, data, ph in tpl.tpl_images(t):
            if (fmt <= 6 or fmt == 14) and name not in pics:
                pics[name] = (w, h, bytes(tpl.decode(t, w, h, fmt, data)))
            break
    return pics[sorted(pics)[0]] if pics else None


def sign_pictures(aud):
    out = {}
    for tag, name, off, size in ypac.epac(aud):
        if tag == 'AUDE' and name == 'BORD':
            for i, raw in ypac.pach(aud[off:off + size]):
                if i != 0:
                    continue
                inner = ypac.maybe_unpack(raw)[0]
                for sid, r2 in ypac.pach(inner):
                    p = first_picture(ypac.maybe_unpack(r2)[0])
                    if p:
                        out[sid] = p
    assert out, 'audience.pac has no sign pictures'
    return out


def recipe_entries(j):
    assert j.get('version') == 1
    out = []
    for group in ('superstars', 'pools'):
        for s in j[group]:
            for x in s['signs']:
                e = {'id': x['id'], 'names': 'who' in x, 'pool': group == 'pools', 'who': x.get('who', []), 'from': 0, 'to': 0}
                if e['names']:
                    e['from'], e['to'] = x['years']
                out.append(e)
    return out, j['game_years'], j['version_years']


def make(dol, bg, aud, stage, recipe):
    r = read_rules(dol, stage)
    c = Code(dol)
    bone_at = c.pair(0x801030D8, 0x3F20, 0x801030FC, 0x3899)
    board_id = (c.imm(0x80101CAC, 0x3F00) * 0x10000 + c.imm(0x80101CB4, 0x3818)) & 0xFFFFFFFF
    one_at, k_at = SDA2 + c.imm(0x80102C04, 0xC0A2), SDA2 + c.imm(0x80102C28, 0xC042)
    assert c.ok
    bn = c.D.at(bone_at, 16)
    bone = bn.split(b'\0')[0].decode('latin1')
    one, k256 = c.D.f(one_at), c.D.f(k_at)
    part = nested(bg, stage, board_id)
    meshes, _ = yobj.read(part)
    m = meshes[0]
    tris = []
    for tex, t in m.tris:
        tris.append(([v[0] for v in t], [m.uv[v[2]][0] for v in t], [m.uv[v[2]][1] for v in t]))
    entries, games, versions = recipe_entries(recipe)
    pics = sign_pictures(aud)
    pool = set(p * 10 + 1 for p in r['pool'])
    keep = [e for e in entries if e['id'] in pool or (not e['pool'] and e['names'] and e['who'])]
    for p in sorted(pool):
        if not any(e['id'] == p for e in keep):
            keep.append({'id': p, 'names': False, 'pool': True, 'who': [], 'from': 0, 'to': 0})
    head = ps(stage)
    rule = b''.join(p32(r[k]) for k in ('stage_lo', 'stage_hi', 'stage_no', 'pool_at')) + b''.join(p32(v) for v in r['pool'])
    rule += b''.join(p32(r[k]) for k in ('k_default', 'n_a', 'k_a', 'n_b', 'k_b', 'max_men', 'slot_mul', 'slot_mod'))
    bord = p32(len(m.pos)) + b''.join(pf(v) for p in m.pos for v in p) + p32(len(tris))
    for v, s, t in tris:
        bord += b''.join(p32(x) for x in v) + b''.join(pf(x) for x in s) + b''.join(pf(x) for x in t)
    year = p32(len(games)) + b''.join(ps(n) + p32(games[n]) for n in sorted(games))
    year += p32(len(versions)) + b''.join(ps(n) + p32(versions[n]) for n in sorted(versions))
    sign = p32(len(keep)); picb = p32(len(keep))
    for e in keep:
        sign += p32(e['id']) + p32((1 if e['names'] else 0) | (2 if e['pool'] else 0)) + p32(e['from']) + p32(e['to']) + p32(len(e['who']))
        sign += b''.join(ps(w) for w in e['who'])
        w, h, rgba = pics[e['id']]
        picb += p32(e['id']) + p32(w) + p32(h) + rgba
    out = b'W13G' + p32(1)
    for tag, b in (('HEAD', head), ('RULE', rule), ('BONE', ps(bone)), ('COLR', pf(one) + pf(k256)), ('BORD', bord), ('YEAR', year), ('SIGN', sign), ('PICS', picb)):
        out += chunk(tag, b)
    return out


# ---- the file, read ---------------------------------------------------------------------------------------------------
def load(b):
    assert b[:4] == b'W13G' and struct.unpack_from('<I', b, 4)[0] == 1
    ch = {}
    p = 8
    while p + 8 <= len(b):
        tag = b[p:p + 4].decode(); n = struct.unpack_from('<I', b, p + 4)[0]
        ch[tag] = b[p + 8:p + 8 + n]; p += 8 + n

    class R:
        def __init__(s, d): s.d, s.p = d, 0
        def u(s): v = struct.unpack_from('<I', s.d, s.p)[0]; s.p += 4; return v
        def f(s): v = struct.unpack_from('<f', s.d, s.p)[0]; s.p += 4; return v
        def s(s): n = s.u(); v = s.d[s.p:s.p + n].decode('latin1'); s.p += n; return v
    d = {}
    x = R(ch['RULE'])
    r = {k: x.u() for k in ('stage_lo', 'stage_hi', 'stage_no', 'pool_at')}
    r['pool'] = [x.u() for _ in range(SLOTS)]
    r.update({k: x.u() for k in ('k_default', 'n_a', 'k_a', 'n_b', 'k_b', 'max_men', 'slot_mul', 'slot_mod')})
    d['rules'] = r
    d['bone'] = R(ch['BONE']).s()
    x = R(ch['COLR']); d['one'], d['k256'] = x.f(), x.f()
    x = R(ch['BORD'])
    n = x.u(); d['points'] = [[x.f(), x.f(), x.f()] for _ in range(n)]
    n = x.u(); d['tris'] = [([x.u() for _ in range(3)], [x.f() for _ in range(3)], [x.f() for _ in range(3)]) for _ in range(n)]
    x = R(ch['YEAR'])
    d['games'] = {}; d['versions'] = {}
    for m in (d['games'], d['versions']):
        for _ in range(x.u()):
            k = x.s(); m[k] = struct.unpack('<i', struct.pack('<I', x.u()))[0]
    x = R(ch['SIGN'])
    d['entries'] = []
    for _ in range(x.u()):
        i = x.u(); fl = x.u(); a = struct.unpack('<i', p32(x.u()))[0]; b2 = struct.unpack('<i', p32(x.u()))[0]
        who = [x.s() for _ in range(x.u())]
        d['entries'].append({'id': i, 'names': bool(fl & 1), 'pool': bool(fl & 2), 'from': a, 'to': b2, 'who': who})
    x = R(ch['PICS'])
    d['npics'] = x.u()
    return d


def key_of(s):
    if s.startswith('auto:'):
        s = s[5:]
    return ''.join(ch.lower() for ch in s if ch.isascii() and ch.isalnum())


def year_of(d, m):
    if m[2] in d['versions']:
        return d['versions'][m[2]]
    return d['games'].get(m[3], 0)


def names_man(d, e, m):
    y = year_of(d, m)
    if not y or y < e['from'] or y > e['to']:
        return False
    k = key_of(m[1])
    return bool(k) and any(key_of(w) == k for w in e['who'])


class CRand:
    def __init__(self, s): self.next = s
    def __call__(self):
        self.next = (self.next * 1103515245 + 12345) & 0xFFFFFFFF
        return (self.next >> 16) & 0x7FFF


def choose(d, case):
    r = d['rules']
    cr = CRand(case['crand']); running = case['running']; table = case['table']
    men = case['men'][:r['max_men']]
    orders = []
    for _ in men:
        o = [0, 1, 2, 3]
        for _ in range(5):
            a = (cr() % 256) % 4
            b = (cr() % 256) % 4
            o[a], o[b] = o[b], o[a]
        orders.append(o)
    n = len(men)
    k = r['k_a'] if n == r['n_a'] else r['k_b'] if n == r['n_b'] else r['k_default']
    ids, records = [], []
    for i, m in enumerate(men):
        sets = []                                  # (each WWE '13 set's fitting signs; the set most of whose fit first)
        for e in d['entries']:
            if e['pool'] or not e['names'] or not names_man(d, e, m):
                continue
            if not sets or sets[-1][0] != e['id'] // 10:
                sets.append([e['id'] // 10, []])
            sets[-1][1].append(e['id'])
        sets.sort(key=lambda st: -len(st[1]))      # (stable: ties keep the recipe's order)
        rec = [i2 for st in sets for i2 in st[1]][:RECORD]
        records.append([m[0], rec])
        for j in range(min(k, RECORD)):
            at = orders[i][j]
            if at < len(rec) and rec[at] not in ids:
                ids.append(rec[at])
    pool = list(r['pool'])
    for i in range(SLOTS):
        j = table[running] & 0x0F; running = (running + 1) & 0xFF
        pool[i], pool[j] = pool[j], pool[i]
    by = {e['id']: e for e in d['entries']}
    rest = [p * 10 + 1 for p in pool if (p * 10 + 1) in by]     # (every pool sign, in any match: the owner, 2026-12-02)
    loaded = [0] * SLOTS
    for i in range(SLOTS):
        if i < len(ids):
            loaded[i] = ids[i]
        elif rest:
            loaded[i] = rest[(i - len(ids)) % len(rest)]
    shown = list(loaded)
    foc = []
    for s in case.get('focus', []):
        for slot, rec in records:
            if slot != s:
                continue
            at = (s * r['slot_mul']) % r['slot_mod']
            if 0 <= at < SLOTS:
                for i in rec:
                    if i in loaded:
                        shown[at] = i
            break
        foc.append(list(shown))
    col = [colour(d, *c) for c in case.get('colours', [])]
    return {'loaded': loaded, 'shown': list(loaded), 'records': records, 'focus': foc, 'colours': col,
            'crand': cr.next, 'running': running}


def colour(d, word, l0, l1, l2, play):
    one, k = f32(d['one']), f32(f32(play) * f32(d['k256']))
    out = []
    for c, L in enumerate((l0, l1, l2)):
        a = f32(one - f32(L))
        f = f32(one - a * k)                      # (fnmsubs: the product exact, one rounding)
        v = f32(float((word >> (8 * c)) & 0xFF) * f)
        out.append(min(255, int(v) * 2))
    return out


def held(d, cap):
    b = [f32(x) for x in cap['bone']]
    x, y, z, word = cap['member']
    a = f32(f32(float(((word >> 24) & 0x7F) << 9)) * f32(6.2831853 / 65536.0))
    c, s = f32(math.cos(a)), f32(math.sin(a))
    out = []
    for p in d['points']:
        q = [f32(f32(f32(f32(f32(p[0] * b[i]) + f32(p[1] * b[4 + i])) + f32(p[2] * b[8 + i])) + b[12 + i])) for i in range(3)]
        out.append([fbits(f32(f32(f32(q[0] * c) + f32(q[2] * s)) + f32(x))), fbits(f32(q[1] + f32(y))),
                    fbits(f32(f32(f32(-q[0] * s) + f32(q[2] * c)) + f32(z)))])
    return out


def dump(d, cases_out, path):
    top = {'cases': cases_out,
           'board': [[fbits(v) for v in p] for p in d['points']],
           'tris': [[*v, *[fbits(x) for x in s], *[fbits(x) for x in t]] for v, s, t in d['tris']],
           'bone': d['bone'], 'pictures': d['npics']}
    open(path, 'w').write(json.dumps(top, indent=1) + '\n')


def main():
    a = sys.argv[1:]
    chk = None
    if '--check' in a:
        i = a.index('--check'); chk = a[i + 1]; a = a[:i] + a[i + 2:]
    if a and a[0] == 'make' and len(a) == 7:
        rd = lambda p: open(p, 'rb').read()
        out = make(rd(a[1]), rd(a[2]), rd(a[3]), a[4], json.load(open(a[5])))
        open(a[6], 'wb').write(out)
        print('%s: %d bytes' % (a[4], len(out)))
        if chk:
            same = open(chk, 'rb').read() == out
            print('THE SAME' if same else 'DIFFERENT'); return 0 if same else 1
        return 0
    if a and a[0] in ('choose', 'held') and len(a) == 4:
        d = load(open(a[1], 'rb').read())
        cases = json.load(open(a[2]))
        res = [choose(d, c) for c in cases] if a[0] == 'choose' else [held(d, c) for c in cases]
        dump(d, res, a[3])
        print('%d cases' % len(res))
        if chk:
            same = json.load(open(chk)) == json.load(open(a[3]))
            print('THE SAME' if same else 'DIFFERENT'); return 0 if same else 1
        return 0
    if a and a[0] == 'dolphin' and len(a) == 4:
        rows = [json.loads(l) for l in open(a[1])]
        M = lambda h: list(struct.unpack('>16f', bytes.fromhex(h)))
        caps, want = [], []
        for i in range(len(rows) - 1):
            if rows[i]['pc'] == '801055bc' and rows[i + 1]['pc'] == '801055c0':
                x, y, z, w = struct.unpack('>3fI', bytes.fromhex(rows[i]['member']))
                caps.append({'bone': M(rows[i]['bone']), 'member': [x, y, z, w]})
                want.append(M(rows[i + 1]['m_out']))
        json.dump(caps, open(a[2], 'w')); json.dump(want, open(a[3], 'w'))
        print('%d captures' % len(caps)); return 0
    if a and a[0] == 'compare' and len(a) == 3:
        ours = json.load(open(a[1]))['cases']; want = json.load(open(a[2]))
        board = [[struct.unpack('<f', p32(v))[0] for v in p] for p in json.load(open(a[1]))['board']]
        worst = 0.0
        for pts, m in zip(ours, want):
            for p, q in zip(board, pts):
                w = [p[0] * m[0 + i] + p[1] * m[4 + i] + p[2] * m[8 + i] + m[12 + i] for i in range(3)]
                got = [struct.unpack('<f', p32(v))[0] for v in q]
                worst = max(worst, max(abs(got[i] - w[i]) for i in range(3)))
        print('%d captures, largest difference %.6f' % (len(ours), worst)); return 0 if worst < 0.01 else 1
    print(__doc__); return 2


if __name__ == '__main__':
    sys.exit(main())
