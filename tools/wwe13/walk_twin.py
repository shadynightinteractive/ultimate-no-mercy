"""The twin check of a folder arena's own walk (exe src/main/wwe13/wwe13_walk.cpp, wwe13scale 2026-11-30): the Python it ports
-- mod gen/arenas_collide.py (result_of) and the ringstage part of gen/arenas_walls.py (rs_path_door, rs_floors, rs_crash_target,
the arrival) -- run on the same triangles, its walk put as the exe puts it, and the two compared. The triangles and the exe's
walk come from its test tool (src/main/wwe13/test/wwe13_walk_test.cpp), made from the player's own disc.

usage: walk_twin.py <tris.json> <walk.json>      exit 0: the same, number for number
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "mod", "gen"))

import arenas_collide as ac  # noqa: E402
import arenas_walls as aw    # noqa: E402


def walk_of(tris):
    p = tris["params"]
    mouth, aisle, door_line, door_id = p[0], p[1], p[2], p[3]
    x_max = p[4] if len(p) > 4 else 0
    ac.MOUTH_Z, ac.AISLE_X, ac.DOOR_LINE = mouth, aisle, door_line
    ac.X0, ac.X1 = (-x_max, x_max) if x_max > 0 else (-2400, 2400)
    st = [tuple(tuple(p) for p in t) for t in tris["set"]]
    cr = [tuple(tuple(p) for p in t) for t in tris["crowd"]]
    res = ac.result_of(st, cr)
    n = next((k for k, v in aw.DOOR_ID.items() if v == door_id), 10) if door_id else 10
    ws, door_at = aw.rs_path_door(res, n)
    res["door_at"] = door_at
    fl = aw.rs_floors(res)
    z_end = min([o["z0"] for o in fl if abs(o["x0"] + o["x1"]) <= 400] or [res["bbox"][3] + 200])
    arrive = (door_at[0], door_at[1] - 60) if door_at else (0, res["bbox"][3] - 80)
    q = aw.rs_crash_target(res)
    g = res["grid"]
    cells = [255 if h is None else max(0, min(254, (h + 1) // 2)) for row in g["cells"] for h in row]
    return {"version": 1, "mouth_z": mouth, "aisle_x": aisle, "door_line": door_line, "door_id": door_id, "front": res["front"],
            "crowd_z": int(res["crowd_z"]), "crowd_y": int(res["crowd_y"]),
            "grid": {"x0": g["x0"], "z0": g["z0"], "w": g["w"], "h": g["h"], "cells": cells},
            "path": [[a[0], a[1], b[0], b[1], 2 if door else crash] for a, b, crash, door in ws],
            "props": [[[w["a"][0], w["a"][1], w["b"][0], w["b"][1]] for w in p] for p in res["props"]],
            "floors": [[o["x0"], o["x1"], o["z0"], o["z1"], o["y0"], o["y1"]] for o in fl],
            "floor_end": z_end, "arrive": list(arrive), "crash_test": list(q)}


def main():
    tris = json.load(open(sys.argv[1]))
    exe = json.load(open(sys.argv[2]))
    py = json.loads(json.dumps(walk_of(tris)))
    bad = [k for k in sorted(set(py) | set(exe)) if py.get(k) != exe.get(k)]
    for k in bad:
        print("DIFFERENT %s:\n  python %s\n  exe    %s" % (k, json.dumps(py.get(k))[:300], json.dumps(exe.get(k))[:300]))
    print("%s: %d triangles, %d crowd; walk path %d walls, %d props, grid %dx%d, front %d" % (
        "THE SAME" if not bad else "NOT THE SAME", len(tris["set"]), len(tris["crowd"]), len(py["path"]), len(py["props"]),
        py["grid"]["w"], py["grid"]["h"], py["front"]))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
