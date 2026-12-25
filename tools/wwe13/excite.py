"""Developer twin of src/main/wwe13/wwe13_excite.cpp: WWE '13's (Wii) crowd motion chooser -- its CAudienceExciteManager,
the part that picks which motion each of the six audience bodies plays (main.dol 80113518..80115C70) -- run as the game runs
it, its own random numbers included.

What it does, as WWE '13 does it (exhibition: the manager's mode 1, 80114800, chosen when the game mode is not 1):
  - a body replays its motion when it ends (80102778 / 801029BC: frame 0); its motion data counts the plays: a block whose
    command list (the block's prefix, walked by the bank's own command-length table, 807334E8) holds command 7 adds one
    (80735E58) to the body's play count (+0x160);
  - each update (80115098) a body that has played its motion past a limit (8011363C / 80113F84: 2 for the long cheers
    14006 / 14007, else 0) moves on: a pending reaction starts (state 1 -> 2), a repeated one plays again until its count
    runs out (state 3), then the body goes back to its idle motion (state 0);
  - the match calls in (WWE '13's own match code; our game maps its events to these in step 5): a reaction (8011AC14 ->
    80115628: kinds 0..15, a share of the bodies picked by a shuffle of WWE '13's random table, motion 14005 / 14009 /
    14030..14038), a burst (8011AB24 -> 80115480), a crowd level 1..7 (80321448 -> 80115268: idle motions by category);
  - the start of a match (80113DA8): the random tables made again from one seed byte (80113518, a linear congruential
    generator), the idle categories by the excitement level of the two sides' values (801145A0, from the disc's AUDE/CTRL
    table, chunk 0) and shuffled (80114394, 80114008).
Every random number comes from WWE '13's tables or its generator, in its order. Nothing of the disc is in this file: the
motion bank (m2.pac /MOT/M3DA, with its command-length table), the AUDE/CTRL tables (audience.pac) and the 256-byte seed table
and level table (main.dol) are read from the player's disc.

usage: excite.py --trace <trace.jsonl> <m2.pac> <audience.pac> <main.dol>
         runs the chooser from a trace's first state (an emulator's frame-by-frame log of WWE '13's own calls and its six
         bodies' motions, play counts and controllers) with the trace's match calls, and compares every motion set and play
         count change with WWE '13's; exit 0: the same
       excite.py --script <script.json> <m2.pac> <audience.pac> <main.dol> <out.json> [--check <the exe's .json>]
         runs a scripted match (the start, updates, calls) and writes every motion set and play counted, the controllers
         and the random state at the end (test/wwe13_excite_test.cpp makes the exe's); exit 0: the same
       excite.py --script-from-trace <trace.jsonl> <script.json>   a trace's calls as a script
"""
import json
import struct
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import motion  # noqa: E402
import ypac  # noqa: E402

SIDES = [95, 70]                       # --sides: the two sides' values 801146A8 / 8011474C gave (Austin v Punk)
BUSY = (14006, 14007)                  # 80115BB0: the long cheers, played through to their own end


def s32(x):
    x &= 0xFFFFFFFF
    return x - 0x100000000 if x & 0x80000000 else x


def s8(x):
    x &= 0xFF
    return x - 0x100 if x & 0x80 else x


def cdiv(a, b):                         # divw: toward zero
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b > 0) else -q


def cmod(a, b):                         # a - divw(a, b) * b
    return a - cdiv(a, b) * b


# ---- the disc's data -------------------------------------------------------------------------------------------------
def dol_at(dol, a, n):
    return motion.dol_at(dol, a, n)


