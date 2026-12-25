"""Developer twin of src/main/wwe13/wwe13_stands.cpp (wwe13crowd step 4): WWE '13's (Wii) bowl crowd as our game runs it in a
match -- the stands built (the seat fill from the two running counters, split, shuffled; the chooser started from the running
counter), then each update the bodies' motion blocks, the chooser's walk and update (its motion sets played from frame 0), the
pose (skinned as WWE '13 skins), and 80104C60's facing with the camera's place. Made of the proved twins: crowd_fill.py,
excite.py, motion.py, body.py -- nothing new but the order they run in (the C++'s) and the facing (crowd_fill.face) -- and the
cards' colour: each seat's shade x the tint from the stage's own light (light_tint below; wwe13_stands.cpp read_light).

    stands.py <main.dol> <bg.pac> <m2.pac> <audience.pac> <stage> <scale> <updates> <out.json> [--match <match.json>]
              [--check <the exe's .json>]

(step 5) --match: the match's events (wwe13_stands_test's match.json), made into WWE '13's calls by cheer.py and applied after
each update's chooser, as the C++ does.

The exe's JSON: test/wwe13_stands_test.cpp (the same disc files, the same eight camera places). exit 0: the same.
Nothing of the disc is in this file."""
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import body as B         # noqa: E402
import crowd_fill as CF  # noqa: E402
import cheer as CH       # noqa: E402
import excite as EX      # noqa: E402
import motion as M       # noqa: E402
import ringside as RS    # noqa: E402
import ypac              # noqa: E402

EYES = [(900, -300, 0), (636, -250, 990), (0, -320, 1400), (-636, -280, 990),
        (-900, -300, 0), (-636, -200, -990), (0, -350, -1400), (636, -300, -990)]


def f32(x): return struct.unpack('<f', struct.pack('<f', x))[0]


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


def top_part(bg, sid, want):
    """a part of the stage's PACH itself (the first found): wwe13_stands.cpp top_part"""
    for tag, name, off, size in ypac.epac(bg):
        if tag == 'STG' and name == sid:
            for i, raw in ypac.pach(bg[off:off + size]):
                if i == want:
                    return ypac.maybe_unpack(raw)[0]
    return None


def light_tint(dol, bg, sid):
    """the cards' tint in play, r g b (80104304, 80104360-8010438C): full - (1 - the light block's slot 7) x 0x808E5AB8 in play,
    cut to an integer; slot 7 is the stage's light model (part 30000) light motion named 44496 + 7 (80741254), its colour track
    (kind 1, id 0x72F8C451) standing (every key's value 0). The slot and the name's numbers are read from main.dol's code as the
    C++ reads them. Returns (slot, node, rgb, tint)."""
    D = CF.Dol(dol)
    be = lambda b, o: struct.unpack_from('>I', b, o)[0]
    w = be(D.at(0x8010434C, 4), 0)
    assert w >> 16 == 0xC047, 'the card tint is not lfs f2, d(r7)'
    d = struct.unpack('>h', struct.pack('>H', w & 0xFFFF))[0]
    slot = 4 + (d - 0x80) // 0x10
    a, b = be(D.at(0x80741284, 4), 0), be(D.at(0x8074128C, 4), 0)
    assert a >> 16 == 0x3FBE and b >> 16 == 0x3BBD
    sx = lambda v: struct.unpack('>h', struct.pack('>H', v & 0xFFFF))[0]
    node = slot + (sx(a) << 16) + sx(b)
    play, full = D.f(0x808EC7F4), D.f(0x808EC81C)
    m = top_part(bg, sid, 30000)
    dr, mot = be(m, 8), be(m, 12)
    n = struct.unpack_from('>H', m, dr + 2)[0]
    for i in range(n):
        nd = dr + 0x28 * (1 + i)
        if m[nd + 4:nd + 0x24].split(b'\0')[0].decode('latin1') != str(node):
            continue
        y = mot + be(m, dr + 0x28 * (n + 1) + 0x28 * i + 0x24)
        assert m[y:y + 4] == b'YANM'
        t = y + 0x10
        for _ in range(struct.unpack_from('>H', m, y + 10)[0]):
            size = be(m, t) & 0xFFFFFF
            if be(m, t + 4) == 0x72F8C451 and m[t] == 1 and size == 0x20:
                keys, count = y + 8 + be(m, t + 8), be(m, t + 12)
                assert all(be(m, keys + 8 * q) == 0 for q in range(count)), 'the light changes its colour: not ported'
                rgb = struct.unpack_from('>3f', m, t + 0x14)
                tint = [int(CF.fma32(-f32(1.0 - c), CF.force25(play), full)) for c in rgb]
                return slot, node, rgb, tint
            t += size
    raise SystemExit('stage %s has no colour for its light %d' % (sid, node))


