"""roster97_check.py (worldtour, 2026-12-01): AKI's 1997 engine's roster records as the exe's importer reads them (ri_cli
roster97: ri_aki97.cpp) against the Python reference (tools\\handlers\\handlers\\aki\\roster97.py), byte for byte.

    python tools/romimport/native/roster97_check.py --ri <ri_cli.exe> --roms <the roms folder> --out <scratch folder> [<game> ...]

Games: worldtour and vpw64 by default. One line a game; exit 1 when anything differs."""
import argparse, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), "handlers"))
from roms import Roms
from handlers.aki import roster97


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ri", required=True); ap.add_argument("--roms", required=True); ap.add_argument("--out", required=True)
    ap.add_argument("games", nargs="*", default=["worldtour", "vpw64"])
    a = ap.parse_args()
    R = Roms(a.roms)
    os.makedirs(a.out, exist_ok=True)
    bad = 0
    for g in a.games:
        rom = R.rom(g)
        if rom is None:
            print("%-10s NOT FOUND" % g); bad += 1; continue
        ref = "".join(l + "\n" for l in roster97.lines(rom, g)).encode()
        p = os.path.join(a.out, "roster97_%s.txt" % g)
        r = subprocess.run([a.ri, "roster97", a.roms, g, p], capture_output=True, text=True)
        if r.returncode:
            print("%-10s ri_cli failed: %s" % (g, (r.stderr or r.stdout).strip()[-300:])); bad += 1; continue
        made = open(p, "rb").read()
        ok = made == ref
        if not ok: bad += 1
        print("%-10s %s: %d records" % (g, "SAME" if ok else "DIFFERENT", ref.count(b"\n")))
        os.remove(p)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