def ctrl_chunk0(aud):
    """audience.pac /AUDE/CTRL, chunk 0 (copied to the manager's +0x4C, 0x4A bytes): thresholds A (4) and B (4), the level
    table (16), the idle-category counts per level (5 each)."""
    for tag, name, off, size in ypac.epac(aud):
        if tag == 'AUDE' and name == 'CTRL':
            c = aud[off:off + size]
            if c[:4] != b'PACH':
                raise ValueError('AUDE/CTRL is not a PACH')
            cnt = struct.unpack_from('<I', c, 4)[0]      # PACH: count, then (id, offset, size) from +8, data after
            base = 8 + 12 * cnt
            o, n = struct.unpack_from('<II', c, 0x0C)
            return c[base + o:base + o + n]
    raise ValueError('audience.pac has no AUDE/CTRL')


def bank_blocks(m2):
    """Each motion's block count and its blocks' commands the crowd acts on, in order: 7 (count a play, 80735E58) and 1 n
    (play on from block n in the same update, 807348C8 -> 8073A574; the rest of the block is not played)."""
    b = motion.bank_from_pac(m2)
    tab, data_at = motion.read_bank(b)
    lens = b[0x10:0x110]                      # the bank's command-length table (807334E8 walks a block's commands by it)
    out = {}
    for e in tab:
        p = data_at + e['off']; idx = 0; c7 = {}
        while idx <= e['frames']:
            c = b[p]
            if c < 0x60:
                idx += c; p += 1
                continue
            n = c - 0x60
            if c == 0x60:
                p += 1; n = b[p]
            s = b[p + 1:p + 1 + n]
            if s and s[0] < 0x20:             # the command list: s[0] + 1 bytes after the length byte
                q = s[1:s[0] + 2]; k = 0
                while k < len(q):
                    L = lens[q[k]]
                    if L <= 0:
                        break
                    if q[k] == 7:
                        c7.setdefault(idx, []).append((7, 0))
                    elif q[k] == 1:
                        c7.setdefault(idx, []).append((1, q[k + 1]))
                    k += L
            p += 1 + n; idx += 1
        out[(e['id'], e['sub'], e['a'])] = (e['frames'], c7)
    return out


# ---- WWE '13's random numbers (80113518) -----------------------------------------------------------------------------
class Rng:
    def __init__(self):
        self.seed = 1                           # 0x808E5BF8
        self.t = [bytearray(256) for _ in range(4)]     # 0x808F8E20, 8F20, 9020, 9120
        self.c = [0, 0, 0, 0]                   # their byte counters 0x808E96D4..D7

    def lcg(self):                              # 801134B4
        self.seed = ((self.seed & 0xFFFF) * 0x343FD + 0x269EC3) & 0xFFFFFFFF
        return s32((s32(self.seed) >> 16) * 0xFFFF)

    def lcg256(self):                           # 801134E8: the low byte, as a signed remainder
        return cmod(self.lcg(), 256)

    def make(self, seed_byte):                  # 80113518 (the seed: a byte of WWE '13's 256-byte table)
        self.seed = seed_byte
        self.c = [0, 0, 0, 0]
        for i in range(256):
            self.t[0][i] = (cmod(self.lcg(), 7) + 3) & 0xFF
        for i in range(256):
            self.t[1][i] = 1 if cmod(self.lcg(), 60) == 0 else 0
        for i in range(256):
            self.t[2][i] = self.lcg256() & 0xFF
            self.t[3][i] = self.lcg256() & 0xFF

    def next(self, k):                          # 801136A8 (k = 2), 801136C4 (k = 3), 80115CC8 (k = 1)
        v = self.t[k][self.c[k]]
        self.c[k] = (self.c[k] + 1) & 0xFF
        return v


# ---- the six bodies and their controllers ------------------------------------------------------------------------------
class Body:                                     # one audience entry's motion fields
    def __init__(self, i):
        self.i = i; self.id = 0; self.sub = 0; self.a = 0
        self.count = 0                          # +0x160 plays of the motion
        self.frame = 0                          # +0xE0 (even: 2 a update)
        self.r460 = 0                           # +0x460 (read as the sub of a repeated reaction, 801197E4)


class Ctl:                                      # the manager's controller for a body (stage manager +0x40 + 4i)
    def __init__(self):
        self.st = 0; self.idle = 0; self.react = 0; self.saved = 0; self.n = 0
        self.x28 = 0; self.x38 = 0; self.x3c = 0; self.x08 = 0