def card_colour(tint, word):
    """80104304: the shade x the tint >> 8, each channel; 80102B58 doubles it, at most 255"""
    return [min(255, ((((word & 0xFF) * t) >> 8) & 0xFF) * 2) for t in tint]


def ringside_colour(tint, word):
    """80104950 (the ringside draw): each channel the word's own byte (r: bits 0-7, g: 8-15, b: 16-23) x the tint >> 8,
    doubled (80102B58), at most 255"""
    return [min(255, (((((word >> (8 * c)) & 0xFF) * t) >> 8) & 0xFF) * 2) for c, t in enumerate(tint)]


class Stands:
    jitter = 0               # WWE '13's 0x808EAE81 (the fill's jitter index)
    running = 0              # WWE '13's 0x808EAE80 (80017F88's: the shuffle and the chooser's seed)

    def __init__(self, dol, bg, m2, aud, sid, scale, far_rows=b''):
        self.dol = dol
        self.k = CF.K(CF.Dol(dol))
        text = CF.stand_quads(bg, sid, 0)
        if far_rows:                                   # (step 7.2: the far crowd's quads after the stage's own, a line between)
            text = text + b'\n' + far_rows
        self.rows = CF.quad_rows(text)
        self.bodies = [B.read(nested(bg, sid, 20000 + i)) for i in range(6)]
        self.T = M.play_tables(dol)
        self.fmt = M.audience_format(dol)
        bank = M.bank_from_pac(m2)
        ents, data_at = M.read_bank(bank)
        self.mot = {}
        for e in ents:
            m = M.decode(bank, data_at, e, self.fmt)
            self.mot[(m['id'], m['sub'], m['a'])] = m
        self.blocks = EX.bank_blocks(m2)
        self.ctrl = EX.ctrl_chunk0(aud)
        self.scale = f32(scale)
        self.light = light_tint(dol, bg, sid)
        seats = RS.seat_file(bg, sid)                  # (the ringside fans: the stage's part 21100, read by 80119928's port)
        self.ring0 = RS.parse(seats) if seats is not None else []
        self.live = False

    def apply_sets(self, n0):
        for s in self.X.sets[n0:]:
            i, mid, sub = s[1], s[2], s[3]
            if mid:
                self.P[i].play(self.mot.get((mid, sub, 0)), 0.0)

    def built(self):
        members, sections, jc = CF.fill(self.k, self.rows, 0, Stands.jitter)
        g = CF.split(self.k, members)
        Stands.running = CF.shuffle(self.k, g, Stands.running)
        Stands.jitter = jc
        self.g = [list(x) for x in g]
        self.cursor = 0
        self.ring = [(n, [list(m) for m in ms], list(sg)) for n, ms, sg in self.ring0]     # (seated again, 80102F58's turn)
        RS.setup(self.k, self.ring)
        self.P = [M.Player(self.T, self.fmt['types'], b['bones']) for b in self.bodies]
        self.X = EX.Excite(self.blocks, self.ctrl, self.dol)
        smask = 0
        for g in range(min(6, len(self.ring))):
            if any(s != 255 for s in self.ring[g][2]):
                smask |= 1 << g
        self.X.sign_mask = smask
        self.X.min_sign_groups = 3 if smask else 0
        n0 = len(self.X.sets)
        Stands.running = self.X.start(Stands.running, CH.NEUTRAL_STAR, CH.NEUTRAL_STAR) & 0xFF
        self.C = CH.Cheer()
        self.apply_sets(n0)
        self.live = True
        self.pose()

    def update(self):
        for p in self.P:
            p.update()
        self.X.bodies()
        n0 = len(self.X.sets)
        self.X.update()
        for op, a, b, c in self.C.due():          # (step 5: the match's calls due, after the chooser's update)
            if op == CH.REACTION: self.X.reaction(a, b, c)
            elif op == CH.BURST: self.X.burst(a)
            elif op == CH.LEVEL: self.X.crowd_level(a)
        self.apply_sets(n0)
        self.pose()

    def pose(self):
        self.posed = []
        for i, P in enumerate(self.P):
            _, sk = M.world_skin(P.bones, P.local, P.inv)
            self.posed.append([[f32(c) for c in v] for v in B.skin(self.bodies[i]['meshes'][0], sk)])

    def face(self, eye):
        s = self.scale
        pt = (-eye[0] / s, -eye[1] / s, eye[2] / s)
        self.cursor = CF.face(self.k, self.g, self.cursor, pt)

    def state(self):
        return ', '.join('%d/%d' % (b.id, b.sub) for b in self.X.body)


