"""vpw2models_check.py (2026-12-03): Virtual Pro Wrestling 2's own model build as the exe's importer runs it
(ri_cli vpw2loads: ri_models.cpp vpw2_select_built + vpw2_load) against the Python reference (tools\\romimport\\vpw2models.py),
for all 98 wrestlers x 4 costumes = 392 builds: full 8 MB RAM compared by SHA-1.

    python tools/romimport/native/vpw2models_check.py --ri <ri_cli.exe> --roms <the roms folder> --out <scratch folder>

Exit 1 when anything differs."""
import argparse, hashlib, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from roms import Roms
import vpw2models as VM


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ri", required=True); ap.add_argument("--roms", required=True); ap.add_argument("--out", required=True)
    a = ap.parse_args()
    R = Roms(a.roms)
    rom = R.rom("vpw2")
    if rom is None: sys.exit("vpw2: not found")
    F = R.files("vpw2")
    sel = VM.select_built(rom, F)
    ref = []
    for gid in VM.roster_gids(rom):
        for c in range(4):
            ram = VM.load(sel, F, gid, c)
            ref.append("%04X %d %s\n" % (gid, c, hashlib.sha1(ram).hexdigest()))
    os.makedirs(a.out, exist_ok=True)
    p = os.path.join(a.out, "vpw2loads.txt")
    r = subprocess.run([a.ri, "vpw2loads", a.roms, p], capture_output=True, text=True)
    if r.returncode: sys.exit("ri_cli failed: %s" % (r.stderr or r.stdout).strip()[-300:])
    made = open(p).read().splitlines(True)
    os.remove(p)
    diff = [i for i in range(max(len(ref), len(made))) if i >= len(ref) or i >= len(made) or ref[i] != made[i]]
    print("vpw2 models: %d built, %d the same, %d different" % (len(ref), len(ref) - len(diff), len(diff)))
    for i in diff[:10]: print("   ", (ref[i] if i < len(ref) else "-").strip(), "|", (made[i] if i < len(made) else "-").strip())
    sys.exit(1 if diff else 0)


if __name__ == "__main__":
    main()
