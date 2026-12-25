"""vpw64models_check.py (2026-12-03): Virtual Pro Wrestling 64's own model build as the exe's importer runs it
(ri_cli vpw64loads: ri_models.cpp vpw64_load) against the Python reference (tools\\romimport\\wtmodels.py vpw64_load),
for all 99 wrestlers x 4 costumes = 396 builds: RAM (8 MB) and loader calls compared by SHA-1.

    python tools/romimport/native/vpw64models_check.py --ri <ri_cli.exe> --roms <the roms folder> --out <scratch folder>

Exit 1 when anything differs."""
import argparse, hashlib, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), "handlers"))
from roms import Roms
import wtmodels as WM
from handlers.aki import roster97


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ri", required=True); ap.add_argument("--roms", required=True); ap.add_argument("--out", required=True)
    a = ap.parse_args()
    R = Roms(a.roms)
    rom = R.rom("vpw64")
    if rom is None: sys.exit("vpw64: not found")
    F = R.files("vpw64"); img = WM.vpw64_match_image(rom)
    ref = []
    for r in roster97.records(rom, "vpw64"):
        code = r[1] << 8 | r[2]
        for c in range(4):
            ram, calls = WM.vpw64_load(img, F, code, c)
            ref.append("%X %d %s %s\n" % (code, c, hashlib.sha1(ram).hexdigest(), hashlib.sha1(WM.calls_text(calls).encode()).hexdigest()))
    os.makedirs(a.out, exist_ok=True)
    p = os.path.join(a.out, "vpw64loads.txt")
    r = subprocess.run([a.ri, "vpw64loads", a.roms, p], capture_output=True, text=True)
    if r.returncode: sys.exit("ri_cli failed: %s" % (r.stderr or r.stdout).strip()[-300:])
    made = open(p).read().splitlines(True)
    os.remove(p)
    diff = [i for i in range(max(len(ref), len(made))) if i >= len(ref) or i >= len(made) or ref[i] != made[i]]
    print("vpw64 models: %d built, %d the same, %d different" % (len(ref), len(ref) - len(diff), len(diff)))
    for i in diff[:10]: print("   ", (ref[i] if i < len(ref) else "-").strip(), "|", (made[i] if i < len(made) else "-").strip())
    sys.exit(1 if diff else 0)


if __name__ == "__main__":
    main()