class Excite:
    def __init__(self, blocks, ctrl, dol):
        self.blocks = blocks
        self.thr_a = [s8(x) for x in ctrl[0:4]]; self.thr_b = [s8(x) for x in ctrl[4:8]]
        self.lvtab = ctrl[8:24]; self.cats = ctrl[24:]
        self.levels = dol_at(dol, 0x80876B7C, 35)        # 80115268's categories per crowd level (5 each)
        self.seedtab = dol_at(dol, 0x80862E30, 256)      # 80017F88's table
        self.rng = Rng()
        self.body = [Body(i) for i in range(6)]
        self.ctl = [Ctl() for _ in range(6)]
        self.mem = bytearray(0x6C)              # the manager's bytes +0x98..+0x103 (+0xF8 categories, +0xFE last levels)
        self.mem[0x66:0x6C] = b'\xff' * 6
        self.x24 = -1; self.x28 = 0; self.x2c = 0
        self.game_mode = 5                      # 0x808EB008 in an exhibition
        self.sign_mask = 0
        self.min_sign_groups = 0
        self.sets = []                          # (update, body, id, sub, where)
        self.tick = 0
        self.plays = []                         # (update, body): a play counted

    # E + off, for the byte arrays (WWE '13 indexes +0xF8 with a signed remainder: it can reach +0xF3)
    def eb(self, off):
        return self.mem[off - 0x98]

    def seb(self, off, v):
        self.mem[off - 0x98] = v & 0xFF

    def set(self, i, mid, sub, where):          # 80115A50 -> 80119828 -> 80102014 + 80102AE4: the motion starts now
        b = self.body[i]
        if mid & 0xFFFF == 0:                   # 80102AE4 applies only a pending motion that isn't 0
            self.sets.append((self.tick, i, 0, sub & 0xFFFFFFFF, where))
            return
        b.id = mid & 0xFFFF; b.sub = sub & 0xFF; b.a = 0
        b.count = 0; b.frame = 0
        self.sets.append((self.tick, i, b.id, b.sub, where))

    def played(self, b):                        # 8011363C / 80113F84
        lim = 0
        if b.id in BUSY:
            lim = 2
        elif 14500 <= b.id < 14506:
            lim = 2 if b.sub != 3 else 0
        if b.count > lim:
            b.count = 0
            return True
        return False

    # -- per update ----------------------------------------------------------------------------------------------------
    def bodies(self):                           # 80104C60 -> 80102778: each body plays one block (the end: frame 0 again)
        self.tick += 1
        for b in self.body:
            if (b.id, b.sub, b.a) not in self.blocks:
                continue
            fr, c7 = self.blocks[(b.id, b.sub, b.a)]
            idx = b.frame >> 1
            if idx >= fr:
                b.frame = 0; idx = 0
            for _ in range(8):                  # 8073C5CC: a jump plays its block at once (8073C9B8 -> 8073C714)
                b.frame = idx * 2 + 2
                jump = None
                for cmd, arg in c7.get(idx, []):
                    if cmd == 7:
                        b.count += 1
                        self.plays.append((self.tick, b.i))
                    else:
                        jump = arg
                        break
                if jump is None:
                    break
                idx = jump

    def update(self):                           # 8011429C, mode 1: 80115098
        for i in range(6):
            c = self.ctl[i]; b = self.body[i]; cur = b.id; sub460 = b.r460
            if cur in BUSY:
                if not self.played(b):
                    continue
                if c.st == 4:
                    c.n = s32(c.n - 1)
                    if c.n > 0:
                        self.set(i, cur, i, 'busy again')
                    else:
                        c.st = 0
                        self.set(i, c.saved, i, 'busy done')
                else:
                    self.set(i, c.saved, i, 'busy done')
                continue
            if c.st == 1:
                if self.played(b):
                    self.set(i, c.react, i, 'react')
                    c.st = 2
            elif c.st == 3:
                if self.played(b):
                    if c.n != 0:
                        c.n = s32(c.n - 1)
                    if c.n != 0:
                        self.set(i, cur, sub460, 'again')
                if c.n == 0:
                    c.st = 0
                    self.set(i, c.saved, i, 'idle')

    # -- the match's calls -----------------------------------------------------------------------------------------------
    def reaction(self, kind, param, pct):       # 8011AC14 / 8011AB78 -> 80115628
        n = sum(1 for b in self.body if b.id not in BUSY)
        if n == 0:
            return
        if pct != 0:
            k = n if pct >= 100 else cdiv(n * cdiv(pct, 10), 10)
        else:
            k = n
            if kind in (1, 4):
                k = cdiv(n * 3, 10)
            elif kind in (2, 5):
                k = cdiv(n * 7, 10)
        if k == 0:
            return
        flag = bytearray(7)
        for j in range(k):
            if j < 7:
                flag[j] = 1
        for _ in range(6):
            a = cmod(self.rng.next(3), n)
            c = cmod(self.rng.next(3), n)
            flag[a], flag[c] = flag[c], flag[a]
        p = 0
        for i in range(6):
            c = self.ctl[i]; b = self.body[i]
            if b.id in BUSY:
                continue
            if kind != 0 and flag[p] == 0:
                p += 1
                continue
            sub = i; mid = 0; p += 1
            if 0 <= kind <= 15:
                if kind == 0:
                    c.st = 3; param = 0; c.n = 0; b.count = 0
                elif kind <= 3:
                    mid = 14005
                elif kind <= 6:
                    mid = 14009
                elif kind <= 13:
                    mid = 14030 + kind - 7; sub = cmod(self.rng.next(3), 3)
                else:
                    mid = 14037 + kind - 14; sub = 0
            if mid > 0:
                b.count = 0
                c.saved = c.idle; c.react = mid
                if param != 0:
                    c.n = s8(param); c.st = 3
                else:
                    c.st = 1
                self.set(i, mid, sub, 'reaction %d' % kind)

    def burst(self, flag):                      # 8011AB24 -> 80115480
        if self.game_mode == 1:
            return
        for i in range(6):
            c = self.ctl[i]; b = self.body[i]
            if flag != 0:
                cat = s8(self.eb(0xFE + i))
                mid, busy = {0: (14005, 0), 1: (14004, 0), 2: (14002, 0), 5: (14009, 0), 6: (14008, 0),
                             3: (14007, 1), 4: (14006, 1)}.get(cat, (14003, 0))
                if not busy:
                    b.count = 0; c.react = mid; c.st = 1
            elif b.id not in BUSY:
                c.n = s8(cmod(self.rng.next(3), 3) + 1); c.st = 3; b.count = 0

    def crowd_level(self, lv):                  # 80321448 -> 80119898 -> 80115268 (lv 1..7)
        cats = bytearray(6); r = 0
        row = self.levels[(lv - 1) * 5:(lv - 1) * 5 + 5]
        for cat in range(5):
            for _ in range(s8(row[cat])):
                v = cat if lv - 1 < 4 else (cat + 5 if cat < 2 else cat)
                if r < 6:
                    cats[r] = v & 0xFF
                r += 1
        for _ in range(6):
            a = cmod(self.rng.next(3), 6); c = cmod(self.rng.next(3), 6)
            cats[a], cats[c] = cats[c], cats[a]
        if self.sign_mask and self.min_sign_groups > 0 and 1 <= lv <= 6:
            def pick_non_sign():
                for p in range(2):
                    for j in range(6):
                        if (self.sign_mask & (1 << j)) and cats[j] not in (3, 4) and (p == 1 or s8(self.eb(0xFE + j)) not in (3, 4)):
                            return j
                return -1
            for i in range(6):
                if not (self.sign_mask & (1 << i)) and cats[i] in (3, 4):
                    j = pick_non_sign()
                    if j >= 0:
                        cats[i], cats[j] = cats[j], cats[i]
            n3 = sum(1 for i in range(6) if (self.sign_mask & (1 << i)) and cats[i] == 3)
            n4 = sum(1 for i in range(6) if (self.sign_mask & (1 << i)) and cats[i] == 4)
            avail = sum(1 for i in range(6) if self.sign_mask & (1 << i))
            want = min(self.min_sign_groups, avail)
            while n3 + n4 < want:
                j = pick_non_sign()
                if j < 0:
                    break
                if n3 <= n4:
                    cats[j] = 3; n3 += 1
                else:
                    cats[j] = 4; n4 += 1
        for i in range(6):
            c = self.ctl[i]; cat = s8(cats[i])
            if cat == s8(self.eb(0xFE + i)):
                continue
            self.seb(0xFE + i, cat)
            mid = {0: 14004, 1: 14003, 2: 14001, 5: 14008, 6: 14003, 3: 14007, 4: 14006}.get(cat, 14003)
            c.st = 0; c.idle = mid; c.saved = mid
            if self.body[i].id != mid:
                self.set(i, mid, i, 'level %d' % lv)
        self.x24 = lv - 1

    # -- the start of a match (80113DA8) ---------------------------------------------------------------------------------
    def level(self, a, b):                      # 801145A0: the excitement level 0..9 of the two sides' values
        if a < 0 or b < 0:
            return 0
        self.x28 = a; self.x2c = b
        ia = 0
        for j in range(4):
            if not a > self.thr_a[j]:
                ia = j; break
        ib = 0
        for j in range(4):
            if not b > self.thr_b[j]:
                ib = j; break
        v = s8(self.lvtab[min(ia * 4 + ib, 15)]) - 1
        return max(0, min(9, v))

    def fill_cats(self, k):
        for j in range(6):
            self.seb(0xF8 + j, 0)
        r = 0
        for cat in range(5):
            for _ in range(s8(self.cats[k * 5 + cat])):
                if r < 6:
                    self.seb(0xF8 + r, cat); r += 1

    def start(self, seed_counter, a, b):
        """80113DA8 with WWE '13's byte counter 0x808EAE80 and the sides' values (801146A8, 8011474C).
        Returns the counter after it."""
        self.x24 = -1; self.x28 = self.x2c = 0
        for j in range(6):
            self.seb(0xFE + j, 0xFF)
        for c in self.ctl:
            c.st = c.idle = c.react = c.saved = 0; c.n = 0; c.x38 = c.x3c = c.x08 = c.x28 = 0
        for b_ in self.body:
            b_.count = 0; b_.frame = 0
        self.rng.make(self.seedtab[seed_counter & 0xFF]); seed_counter += 1      # 80113518(1)
        self.rng.next(2)                                                           # 801136E0 (its flag table, unused here)
        k = self.level(a, b)                                                       # 80114394
        self.x24 = k
        self.fill_cats(k)
        for _ in range(6):
            x = cmod(self.rng.next(3), 6); y = cmod(self.rng.next(3), 6)
            t = self.eb(0xF8 + x); self.seb(0xF8 + x, self.eb(0xF8 + y)); self.seb(0xF8 + y, t)
        for i in range(6):
            self.start_body(i, s8(self.eb(0xF8 + i)), 'start')
        k = self.level(a, b)                                                       # 80114008
        self.x24 = k
        self.fill_cats(k)
        for _ in range(6):
            x = cmod(self.rng.lcg256(), 6); y = cmod(self.rng.lcg256(), 6)
            t = self.eb(0xF8 + x); self.seb(0xF8 + x, self.eb(0xF8 + y)); self.seb(0xF8 + y, t)
        for i in range(6):
            self.start_body(i, s8(self.eb(0xF8 + i)), 'start 2', x28=True)
        return seed_counter

    def start_body(self, i, cat, where, x28=False):
        c = self.ctl[i]
        r8, mid = {0: (0, 14001), 1: (1, 14001), 2: (2, 14003), 3: (3, 14003), 4: (4, 14003)}.get(cat, (0, 14001))
        c.idle = c.react = c.saved = r8; c.n = 0; c.x38 = 0; c.x3c = 0; c.x08 = 0
        if x28:
            c.x28 = cmod(self.rng.lcg256(), 60)
        else:
            c.x28 = 0
        self.set(i, mid, i, where)