def main():
    a = sys.argv[1:]
    chk = None
    if '--check' in a:
        i = a.index('--check')
        chk = a[i + 1]
        del a[i:i + 2]
    far_rows = b''
    if '--far' in a:                                   # (step 7.2: the far crowd's rows, arena_pack.py --far's)
        i = a.index('--far')
        far_rows = open(a[i + 1], 'rb').read()
        del a[i:i + 2]
    match = {'events': []}
    if '--match' in a:
        i = a.index('--match')
        match = json.load(open(a[i + 1]))
        del a[i:i + 2]
    if len(a) != 8:
        raise SystemExit(__doc__)
    ev = match['events']
    rd = lambda p: open(p, 'rb').read()
    S = Stands(rd(a[0]), rd(a[1]), rd(a[2]), rd(a[3]), a[4], float(a[5]), far_rows)
    n = int(a[6])
    counters = []
    S.built(); counters.append([Stands.jitter, Stands.running])
    S.built(); counters.append([Stands.jitter, Stands.running])
    frames = []
    ek = 0
    for u in range(n + 1):
        if u:
            while ek < len(ev) and ev[ek][0] <= u:
                e = ev[ek]; S.C.event(e[1], e[2], e[3]); ek += 1
            S.update()
            S.face(EYES[(u // 40) % 8])
        if u % 25:
            continue
        frames.append({'u': u, 'motions': S.state(), 'posed': S.posed})
    words = [[m[3] for m in grp] for grp in S.g]
    colours = [[card_colour(S.light[3], m[3]) for m in grp] for grp in S.g]
    ring = [[[RS.hexf(m[0]), RS.hexf(m[1]), RS.hexf(m[2]), m[3], (sg[i] if sg else 255), ringside_colour(S.light[3], m[3])]
             for i, m in enumerate(ms)] for n, ms, sg in S.ring]
    out = {'counters': counters, 'frames': frames, 'words': words, 'colours': colours, 'ringside': ring}
    json.dump(out, open(a[7], 'w'))
    print('%d updates, %d groups of %d seats; counters %d %d; light slot %d = %d (%s), tint %s' % (
        n, len(S.g), len(S.g[0]), Stands.jitter, Stands.running, S.light[0], S.light[1], ', '.join('%g' % (c * 255) for c in S.light[2]), S.light[3]))
    if chk:
        exe = json.load(open(chk))
        bad = 0
        for key in ('counters', 'words', 'colours', 'ringside'):
            same = exe[key] == json.loads(json.dumps(out[key]))
            print('  %s: %s' % (key, 'THE SAME' if same else 'NOT THE SAME'))
            bad |= not same
        fr = exe['frames']
        nsame = sum(1 for x, y in zip(fr, out['frames']) if x['motions'] == y['motions'] and x['posed'] == y['posed'] and x['u'] == y['u'])
        print('  frames (motions and every pose value): %d of %d THE SAME%s' % (nsame, len(out['frames']), '' if nsame == len(out['frames']) == len(fr) else ' -- NOT ALL'))
        bad |= not (nsame == len(out['frames']) == len(fr))
        print('exe %s: %s' % (chk, 'THE SAME, number for number' if not bad else 'NOT THE SAME'))
        sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
