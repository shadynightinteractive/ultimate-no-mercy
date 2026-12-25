"""Developer twin of src/main/wwe13/wwe13_cheer.{h,cpp} (wwe13crowd step 5, 2026-11-30): No Mercy's own match events (the game's
functions at them, native/native_crowd.cpp) made into WWE '13's crowd calls -- a spot (burst 0, then burst 1 nine updates
later), a reaction (kind, repeats, share), a crowd level -- as wwe13_cheer.h lists them. Every man's star value is the same for
now (NEUTRAL_STAR).

usage: cheer.py --test <in.json> <out.json> [--check <the exe's out.json>]
           a match's events ({"ticks": n, "events": [[clock, name, a, b], ...]}) run update by update, every call with the
           update it is made in (wwe13_cheer_test makes the exe's); exit 0: the same
       cheer.py --make-test <out.json> [<seed>]   scripted events: every kind of event, spots that join, the edges of each
           excitement band, events in the same update
       cheer.py --log <game_stderr.txt> <m2.pac> <audience.pac> <main.dol>
           the game's own QA log ("[crowd] ..." lines, WCW_QA_STATE): for each start of the stands, the events the game's
           functions gave run through this twin -- its calls must be the game's, update for update -- and then the start and
           those calls through WWE '13's chooser (excite.py, proved against WWE '13 itself) -- its motion sets must be the
           game's, body for body; with the rates (reactions, spots and level calls a minute; WWE '13's traced exhibition: 13.5
           reactions and 4 spots a minute)
"""
import json
import os
import random
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

SPOT_DELAY = 9
LEVEL_COOLDOWN = 360
NEUTRAL_STAR = 70
REACTION, BURST, LEVEL = 1, 2, 3


def tier(star):                                  # 803210D4
    return 2 if star >= 16 else 1 if star >= 12 else 0


def crowd_level(star):                           # 80321448(-1)
    return tier(star) + 1


class Cheer:
    def __init__(self):
        self.reset()

    def reset(self):
        self.q = []          # [(due, (op, a, b, c))]
        self.clock = 0
        self.spot = -1
        self.last_level = 0
        self.at(0, LEVEL, crowd_level(NEUTRAL_STAR))

    def at(self, delay, op, a, b=0, c=0):
        self.q.append((self.clock + delay, (op, a, b, c)))

    def level_if_ready(self):
        if self.clock - self.last_level < LEVEL_COOLDOWN:
            return
        self.at(0, LEVEL, crowd_level(NEUTRAL_STAR))
        self.last_level = self.clock

    def cue(self, cue):
        if cue <= 0 or self.spot >= self.clock:
            return
        self.at(0, BURST, 0)
        self.at(SPOT_DELAY, BURST, 1)
        self.spot = self.clock + SPOT_DELAY

    def move(self, e, ready):
        if e >= 11 or (ready and e >= 8):
            self.at(0, BURST, 1); self.at(0, REACTION, 3, 2, 100); self.level_if_ready()
        elif e >= 8:
            self.at(0, REACTION, 2, 1, 40)
        elif e >= 5:
            self.at(0, REACTION, 1, 0, 30)

    def event(self, name, a, b):
        if name == 'cue': self.cue(a)
        elif name == 'move': self.move(a, b != 0)
        elif name == 'special':
            self.at(0, REACTION, 2, 1, 40); self.at(0, LEVEL, crowd_level(NEUTRAL_STAR)); self.last_level = self.clock
        elif name == 'near_fall':
            self.at(0, REACTION, 3, 2, 40); self.level_if_ready()
        elif name == 'rope_break': self.at(0, REACTION, 1, 0, 20)
        elif name == 'end':
            self.at(0, BURST, 1); self.at(0, REACTION, 3, 2, 100); self.at(0, LEVEL, crowd_level(NEUTRAL_STAR) if a else 2)
            self.last_level = self.clock
        elif name == 'entrance':
            self.at(0, LEVEL, crowd_level(NEUTRAL_STAR)); self.last_level = self.clock
        else: raise ValueError(name)

    def due(self):
        out = [c for d, c in self.q if d <= self.clock]
        self.q = [(d, c) for d, c in self.q if d > self.clock]
        self.clock += 1
        return out


def run_events(events, ticks):
    """[[clock, name, a, b]] -> [[tick made, op, a, b, c]]"""
    C = Cheer()
    calls = []
    k = 0
    for _ in range(ticks):
        while k < len(events) and events[k][0] <= C.clock:
            e = events[k]
            C.event(e[1], e[2], e[3]); k += 1
        for c in C.due():
            calls.append([C.clock] + list(c))
    return calls


def make_test(path, seed=7):
    R = random.Random(seed)
    ev = []
    names = ['cue', 'move', 'special', 'near_fall', 'rope_break', 'end', 'entrance']
    clock = 0
    for _ in range(600):
        clock += R.choice([0, 0, 1, 1, 2, 3, 5, 9, 10, 20])
        n = R.choice(names + ['cue', 'cue', 'move', 'move'])
        if n == 'cue': e = [clock, n, R.choice([0, -1, 0x45, 0x49, 0x4F, 0x58]), 0]
        elif n == 'move': e = [clock, n, R.choice([-3, 0, 4, 5, 7, 8, 10, 11, 15]), R.choice([0, 1])]
        elif n == 'end': e = [clock, n, R.choice([0, 1]), 0]
        elif n == 'entrance': e = [clock, n, R.choice([3, 9, 15, 21]), 0]
        else: e = [clock, n, 0, 0]
        ev.append(e)
    json.dump({'ticks': clock + 40, 'events': ev}, open(path, 'w'))
    print('%s: %d events over %d updates' % (path, len(ev), clock + 40))