# ---- the trace proof ---------------------------------------------------------------------------------------------------
def run_trace(path, m2, aud, dol):
    L = [json.loads(x) for x in open(path) if x.strip()]
    X = Excite(bank_blocks(m2), ctrl_chunk0(aud), dol)
    st = L[0]['start']
    for i in range(6):
        e = st['ent'][i]; b = X.body[i]
        b.id, b.sub, b.a, b.count, b.frame, b.r460 = e[0], e[1], e[2], e[3], int(e[4]), e[6]
        c = st['ctl'][i]; k = X.ctl[i]
        k.st, k.idle, k.react, k.saved, k.n = c[1], c[4], c[5], c[6], c[8]
    X.rng.c = [int(st['rnd'][2 * j:2 * j + 2], 16) for j in range(4)]
    tabs = os.path.join(os.path.dirname(path), 'rtab.bin')
    if os.path.exists(tabs):
        t = open(tabs, 'rb').read()
        X.rng.t = [bytearray(t[256 * j:256 * j + 256]) for j in range(4)]
    X.tick = st['fc'] - 1
    ev = [x for x in L[1:]]
    k0 = next((j for j, x in enumerate(ev[:20]) if x['pc'] == '80113518'), None)
    if k0 is not None:                          # the trace starts at the start of a match (80113DA8); the sides' values are
        X.tick = st['fc']                       # the ones its init computes (801145A0 with AUDE/CTRL), SIDES
        X.start(int(ev[k0]['s']['c80'][:2], 16), SIDES[0], SIDES[1])
        ev = ev[k0 + 1:]
    want_sets = [(x['s']['fc'], int(x['r'][1], 16), int(x['r'][2], 16), int(x['r'][3], 16)) for x in ev if x['pc'] == '80119828']
    calls = [(x['s']['fc'], x) for x in ev if x['pc'] in ('8011ac14', '8011ab78', '8011ab24', '80119898', '80113da8')]
    last = max(x['s']['fc'] for x in ev)
    ci = 0
    counts_want = [(x['s']['fc'], tuple(e[3] for e in x['s']['ent'])) for x in ev if x['pc'] == '80735e60']
    counts_got = []
    while True:
        while ci < len(calls) and calls[ci][0] <= X.tick:      # the match's calls come after the update of their tick
            x = calls[ci][1]; r = [s32(int(v, 16)) for v in x['r']]
            if x['pc'] == '8011ac14':
                X.reaction(r[0], s8(r[1]), r[2])
            elif x['pc'] == '8011ab78':
                X.reaction(r[0], s8(r[1]), 0)
            elif x['pc'] == '8011ab24':
                X.burst(r[0])
            elif x['pc'] == '80119898':
                X.crowd_level(r[1])
            elif x['pc'] == '80113da8':
                X.start(int(x['s']['c80'][:2], 16), SIDES[0], SIDES[1])
            ci += 1
        if X.tick >= last:
            break
        X.bodies()
        X.update()
    addr = {}
    for x in ev:
        if x['pc'] == '80102b0c':
            addr[x['r'][0]] = int(x['r'][3], 16)
    want_plays = [(x['s']['fc'], addr.get(x['r'][0], -1)) for x in ev if x['pc'] == '80735e60']
    pb = [(j, a, b) for j, (a, b) in enumerate(zip(X.plays, want_plays)) if a != b]
    print('plays counted: WWE 13 %d, ours %d, %d differ' % (len(want_plays), len(X.plays), len(pb)), pb[:6])
    want_sets = [w for w in want_sets if w[0] <= X.tick]
    got = [(t, i, m, s) for t, i, m, s, w in X.sets]
    n = min(len(got), len(want_sets))
    bad = [(j, got[j], want_sets[j]) for j in range(n) if got[j] != want_sets[j]]
    print('motion sets: WWE \'13 %d, ours %d, first %d compared, %d differ' % (len(want_sets), len(got), n, len(bad)))
    for j, g, w in bad[:10]:
        print('  #%d ours %s wwe13 %s (%s)' % (j, g, w, X.sets[j][4]))
    return 0 if not bad and len(got) >= len(want_sets) else 1


