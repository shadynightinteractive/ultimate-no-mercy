#!/usr/bin/env python3
"""The commentary's two move tables, made from the game's own move lists (No Mercy (USA) (Rev 1), files 0x4B7A-0x4C01:
the lists the move menus show). Every move of the game is in one of them, with its number and its name, so nothing is left out.

    python -I move_table.py <No Mercy ROM> <lines recipe dir> <native_comm_moves.inc> [--check]

  moves_refs.tsv         (in the recipe dir) the move's number (id / 10), the file and the offset of its 0-ended name:
                         references into the player's own ROM; no name is stored (packbuild/comm_moves.cpp reads them).
  native_comm_moves.inc  the class of each move (kCommMoveClass): what kind of moment it is for the commentary.

--check writes nothing and says what would change.

A list file: the number of its records, then per record a flag byte, 4 bytes, two animation numbers (u16), the move's
id (u16, all big-endian) and its 0-ended name.

The classes follow the name (cls below, first written in mod/gen/mkcommmoves.py); a move in one of the top-rope lists is
AERIAL.
"""
import os, re, struct, sys

TABLE, FILES, BASE = 0x16C31D8, 19459, 0x1BD150
LISTS = range(0x4B7A, 0x4C02)
TOP_ROPE_LISTS = range(0x4BD9, 0x4BDC)          # the attacks from the top rope: on a standing man, on one lying down (two)
CLASS_ROWS = 6554
CLASSES = ["NONE", "STRIKE", "STRIKE_BIG", "GRAPPLE", "BIG_MOVE", "SUBMISSION", "AERIAL", "TAUNT", "REVERSAL",
           "FINISHER", "DROP", "OUTSIDE"]


def lzss(src, n):
    out, ring, r, i, flags = bytearray(), bytearray(0x1000), 0xFEE, 4, 0
    while len(out) < n and i < len(src):
        flags >>= 1
        if not flags & 0x100:
            flags = src[i] | 0xFF00
            i += 1
        if flags & 1:
            if i >= len(src): break
            c = src[i]; i += 1
            out.append(c); ring[r] = c; r = (r + 1) & 0xFFF
        else:
            if i + 1 >= len(src): break
            lo, hi = src[i], src[i + 1]; i += 2
            pos = lo | (hi & 0xF0) << 4
            for k in range((hi & 0xF) + 3):
                c = ring[(pos + k) & 0xFFF]
                out.append(c); ring[r] = c; r = (r + 1) & 0xFFF
    return bytes(out[:n])


class Rom:
    def __init__(self, path):
        b = open(path, "rb").read()
        if b[:2] == b"\x37\x80":
            s = bytearray(b); s[0::2], s[1::2] = b[1::2], b[0::2]; b = bytes(s)
        assert b[:4] == b"\x80\x37\x12\x40", "not a .z64 / .v64 ROM"
        self.b = b

    def file(self, i):
        a, e = struct.unpack_from(">II", self.b, TABLE + 4 * (i - 1))
        raw = self.b[(a & ~1) + BASE:(e & ~1) + BASE]
        if a & 1 and len(raw) >= 4:
            n = struct.unpack_from(">I", raw)[0]
            if n < 0x400000: raw = lzss(raw, n)
        return raw


