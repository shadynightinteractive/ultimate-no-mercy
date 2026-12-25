"""roster97.py (worldtour, 2026-12-01): the roster of AKI's 1997 engine -- WCW vs. nWo: World Tour and Virtual Pro Wrestling 64
(the same engine apart from addresses) -- read from the ROM. Shared by both games' handlers; the C++ twin is the exe importer's
ri_aki97.cpp (aki97_roster), the same records in the same order, the same lines (tools\\romimport\\native\\roster97_check.py).

Where it is: static data of the main segment (ROM 0x1000 -> RAM 0x80000400, up to the file data). The game keeps a table of
groups, 16 bytes each: a pointer to a list of record pointers, the list's count, then a pointer and count of the group's teams
(not read here). A record is 24 bytes:
    u16 number, u8 group, u8 row in the group, u8 code, u8 class (5 / 6), u16 (1),
    then 4 pointers to text: his name (with the select screen's marks), his profile, his height, his weight.
A man can be listed in more than one group (World Tour's cruiserweights' list repeats men of the federations): each record is
read once, in the order the groups first list it.

Text is as the ROM has it (bytes up to the first 0): World Tour's is latin-1 with Revenge's marks (<> the short name, {} only in
it) and JIS row-1 marks (0xA1C7 = ', 0xA1C9 = "); Virtual Pro Wrestling 64's is EUC-JP. Turning it into names is the handlers'.

    python -m handlers.aki.roster97 <game> [<roms folder>]      (from tools\\handlers) prints the lines"""
import os, struct, sys

# game -> the group table's RAM address and its groups (measured once per game: the table's entries up to the first that
# isn't a list of records; World Tour's sixth is its cruiserweights' list, Virtual Pro Wrestling 64's eleven its federations)
GAMES = {
    "worldtour": dict(groups=0x800372C8, count=6),
    "vpw64": dict(groups=0x80048C9C, count=11),
}
MAIN_ROM, MAIN_RAM = 0x1000, 0x80000400


def main_segment(rom, game):
    """the main segment's bytes, from ROM 0x1000 up to the file data (romtable.GAMES' base)"""
    from . import romtable
    return rom[MAIN_ROM:romtable.GAMES[game][2]]


def records(rom, game):
    """[(number, group, row, code, class, word, name, profile, height, weight)] -- the text as bytes"""
    seg = main_segment(rom, game)
    def at(a):
        o = a - MAIN_RAM
        if not 0 <= o < len(seg): raise ValueError("0x%08X is outside %s's main segment" % (a, game))
        return o
    r32 = lambda a: struct.unpack_from(">I", seg, at(a))[0]
    def text(a):
        o = at(a); e = seg.index(b"\0", o)
        return seg[o:e]
    g = GAMES[game]
    seen, out = set(), []
    for i in range(g["count"]):
        lst, n = r32(g["groups"] + 16 * i), r32(g["groups"] + 16 * i + 4)
        for k in range(n):
            rec = r32(lst + 4 * k)
            if rec in seen: continue
            seen.add(rec)
            number, group, row, code, cls, word = struct.unpack_from(">HBBBBH", seg, at(rec))
            out.append((number, group, row, code, cls, word) + tuple(text(r32(rec + 8 + 4 * t)) for t in range(4)))
    return out


def lines(rom, game):
    """the records as text lines (the twin's form): numbers in decimal, the texts in hex"""
    return ["%d\t%d\t%d\t%d\t%d\t%d\t%s\t%s\t%s\t%s" % (r[:6] + tuple(t.hex() for t in r[6:])) for r in records(rom, game)]


if __name__ == "__main__":
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..", "romimport"))   # (roms.py)
    from roms import Roms
    rom = Roms(sys.argv[2] if len(sys.argv) > 2 else None).rom(sys.argv[1])
    if rom is None: sys.exit("%s: not found" % sys.argv[1])
    sys.stdout.write("".join(l + "\n" for l in lines(rom, sys.argv[1])))