# ---- a scripted match (the twin check) ------------------------------------------------------------------------------------
def script_from_trace(path):
    """A trace's match calls as a script: the start, then every call at its update."""
    L = [json.loads(x) for x in open(path) if x.strip()]
    ev = L[1:]
    start = next(x for x in ev[:20] if x['pc'] == '80113518')
    calls = []
    for x in ev:
        r = [s32(int(v, 16)) for v in x['r']]; t = x['s']['fc']
        if x['pc'] == '8011ac14':
            calls.append([t, 'reaction', r[0], s8(r[1]), r[2]])
        elif x['pc'] == '8011ab78':
            calls.append([t, 'reaction', r[0], s8(r[1]), 0])
        elif x['pc'] == '8011ab24':
            calls.append([t, 'burst', r[0]])
        elif x['pc'] == '80119898':
            calls.append([t, 'level', r[1]])
        elif x['pc'] == '80113da8':
            calls.append([t, 'start', int(x['s']['c80'][:2], 16)])
    return {'start_tick': L[0]['start']['fc'], 'seed_counter': int(start['s']['c80'][:2], 16), 'sides': SIDES,
            'ticks': max(x['s']['fc'] for x in ev), 'calls': calls}


def run_script(X, sc):
    X.tick = sc['start_tick']
    X.start(sc['seed_counter'], sc['sides'][0], sc['sides'][1])
    calls = sc['calls']; ci = 0
    while True:
        while ci < len(calls) and calls[ci][0] <= X.tick:
            c = calls[ci]
            if c[1] == 'reaction':
                X.reaction(c[2], c[3], c[4])
            elif c[1] == 'burst':
                X.burst(c[2])
            elif c[1] == 'level':
                X.crowd_level(c[2])
            elif c[1] == 'start':
                X.start(c[2], sc['sides'][0], sc['sides'][1])
            ci += 1
        if X.tick >= sc['ticks']:
            break
        X.bodies()
        X.update()
    return {'sets': [[t, i, m, s_] for t, i, m, s_, w in X.sets], 'plays': [list(p) for p in X.plays],
            'ctl': [[c.st, c.idle, c.react, c.saved, c.n, c.x28] for c in X.ctl], 'rng': list(X.rng.c), 'seed': X.rng.seed}


if __name__ == '__main__':
    a = sys.argv[1:]
    if a and a[0] == '--trace':
        sys.exit(run_trace(a[1], open(a[2], 'rb').read(), open(a[3], 'rb').read(), open(a[4], 'rb').read()))
    if a and a[0] == '--script-from-trace':
        json.dump(script_from_trace(a[1]), open(a[2], 'w'))
        sys.exit(0)
    if a and a[0] == '--script':
        X = Excite(bank_blocks(open(a[2], 'rb').read()), ctrl_chunk0(open(a[3], 'rb').read()), open(a[4], 'rb').read())
        out = run_script(X, json.load(open(a[1])))
        json.dump(out, open(a[5], 'w'))
        print('%d motion sets, %d plays' % (len(out['sets']), len(out['plays'])))
        if len(a) > 7 and a[6] == '--check':
            other = json.load(open(a[7]))
            same = other == json.loads(json.dumps(out))
            print('exe %s: %s' % (a[7], 'THE SAME' if same else 'DIFFERENT'))
            sys.exit(0 if same else 1)
        sys.exit(0)
    print(__doc__)
    sys.exit(2)