def read_lists(rom):
    """{move number: (name, list file, offset of the name)}, and the numbers of the moves in the top-rope lists"""
    moves, top = {}, set()
    for f in LISTS:
        d = rom.file(f)
        if len(d) < 12: continue
        o = 1
        for _ in range(d[0]):
            ident = struct.unpack_from(">H", d, o + 9)[0]
            end = d.index(b"\0", o + 11)
            name = d[o + 11:end]
            if ident % 10 == 0 and ident < 65530:
                if f in TOP_ROPE_LISTS: top.add(ident // 10)
                moves.setdefault(ident // 10, (name, f, o + 11))
            o = end + 1
    return moves, top


def real_name(name):
    """a name the player can see: not a developer's placeholder, nor one left in Japanese"""
    try: s = name.decode("ascii")
    except UnicodeDecodeError: return None
    if not s.strip() or "none ok" in s or re.search(r"\[.*\]|Special (Back )?Grapple|Special Back|^rev \d", s): return None
    s = s.replace("(( no name OK ))", "").strip()
    return s or None


FINISHERS = {
    "Stone Cold Stunner", "Rockbottom", "People's Elbow", "Pedigree", "Tombstone Piledriver", "Last Ride",
    "Chokeslam from Hell", "Huge Chokeslam", "Mandible Claw", "Sweet Chin Music", "Sharpshooter",
    "Crippler Crossface", "Walls of Jericho", "X Factor", "Twist of Fate", "Diamond Dust", "Dominator",
    "Doomsday Device", "Shake Rattle and Roll", "Rikishi Banzai Drop", "Rikishi Driver", "Olympic Slam",
    "Ankle Lock", "Tazzmission", "Rings of Saturn", "Death Valley Driver", "Impaler", "Fire Thunder Driver",
    "Emerald Fusion", "Burning Hammer", "The Morality Check", "Mac Stunner", "FameAsser", "Spinning Torture Rack",
    "Boss Man Slam", "Bradshaw Hammer", "Downward Spiral", "Rios Driver", "Six Seconds Magic", "Sky High",
    "Pump Handle Slam", "Kohya-Otoshi", "Insider Edge", "Austin Elbow Drop", "Vince Elbow Drop",
    "Figure 4 Leg Lock", "Jack Hammer", "Faarooq Spinebuster", "Rock Spinebuster", "Spiral Bomb",
    "Pimp Lariat", "Buchanan Stomp", "Undertaker's Pin", "Tiger Driver", "Shouda 01", "Tazzplex",
    "Senton Splash 03", "Swinging Chokeslam", "Superkick", "Dudley Death Drop(3D)", "Clothesline from Hell",
}
TAUNTS = {"Al", "Angle", "Austin", "Benoit", "Brisco", "Buchanan", "Buh Buh", "Cactus", "Christian", "Chyna",
          "Crash", "D'lo", "D-Von", "DX", "Debra", "Dude", "Dudleyz", "Edge", "Edge & Christian",
          "GENERIC", "Gangrel", "Godfather", "Guerrero", "HBK", "Hardcore", "Hardyz", "Hebner", "Jeff",
          "Jericho", "Kane", "Linda", "Lita", "Malenko", "Mankind", "Mr. Ass", "Patterson", "Radicalz",
          "Rikishi", "Rios", "Road Dogg", "Rock", "Saturn", "Scotty", "Scotty WORM", "Sexay", "Shamrock", "Shane", "Taka",
          "Tazz", "Terri", "Too Cool", "Triple H", "Undertaker", "Venis", "Vince", "Women", "X-Pac",
          "PAngle", "PCartwheel"}


def cls(name, top_rope):
    if not name or name in ("None", "NONE", "'wA", "fAl", "RUN", "Roll", "Throw", "Headstand", "Cartwheel",
                            "Sling Over Opponent", "Fake Diving Attack", "Tumbling Side Flip 01", "Tumbling Side Flip 02"):
        return "NONE"
    base = re.sub(r" ?\d+$", "", name).strip()
    if re.match(r"^[0R]?Taunt", name) or base in TAUNTS: return "TAUNT"
    if name in FINISHERS or base in FINISHERS: return "FINISHER"
    n = name.lower()
    if "counter" in n or "reversal" in n: return "REVERSAL"
    if "to outside" in n or "suicide dive" in n or "baseball slide" in n or "through ropes" in n or "over ropes" in n:
        return "OUTSIDE"
    if top_rope or re.search(r"moonsault|diving|3rd rope|2nd rope|missile|senton|flying body press|springboa|asai|praying|"
                 r"super (hurricane|powerbomb|snap|back drop|dragon|shoulder|knee|belly|ddt|rb|brainbuster|death|tazzplex|german)|"
                 r"superplex|(misty|reverse) frankensteiner|walk on the rope|corkscrew|tumbling|vaulting|"
                 r"slingshot|climb up|old man flop|flip splash|backflip splash", n): return "AERIAL"
    if re.search(r"(?<!b)lock|hold|clutch|crab|sleeper|stretch|claw|crossface|choke$|naked choke|guillotine choke|"
                 r"deathlock|cloverleaf|^stf$|bearhug|neck crank|neck wrench|triangle|armbar|wishbone|"
                 r"face twist|mission|chin breaker|strangle", n):
        if not re.search(r"^foot choke|^stomp and", n): return "SUBMISSION"
    if re.search(r"elbow drop|leg drop|knee drop|stomp|splash|headbutt to groin|groin knee|falling headbutt|"
                 r"jumping shoulder drop|hip press|body press drop", n):
        return "STRIKE" if re.search(r"mudhole|stomp and choke", n) else "DROP"
    if re.search(r"suplex|slam|ddt|powerbomb|piledriver|driver|breaker|spinebuster|bulldog|facebuster|buster|"
                 r"sto\b|samoan|fallaway|jack ?hammer|tiger|falcon|electric chair|manhattan|snowplow|bomb|"
                 r"rana|torture rack|military press|back drop|neck drop|face crusher|jawbreaker|tazzplex|"
                 r"dragonsteiner|frankensteiner|big swing|pancake|cannon ball|full nelson|fisherman|northern lights|t-bone|capture|"
                 r"chokeslam|choke lift|chokelift|gordbuster|ganso|kohya|screwdriver|tilt a whirl|impaler|"
                 r"spiral|neck breaker|hammer|rack em up|sky high|clinching|atomic drop", n): return "BIG_MOVE"
    if re.search(r"clothesline|lariat|big boot|yakuza|dropkick|spear|shoulder block|body attack|heel kick|"
                 r"wheel kick|roundhouse|running|jumping|flying|haymaker|axe kick|spinning|big kick|"
                 r"strong kick|super knee|knee attack|crescent|body tackle|hard attack|sliding attack|kitchen sink|high front kick|"
                 r"boot to face|bicycle|enzuigiri|cocky kick|censor kick|somersault|high kick|3 point|"
                 r"european uppercut|forearm smash|sumo attack|cyclone|burning combo|mu-ken", n): return "STRIKE_BIG"
    if re.search(r"punch|jab|kick|chop|slap|elbow|knee|stomp|uppercut|forearm|head ?butt|eye|club|thrust|rake|flury|foot choke|"
                 r"low blow|combination|blow|palm|strike|hook|gouge|smash|thump|mini|shin", n): return "STRIKE"
    return "GRAPPLE"


def main():
    args = [a for a in sys.argv[1:] if a != "--check"]
    check = "--check" in sys.argv
    rom, recipe, inc = Rom(args[0]), args[1], args[2]
    moves, top = read_lists(rom)
    refs_path = os.path.join(recipe, "moves_refs.tsv")

    old_refs = open(refs_path, encoding="utf-8", newline="").read()
    nl = "\r\n" if "\r\n" in old_refs else "\n"
    head, rows = [], {}
    for line in old_refs.splitlines():
        if line.startswith("#"): head.append(line)
        elif line.strip(): rows[int(line.split("\t")[0])] = tuple(int(x) for x in line.split("\t")[1:3])
    old_inc = open(inc, encoding="utf-8", newline="").read()
    a, z = old_inc.index("= {") + 3, old_inc.index("};")
    table = [int(x) for x in re.findall(r"\d+", old_inc[a:z])]
    assert len(table) == CLASS_ROWS

    def text(f, o):
        d = rom.file(f) if f not in cache else cache[f]
        cache[f] = d
        return d[o:d.index(b"\0", o)]
    cache, added, changed = {}, [], []
    for k, (name, f, o) in sorted(moves.items()):
        if k in rows:                                   # known already: its name must be the list's (less a placeholder)
            assert name.endswith(text(*rows[k])), (k, text(*rows[k]), name)
            c = CLASSES.index(cls(real_name(name), k in top))
            if c != table[k]:
                changed.append((k, name.decode("ascii", "replace"), CLASSES[table[k]], CLASSES[c]))
                table[k] = c
            continue
        shown = real_name(name)
        if shown is None: continue
        rows[k] = (f, o + name.decode("ascii").index(shown))
        assert text(*rows[k]).decode("ascii").strip() == shown
        table[k] = CLASSES.index(cls(shown, k in top))
        added.append((k, shown, CLASSES[table[k]]))
    print("moves in the game's lists %d, already in the table %d, added %d, class changed %d" %
          (len(moves), len(rows) - len(added), len(added), len(changed)))
    for x in changed: print("  %d\t%s\t%s -> %s" % x)
    for k, n, c in added: print("  %d\t%s\t%s" % (k, n, c))
    if check: return
    body = "".join("%d\t%d\t%d%s" % (k, f, o, nl) for k, (f, o) in sorted(rows.items()))
    open(refs_path, "w", encoding="utf-8", newline="").write("".join(h + nl for h in head) + body)
    inl = "\r\n" if "\r\n" in old_inc else "\n"
    vals = inl + "".join("    " + ",".join(map(str, table[i:i + 40])) + "," + inl for i in range(0, CLASS_ROWS, 40))
    new = old_inc[:a] + vals + old_inc[z:]
    new = new.replace("generated by gen/mkcommmoves.py", "generated by tools/commentary/move_table.py")
    open(inc, "w", encoding="utf-8", newline="").write(new)


if __name__ == "__main__":
    main()
