"""vpw2folders_check.py (2026-12-03): Virtual Pro Wrestling 2's 98 wrestlers as the exe's importer makes them
(ri_cli vpw2folders: ri_vpw2import.cpp vpw2_folders) against the Python reference (handlers\\vpw2\\game.py, vpw2models.py,
vpw2moves.py), file for file, byte for byte: each wrestler's model\\, photo.bin, moves.json, wrestler.json, and theme
verification.

    python tools/romimport/native/vpw2folders_check.py --ri <ri_cli.exe> --roms <the roms folder> --out <scratch folder>
           [--only <sid> ...] [--keep]

Exit 1 when anything differs."""
import argparse, filecmp, os, shutil, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROMIMPORT = os.path.dirname(HERE)
SRC = os.path.dirname(os.path.dirname(ROMIMPORT))
for p in (ROMIMPORT, os.path.join(SRC, "tools", "handlers"), os.path.join(SRC, "rig", "harness"), os.path.join(SRC, "mod", "gen"),
          os.path.join(SRC, "tools", "romrender")):
    sys.path.insert(0, p)


def reference(R, out, only):
    import json
    import wmport as W, vpw2models as VM, vpw2moves
    from handlers.worldtour import game as WG
    from handlers.vpw2 import game as G
    from handlers.aki import model as M, photo as PH
    nm = R.files("nomercy")
    W.nmf = nm
    PH._NM["f"] = nm
    rom = R.rom("vpw2"); F = R.files("vpw2"); f6b = G.patched_f6b(rom, F); sel = VM.select_built(rom, F, f6b_ovr=f6b)
    rev = WG.revenge_names(R) if R.rom("revenge") is not None else None
    _, _, moves = vpw2moves.build(R, set(only) or None)
    lines, plans = [], {}
    for e in G.roster(rom, F):
        if only and e["sid"] not in only: continue
        caps, scales = [], []
        for c in range(4):
            ram = VM.load(sel, F, e["gid"], c, f6b_ovr=f6b)
            caps.append(VM.capture(ram, 0))
            scales.append(VM.scale_of(ram, 0))
        report = []
        descs, pool = G.build_model(rom, F, nm, caps, e, report)
        d = os.path.join(out, e["sid"]); os.makedirs(d, exist_ok=True)
        M.write(d, descs, pool)
        ph, _ = PH.photo_from_pool(descs[0], pool)
        open(os.path.join(d, "photo.bin"), "wb").write(ph)
        plan = G.theme_plan(e, R, rev)
        plans[e["sid"]] = plan
        mv = moves[e["sid"]]
        open(os.path.join(d, "moves.json"), "w", encoding="utf-8", newline="\n").write(mv["moves_json"])
        with open(os.path.join(d, "wrestler.json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(G.wrestler_json(e, R, scales, plan["text"], mv["moveset"]), f, indent=1)
        lines.append("%s: %s" % (e["sid"], " | ".join(report) or "-"))
    return lines, plans


def compare(a, b):
    same, diff, only = 0, [], []
    for root, _, fs in os.walk(a):
        for f in fs:
            rel = os.path.relpath(os.path.join(root, f), a); q = os.path.join(b, rel)
            if not os.path.exists(q): only.append("(python only) " + rel)
            elif filecmp.cmp(os.path.join(a, rel), q, shallow=False): same += 1
            else: diff.append(rel)
    for root, _, fs in os.walk(b):
        for f in fs:
            rel = os.path.relpath(os.path.join(root, f), b)
            if not os.path.exists(os.path.join(a, rel)): only.append("(native only) " + rel)
    return same, diff, only


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ri", required=True); ap.add_argument("--roms", required=True); ap.add_argument("--out", required=True)
    ap.add_argument("--only", nargs="*", default=[]); ap.add_argument("--keep", action="store_true")
    a = ap.parse_args()
    from roms import Roms
    R = Roms(a.roms)
    if R.rom("vpw2") is None: sys.exit("vpw2: not found")
    from handlers.vpw2 import game as G
    os.makedirs(a.out, exist_ok=True)
    p = os.path.join(a.out, "vpw2roster.txt")
    r = subprocess.run([a.ri, "vpw2roster", a.roms, SRC, p], capture_output=True, text=True)
    if r.returncode: sys.exit("ri_cli failed: %s" % (r.stderr or r.stdout).strip()[-400:])
    made = open(p, encoding="utf-8").read().splitlines(); os.remove(p)
    ref = G.lines(R.rom("vpw2"), R.files("vpw2"))
    rbad = [i for i in range(max(len(ref), len(made))) if i >= len(ref) or i >= len(made) or ref[i] != made[i]]
    print("vpw2 roster: %d wrestlers, %d lines the same, %d different" % (len(ref), len(ref) - len(rbad), len(rbad)))
    for i in rbad[:5]: print("    py:", ref[i] if i < len(ref) else "-", "\n    ri:", made[i] if i < len(made) else "-")
    py, nat = os.path.join(a.out, "py"), os.path.join(a.out, "native")
    for d in (py, nat):
        if os.path.exists(d): shutil.rmtree(d)
    _, plans = reference(R, py, set(a.only))
    r = subprocess.run([a.ri, "vpw2folders", a.roms, SRC, nat] + a.only, capture_output=True, text=True)
    if r.returncode: sys.exit("ri_cli failed: %s" % (r.stderr or r.stdout).strip()[-400:])
    tbad, by_plan, kinds = [], {}, {}
    for sid, plan in plans.items():
        key = (plan["kind"], plan["song"]); kinds[key] = kinds.get(key, 0) + 1
        got = tuple(open(os.path.join(nat, sid, f), "rb").read() if os.path.exists(os.path.join(nat, sid, f)) else None
                    for f in ("theme.bin", "theme.meta"))
        if None in got or not got[0]: tbad.append(sid); continue
        if by_plan.setdefault(key, got) != got: tbad.append(sid)
        for f in ("theme.bin", "theme.meta"): os.remove(os.path.join(nat, sid, f))
    for (kind, song), got in by_plan.items():
        if kind != "revenge": continue
        t = os.path.join(a.out, "theme_%03x" % song); os.makedirs(t, exist_ok=True)
        r = subprocess.run([a.ri, "theme", a.roms, "%04x" % song, t], capture_output=True, text=True)
        if r.returncode or (open(os.path.join(t, "theme.bin"), "rb").read(), open(os.path.join(t, "theme.meta"), "rb").read()) != got:
            tbad.append("Revenge song 0x%03X" % song)
        shutil.rmtree(t, ignore_errors=True)
    print("vpw2 themes: %s; %d wrong %s" % (", ".join("%s %s x%d" % (k, "-" if s is None else hex(s), n)
                                                        for (k, s), n in sorted(kinds.items(), key=str)), len(tbad), tbad[:5]))
    same, diff, only = compare(py, nat)
    print("vpw2 folders: %d files the same, %d different, %d on one side only" % (same, len(diff), len(only)))
    for x in (diff + only)[:15]: print("   ", x)
    if not a.keep:
        for d in (py, nat): shutil.rmtree(d, ignore_errors=True)
    sys.exit(1 if diff or only or not same or rbad or tbad else 0)


if __name__ == "__main__":
    main()
