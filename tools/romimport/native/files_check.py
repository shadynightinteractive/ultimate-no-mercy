"""files_check.py (worldtour, 2026-12-01): a game's AKI files as the exe's importer reads them (ri_cli files) against the
Python reference (roms.py RomFiles), every file, byte for byte.

    python tools/romimport/native/files_check.py --ri <ri_cli.exe> --roms <the roms folder> --out <scratch folder> <game> [<game> ...]

Prints one line a game (files compared, how many differ or are missing on either side); exit 1 when anything differs. Nothing
is kept: the C++ side's files are written into <out>\<game> and removed again after the comparison."""
import argparse, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from roms import Roms


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ri", required=True); ap.add_argument("--roms", required=True); ap.add_argument("--out", required=True)
    ap.add_argument("games", nargs="+")
    a = ap.parse_args()
    R = Roms(a.roms)
    bad = 0
    for g in a.games:
        F = R.files(g)
        if F is None:
            print("%-10s NOT FOUND in %s" % (g, a.roms)); bad += 1; continue
        d = os.path.join(a.out, g)
        shutil.rmtree(d, ignore_errors=True)
        r = subprocess.run([a.ri, "files", a.roms, g, d], capture_output=True, text=True)
        if r.returncode:
            print("%-10s ri_cli failed: %s" % (g, (r.stderr or r.stdout).strip()[-300:])); bad += 1; continue
        n = same = diff = 0
        missing = []
        for f in range(1, F.count() + 1):
            b = F(f)
            p = os.path.join(d, "%04x.bin" % f)
            if b is None:
                if os.path.exists(p): missing.append("extra %04x" % f)
                continue
            n += 1
            if not os.path.exists(p): missing.append("missing %04x" % f); continue
            if open(p, "rb").read() == b: same += 1
            else: diff += 1
        extra = len(os.listdir(d)) - (same + diff)
        ok = diff == 0 and not missing and extra == 0
        if not ok: bad += 1
        print("%-10s %s: %d files, %d the same, %d different, %s%s" % (g, "SAME" if ok else "DIFFERENT", n, same, diff,
              "%d missing/extra" % len(missing) if missing else "none missing", ", %d unexpected" % extra if extra else ""))
        shutil.rmtree(d, ignore_errors=True)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
