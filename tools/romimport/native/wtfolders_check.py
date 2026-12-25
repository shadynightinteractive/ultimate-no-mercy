"""wtfolders_check.py (worldtour, 2026-12-01): World Tour's men as the exe's importer makes them (ri_cli wtfolders:
ri_wtimport.cpp) against the Python reference (tools\handlers\handlers\worldtour\game.py with the Revenge handler's model
steps, tools\romimport\wtmodels.py, his moves by tools\romimport\wtmoves.py), file for file, byte for byte: each man's model\
(model.json and its files), photo.bin, moves.json and wrestler.json (his theme's choice in "source"."theme", his "moveset").

His theme files (theme.bin / theme.meta): the Python reference's VADPCM encoder is the N64 SDK's tools (mod\gen\vadpcm.py), which
need WSL; the C++ encoder and the theme makers it runs (Revenge's song: revenge_theme_files, Redux's: redux_theme_files, a bank
sound: bank_sound_folder) are proved by their own checks (vadpcm_check, revplay_check, wmmedia_check). Here: each man's theme
files are the ones his plan names -- the same bytes for every man with the same plan, and for a Revenge song the same bytes
ri_cli theme <song> makes.

The reference runs from the ROMs alone: No Mercy's files (the hands, the photo's renderer) from the No Mercy ROM, and -- when the
WrestleMania 2000 ROM is there, as the exe asks for it -- WrestleMania 2000's finger picture from its own model build
(tools\romimport\wmmodels.py, Jeff Jarrett's costume 0: what gen\wmport.py's capture holds).

    python tools/romimport/native/wtfolders_check.py --ri <ri_cli.exe> --roms <the roms folder> --out <scratch folder>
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
    """the Python's folders: <out>\<sid>\model\, photo.bin, moves.json, wrestler.json"""
    import json
    import mipsemu, wmport as W, wtmodels as WM
    from handlers.worldtour import game as G
    from handlers.aki import model as M, photo as PH
    nm = R.files("nomercy")
    W.nmf = nm                                                   # (the cartridge's files: from the ROM, as the exe reads them)
    PH._NM["f"] = nm
    if R.rom("wm2000"):
        import wmmodels
        S = wmmodels.select_built(R); base = wmmodels.match_base(R, S)
        jj = wmmodels.load_match(base, R.files("wm2000"), [(0x406, 0)], [wmmodels.participant(S, 0x406, 0)], swap=29)
        W.ensure_capture = lambda k, c: jj if (k, c) == (29, 0) else None
    rom = R.rom("worldtour"); F = R.files("worldtour"); img = WM.match_image(rom)
    rev = G.revenge_names(R) if R.rom("revenge") is not None else None
    import wtmoves
    _, _, moves = wtmoves.build(R, set(only) or None)             # (his moves.json and "moveset": the first start's maker's)
    lines, plans = [], {}
    for e in G.roster(rom):
        if only and e["sid"] not in only: continue
        got = []
        for c in range(4):
            k = min(c, mipsemu.Emu(img).call(0x8000B950, [e["code"]]) - 1)
            got.append(WM.capture(*WM.load(img, F, e["code"], k)))
        report = []
        descs, pool = G.build_model(e["sid"], got, report, F, woman=e["woman"])
        d = os.path.join(out, e["sid"]); os.makedirs(d, exist_ok=True)
        M.write(d, descs, pool)
        ph, how = PH.photo_from_pool(descs[0], pool)
        open(os.path.join(d, "photo.bin"), "wb").write(ph)
        plan = G.theme_plan(e, R, rev)
        plans[e["sid"]] = plan
        mv = moves[e["sid"]]
        open(os.path.join(d, "moves.json"), "w", encoding="utf-8", newline="\n").write(mv["moves_json"])
        with open(os.path.join(d, "wrestler.json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(G.wrestler_json(e, R, plan["text"], mv["moveset"]), f, indent=1)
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
    if R.rom("worldtour") is None: sys.exit("worldtour: not found")
    # the roster: names, string IDs, size (worldtour/game.py lines against ri_cli wtroster)
    from handlers.worldtour import game as G
    os.makedirs(a.out, exist_ok=True)
    p = os.path.join(a.out, "wtroster.txt")
    r = subprocess.run([a.ri, "wtroster", a.roms, p], capture_output=True, text=True)
    if r.returncode: sys.exit("ri_cli failed: %s" % (r.stderr or r.stdout).strip()[-400:])
    made = open(p, encoding="utf-8").read().splitlines(); os.remove(p)
    ref = G.lines(R.rom("worldtour"))
    rbad = [i for i in range(max(len(ref), len(made))) if i >= len(ref) or i >= len(made) or ref[i] != made[i]]
    print("worldtour roster: %d men, %d lines the same, %d different" % (len(ref), len(ref) - len(rbad), len(rbad)))
    for i in rbad[:5]: print("    py:", ref[i] if i < len(ref) else "-", "\n    ri:", made[i] if i < len(made) else "-")
    py, nat = os.path.join(a.out, "py"), os.path.join(a.out, "native")
    for d in (py, nat):
        if os.path.exists(d): shutil.rmtree(d)
    _, plans = reference(R, py, set(a.only))
    r = subprocess.run([a.ri, "wtfolders", a.roms, SRC, nat] + a.only, capture_output=True, text=True)
    if r.returncode: sys.exit("ri_cli failed: %s" % (r.stderr or r.stdout).strip()[-400:])
    # the theme files: the ones each man's plan names (see the notes above)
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
    print("worldtour themes: %s; %d wrong %s" % (", ".join("%s %s x%d" % (k, "-" if s is None else hex(s), n)
                                                            for (k, s), n in sorted(kinds.items(), key=str)), len(tbad), tbad[:5]))
    same, diff, only = compare(py, nat)
    print("worldtour folders: %d files the same, %d different, %d on one side only" % (same, len(diff), len(only)))
    for x in (diff + only)[:15]: print("   ", x)
    if not a.keep:
        for d in (py, nat): shutil.rmtree(d, ignore_errors=True)
    sys.exit(1 if diff or only or not same or rbad or tbad else 0)


if __name__ == "__main__":
    main()
