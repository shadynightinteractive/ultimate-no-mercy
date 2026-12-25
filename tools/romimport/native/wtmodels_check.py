"""wtmodels_check.py (worldtour, 2026-12-01): World Tour's own model build as the exe's importer runs it (ri_cli wtloads:
ri_models.cpp wt_load, ri_mips.cpp with the long-long hooks) against the Python reference (tools\\romimport\\wtmodels.py,
mipsemu.py), for every man of World Tour's roster and every costume: the RAM after the build (all 8 MB) and the loaders' calls,
compared by SHA-1.

    python tools/romimport/native/wtmodels_check.py --ri <ri_cli.exe> --roms <the roms folder> --out <scratch folder>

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
    rom = R.rom("worldtour")
    if rom is None: sys.exit("worldtour: not found")
    F = R.files("worldtour"); img = WM.match_image(rom)
    import mipsemu
    ref = []
    for r in roster97.records(rom, "worldtour"):
        code = r[1] << 8 | r[2]
        for c in range(mipsemu.Emu(img).call(0x8000B950, [code])):
            ram, calls = WM.load(img, F, code, c)
            ref.append("%X %d %s %s\n" % (code, c, hashlib.sha1(ram).hexdigest(), hashlib.sha1(WM.calls_text(calls).encode()).hexdigest()))
    os.makedirs(a.out, exist_ok=True)
    p = os.path.join(a.out, "wtloads.txt")
    r = subprocess.run([a.ri, "wtloads", a.roms, p], capture_output=True, text=True)
    if r.returncode: sys.exit("ri_cli failed: %s" % (r.stderr or r.stdout).strip()[-300:])
    made = open(p).read().splitlines(True)
    os.remove(p)
    diff = [i for i in range(max(len(ref), len(made))) if i >= len(ref) or i >= len(made) or ref[i] != made[i]]
    print("worldtour models: %d built, %d the same, %d different" % (len(ref), len(ref) - len(diff), len(diff)))
    for i in diff[:10]: print("   ", (ref[i] if i < len(ref) else "-").strip(), "|", (made[i] if i < len(made) else "-").strip())
    sys.exit(1 if diff else 0)


if __name__ == "__main__":
    main()
