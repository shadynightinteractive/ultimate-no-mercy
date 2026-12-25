#!/usr/bin/env python3
"""make_nm_slots.py (worldtour, 2026-12-01): nm_slots.json -- for each No Mercy moveset slot (0-291), the World Tour list place
a World Tour man's move for it is read from. A developer step (it reads the Revenge ROM): the import itself reads only the
table it writes, so a player needs no Revenge ROM for World Tour's men.

    python make_nm_slots.py [--check]

How (indexes only, no game bytes):
  1. No Mercy slot -> a place in a Revenge list: the Revenge handler's own frozen choice, tools\\romimport\\frozen\\
     rev_moveset_picks.json "positions" (slot -> Revenge list place, exact votes, votes), the place Revenge's men's moves for
     that slot are read from.
  2. No Mercy's derived entries (its grapples' variants e + 1 .. e + n, the game's own table found in the No Mercy ROM as
     revlib.py derived_table does): entry e + k reads Revenge code c + k's place, c the code whose place entry e's position
     starts -- Revenge's list keeps a grapple's variants at codes c + 1 .. c + 4 as No Mercy keeps them at moves + 2k
     (revlib.py man_steps), with its two stops: a base lined up by pose alone (no exact vote) where another slot is lined up
     exactly has no steps, and the steps end before a code where another slot is lined up exactly.
  3. Revenge place -> (Revenge code, offset in its run) by Revenge's code-to-list table (RAM 0x80030570 = ROM 0x31170 of the
     Revenge ROM, 279 codes, 763 places).
  4. Revenge code -> World Tour slot by slot_map.json (World Tour slot -> Revenge slot, from the two games' match code); a
     Revenge code more than one World Tour slot feeds: the one marked "nm": "second" for the second of the No Mercy slots that
     read that code (in slot order), else the first unmarked World Tour slot.
  5. World Tour place = World Tour's code-to-list table (overlay B 0x800E7BD0, read from the World Tour ROM) at that slot + the
     offset, while the offset is inside the slot's run.
Writes {"about", "slots": {No Mercy slot: [World Tour slot, offset, Revenge code, how]}}; --check makes it again and compares."""
import collections, json, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
sys.path.insert(0, os.path.join(SRC, "tools", "romimport"))
from roms import Roms

OUT = os.path.join(HERE, "nm_slots.json")
POSITIONS = os.path.join(SRC, "tools", "romimport", "frozen", "rev_moveset_picks.json")
SLOT_MAP = os.path.join(HERE, "slot_map.json")
MOVES = os.path.join(HERE, "moves.json")
RV_CODE_TO_LIST, RV_CODES, RV_PLACES, RV_BLOCK0 = 0x31170, 279, 763, 239

def derived_table(nm_rom):
    """the No Mercy ROM's derived entries' table: [(entry, n, step)] (revlib.py derived_table)"""
    at = nm_rom.find(b"".join(struct.pack(">hhh", e, -4, 2) for e in (5, 10, 15)))
    if at < 0: raise SystemExit("make_nm_slots: the derived entries' table isn't in the No Mercy ROM")
    out = []
    while True:
        e, to, step = struct.unpack_from(">hhh", nm_rom, at)
        if e == -1: return out
        if to <= 0: out.append((e, max(1, -to), step))
        at += 6

def make():
    R = Roms()
    rv, wt, nm = R.rom("revenge"), R.rom("worldtour"), R.rom("nomercy")
    if rv is None or wt is None or nm is None: raise SystemExit("make_nm_slots: the Revenge, World Tour and No Mercy ROMs are needed")
    W = json.load(open(MOVES, encoding="utf-8"))["worldtour"]
    num = lambda s: int(s, 16) if isinstance(s, str) else s
    trv = [struct.unpack_from(">h", rv, RV_CODE_TO_LIST + 2 * i)[0] for i in range(RV_CODES)] + [RV_PLACES]
    ovl = num(W["overlay_b_rom"]) - num(W["overlay_b_ram"])
    nslots = W["slots"]
    twt = [struct.unpack_from(">h", wt, ovl + num(W["code_to_list"]) + 2 * i)[0] for i in range(nslots)] + [W["list_entries"]]
    pos = {int(k): v for k, v in json.load(open(POSITIONS))["positions"].items()}
    code_of = lambda q: max(i for i in range(RV_CODES) if trv[i] <= q)
    rvmap = {}
    for s, (q, ex, n) in sorted(pos.items()):
        r = code_of(q); rvmap[s] = (r, q - trv[r], "position")
    exact_at = collections.defaultdict(list)
    for s, (q, ex, n) in pos.items():
        if ex > 0: exact_at[q].append(s)
    for e, n, st in derived_table(nm):
        if e not in pos: continue
        q = pos[e][0]
        if q >= trv[RV_BLOCK0 - 1]: continue
        c = code_of(q)
        if q != trv[c]: continue
        if pos[e][1] == 0 and any(s != e for s in exact_at.get(q, ())): continue
        for k in range(1, n + 1):
            ck = c + k
            if ck >= RV_BLOCK0: break
            if any(s != e for qq in range(trv[ck], trv[ck + 1]) for s in exact_at.get(qq, ())): break
            if e + k not in rvmap: rvmap[e + k] = (ck, 0, "step %d of %d" % (k, e))
    sm = json.load(open(SLOT_MAP, encoding="utf-8"))["slots"]
    inv = collections.defaultdict(list)
    for x in sm:
        if x.get("rv") is not None: inv[x["rv"]].append(x)
    fed = collections.defaultdict(list)
    for s, (r, off, how) in sorted(rvmap.items()): fed[r].append(s)
    out = {}
    for s, (r, off, how) in sorted(rvmap.items()):
        ws = inv.get(r, [])
        second = [x["wt"] for x in ws if x.get("nm") == "second"]
        first = [x["wt"] for x in ws if x.get("nm") != "second"]
        order = sorted(fed[r])
        w = second[0] if second and len(order) > 1 and s == order[1] else (first[0] if first else None)
        if w is None or off >= twt[w + 1] - twt[w] or twt[w + 1] < twt[w]: continue
        out[str(s)] = [w, off, r, how]
    about = ("For each No Mercy moveset slot, the World Tour slot (and offset in its list run) a World Tour man's move for it "
             "is read from: [World Tour slot, offset, Revenge code, how]. Made by make_nm_slots.py from the Revenge handler's "
             "frozen positions (No Mercy slot -> Revenge list place), No Mercy's derived entries, Revenge's code-to-list table "
             "and slot_map.json. Slot numbers and offsets only. A slot not listed has no World Tour place: the style fallback.")
    return {"about": about, "slots": out}

if __name__ == "__main__":
    j = make()
    text = json.dumps(j, indent=1) + "\n"
    if "--check" in sys.argv:
        same = open(OUT, encoding="utf-8").read() == text
        print("nm_slots.json: %s (%d slots)" % ("SAME" if same else "DIFFERENT", len(j["slots"])))
        sys.exit(0 if same else 1)
    open(OUT, "w", encoding="utf-8", newline="\n").write(text)
    print("%s: %d No Mercy slots with a World Tour place" % (OUT, len(j["slots"])))