# ---- the game's log --------------------------------------------------------------------------------------------------------
LINE = re.compile(r'^\[crowd\] (start|event|call|set) (.*)$')


def read_log(path):
    """the log's crowd lines, split at each start: [{'start': (seed, a, b), 'events': [...], 'calls': [...], 'sets': [...]}]"""
    segs = []
    for raw in open(path, encoding='utf8', errors='replace'):
        m = LINE.match(raw.rstrip('\r\n'))
        if not m:
            continue
        kind, rest = m.group(1), m.group(2).split()
        if kind == 'start':
            smask = int(rest[5]) if len(rest) >= 6 and rest[4] == 'signs' else 0
            segs.append({'start': (int(rest[0]), int(rest[2]), int(rest[3])), 'signs': smask, 'events': [], 'calls': [], 'sets': []})
        elif not segs:
            continue
        elif kind == 'event':
            segs[-1]['events'].append([int(rest[0]), rest[1], int(rest[2]), int(rest[3])])
        elif kind == 'call':
            segs[-1]['calls'].append([int(x) for x in rest[:5]])
        elif kind == 'set':
            segs[-1]['sets'].append([int(x) for x in rest[:4]])
    return segs


def check_log(path, m2, aud, dol):
    import excite as EX
    segs = read_log(path)
    bad = 0
    totals = {'updates': 0, 'reactions': 0, 'spots': 0, 'levels': 0, 'events': 0}
    for i, s in enumerate(segs):
        last = max([c[0] for c in s['calls']] + [x[0] for x in s['sets']] + [e[0] + 1 for e in s['events']] + [0])
        ours = run_events(s['events'], last + SPOT_DELAY + 1)
        theirs = s['calls']
        n = len(theirs)
        # (the twin may have calls due after the game's log of this start ended: only those past its last update are extra)
        same_calls = ours[:n] == theirs and all(c[0] > last for c in ours[n:])
        seed, a, b = s['start']
        X = EX.Excite(EX.bank_blocks(m2), EX.ctrl_chunk0(aud), dol)
        if s.get('signs', 0):
            X.sign_mask = s['signs']
            X.min_sign_groups = 3
        names = {REACTION: 'reaction', BURST: 'burst', LEVEL: 'level'}
        sc = {'start_tick': 0, 'seed_counter': seed, 'sides': [a, b], 'ticks': last,
              'calls': [[c[0], names[c[1]]] + c[2:2 + (3 if c[1] == REACTION else 1)] for c in theirs]}
        out = EX.run_script(X, sc)
        twin_sets = [x for x in out['sets'] if x[0] <= last]
        same_sets = twin_sets == s['sets']
        reac = sum(1 for c in theirs if c[1] == REACTION)
        spots = sum(1 for c in theirs if c[1] == BURST and c[2] == 0)
        lv = sum(1 for c in theirs if c[1] == LEVEL)
        print('start %d (seed %d, sides %d %d): %d updates, %d events, %d calls (%d reactions, %d spots, %d levels): '
              'calls %s, motion sets %d %s' % (i + 1, seed, a, b, last, len(s['events']), n, reac, spots, lv,
                                               'THE SAME' if same_calls else 'DIFFERENT', len(s['sets']),
                                               'THE SAME' if same_sets else 'DIFFERENT (twin %d)' % len(twin_sets)))
        if not same_calls:
            for k, (x, y) in enumerate(zip(ours, theirs)):
                if x != y:
                    print('  first call difference at %d: twin %s, game %s' % (k, x, y)); break
        if not same_sets:
            for k, (x, y) in enumerate(zip(twin_sets, s['sets'])):
                if x != y:
                    print('  first set difference at %d: twin %s, game %s' % (k, x, y)); break
        bad += (not same_calls) + (not same_sets)
        totals['updates'] += last; totals['reactions'] += reac; totals['spots'] += spots; totals['levels'] += lv
        totals['events'] += len(s['events'])
    mins = totals['updates'] / 30.0 / 60.0
    if mins > 0:
        print('rates over %d updates (%.1f min at 30 a second): %.1f reactions, %.1f spots, %.1f level calls, %.1f events a minute '
              '(WWE \'13\'s traced exhibition: 13.5 reactions, 4 spots, 2 levels in 1.26 min)' % (
                  totals['updates'], mins, totals['reactions'] / mins, totals['spots'] / mins, totals['levels'] / mins, totals['events'] / mins))
    print('%d starts: %s' % (len(segs), 'ALL THE SAME' if not bad and segs else 'NOT THE SAME' if bad else 'nothing logged'))
    return 0 if segs and not bad else 1


if __name__ == '__main__':
    a = sys.argv[1:]
    if a and a[0] == '--make-test':
        make_test(a[1], int(a[2]) if len(a) > 2 else 7)
        sys.exit(0)
    if a and a[0] == '--test':
        j = json.load(open(a[1]))
        out = {'calls': run_events(j['events'], j['ticks'])}
        json.dump(out, open(a[2], 'w'))
        print('%d calls' % len(out['calls']))
        if len(a) > 4 and a[3] == '--check':
            same = json.load(open(a[4])) == json.loads(json.dumps(out))
            print('exe %s: %s' % (a[4], 'THE SAME' if same else 'DIFFERENT'))
            sys.exit(0 if same else 1)
        sys.exit(0)
    if a and a[0] == '--log':
        sys.exit(check_log(a[1], open(a[2], 'rb').read(), open(a[3], 'rb').read(), open(a[4], 'rb').read()))
    print(__doc__)
    sys.exit(2)
