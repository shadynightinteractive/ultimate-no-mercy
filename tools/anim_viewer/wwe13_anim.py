"""Exact WWE '13 (Yuke's YANM / YOBJ) reference animation decoder mapped to AKI 19-bone space.

Strictly for developer / Animation Inspector visual comparison and quantitative accuracy
scoring (Side-by-Side & Overlap modes). Never required by Ultimate No Mercy at runtime.

Reads from local extracted WWE '13 m.pac / ch100.pac (and caches the tiny ~20 KB JSON
skeleton + extracted YANM tracks in private/wwe13_anim_cache/ for instant <15 ms startup).
"""
from __future__ import annotations

import json
import math
import os
import struct
import sys
from pathlib import Path
from typing import Dict, List, Optional, Tuple

import numpy as np

from aki_anim import (
    AkiAnimation,
    AkiKeyframe,
    EvaluatedPose,
    mat_to_aki_euler,
)

REPO_ROOT = Path(__file__).resolve().parent.parent.parent
W13_TOOLS_DIR = REPO_ROOT / "tools" / "wwe13"
if str(W13_TOOLS_DIR) not in sys.path:
    sys.path.insert(0, str(W13_TOOLS_DIR))

K_ROT4000 = 2.0 * math.pi / 256.0
K_ROT1000 = K_ROT4000 / 36.0
W13_TO_AKI_SCALE = 0.94  # Exact standing height/pelvis calibration (92.5cm -> ~87u, ankles @ +13u above roof)

# Default locations for local developer WWE '13 extracted files + fast local cache
_W13_EXTRACT = Path(os.environ.get("UNM_WWE13_EXTRACT", str(REPO_ROOT.parent / "wwe13_extract")))
DEFAULT_CACHE_DIR = Path(os.environ.get("UNM_ANIM_CACHE", str(REPO_ROOT.parent / "wwe13_anim_cache")))
DEFAULT_MPAC_CANDIDATES = [
    _W13_EXTRACT / "DATA" / "files" / "pac" / "m.pac",
]
DEFAULT_CH100_CANDIDATES = [
    _W13_EXTRACT / "DATA" / "files" / "pac" / "ch" / "ch100.pac",
]

# Reference specs:
#   (anim_id, title, category, epac_tag, epac_name, pach_id, mot_id, sub_id, partner_sub_id,
#    start_f, end_f, roof_y_up_cm, wall_z_cm, ref_preset, mirror_z_align, floor_align)
W13_REFERENCE_SPECS = [
    (
        "w13_01671_mount",
        "WWE '13: 01671 HIAC Mount Roof (f78..117)",
        "WWE '13 Reference",
        "MOT1", "M008", 16, "01671", "00000000", None,
        78, 117, 600.0, -100.0, "hiac_mount", False, False,
    ),
    (
        "w13_01671_full",
        "WWE '13: 01671 HIAC Full Climb (f0..117)",
        "WWE '13 Reference",
        "MOT1", "M008", 16, "01671", "00000000", None,
        0, 117, 600.0, -100.0, "hiac_mount", False, False,
    ),
    (
        "w13_01671_attach",
        "WWE '13: 01671 HIAC Attach Wall (f0..22)",
        "WWE '13 Reference",
        "MOT1", "M008", 16, "01671", "00000000", None,
        0, 22, 0.0, -100.0, "hiac_attach", False, False,
    ),
    (
        "w13_01672_dismount",
        "WWE '13: 01672 HIAC Dismount Edge (f0..35)",
        "WWE '13 Reference",
        "MOT1", "M008", 16, "01672", "00000000", None,
        0, 35, 0.0, -56.0, "hiac_mount", True, False,
    ),
    (
        "w13_01672_detach",
        "WWE '13: 01672 HIAC Detach / Drop Off Wall (f30..50)",
        "WWE '13 Reference",
        "MOT1", "M008", 16, "01672", "00000000", None,
        30, 50, 0.0, -56.0, "hiac_attach", True, False,
    ),
    (
        "w13_01672_full",
        "WWE '13: 01672 HIAC Full Climb Down (f0..50)",
        "WWE '13 Reference",
        "MOT1", "M008", 16, "01672", "00000000", None,
        0, 50, 0.0, -56.0, "hiac_mount", True, False,
    ),
    (
        "w13_01532_cagetop",
        "WWE '13: 01532 Steel Cage Mount Top (f0..31)",
        "WWE '13 Reference",
        "MOT1", "M008", 15, "01532", "00000000", None,
        0, 31, 100.0, -40.0, "hiac_mount", False, False,
    ),
    # ---- WWE '13 OMG! Hell in a Cell Wall Break Animations (MVMT / CELL pach 603, Attacker + Victim) ----
    (
        "w13_60300_cell_omg_1",
        "WWE '13 OMG! Cell Wall Break 1 (60300 — Attacker + Victim)",
        "WWE '13 HIAC OMG! Wall Break",
        "MVMT", "CELL", 603, "60300", "00010000", "00010001",
        0, 82, 0.0, 20.0, "hiac_wall_crash", False, True,
    ),
    (
        "w13_60301_cell_omg_2",
        "WWE '13 OMG! Cell Wall Break 2 (60301 — Attacker + Victim)",
        "WWE '13 HIAC OMG! Wall Break",
        "MVMT", "CELL", 603, "60301", "00010000", "00010001",
        0, 100, 0.0, 20.0, "hiac_wall_crash", False, True,
    ),
    (
        "w13_60302_cell_omg_3",
        "WWE '13 OMG! Cell Wall Break 3 (60302 — Attacker + Victim)",
        "WWE '13 HIAC OMG! Wall Break",
        "MVMT", "CELL", 603, "60302", "00010000", "00010001",
        0, 97, 0.0, 20.0, "hiac_wall_crash", False, True,
    ),
    (
        "w13_60303_cell_omg_4",
        "WWE '13 OMG! Cell Wall Break 4 (60303 — Attacker + Victim)",
        "WWE '13 HIAC OMG! Wall Break",
        "MVMT", "CELL", 603, "60303", "00010000", "00010001",
        0, 63, 0.0, 20.0, "hiac_wall_crash", False, True,
    ),
    (
        "w13_60304_cell_omg_5",
        "WWE '13 OMG! Cell Wall Break 5 (60304 — Attacker + Victim)",
        "WWE '13 HIAC OMG! Wall Break",
        "MVMT", "CELL", 603, "60304", "00010000", "00010001",
        0, 75, 0.0, 20.0, "hiac_wall_crash", False, True,
    ),
    # ---- WWE '13 & WWE '12 HIAC Roof-Hole Dropdown & Roof-Break Animations (MOT1 / M008 pach 16) ----
    (
        "w13_01681_roof_hole_voluntary_drop",
        "WWE '12/'13: 01681/00000000 Voluntary Roof-Hole Feet-First Drop",
        "WWE '13 HIAC Roof Drop",
        "MOT1", "M008", 16, "01681", "00000000", None,
        0, 11, 0.0, 0.0, "hiac_roof_hole", False, False,
    ),
    (
        "w13_01681_roof_hole_voluntary_land",
        "WWE '12/'13: 01681/01120000 Voluntary Roof-Hole Ring Landing & Stand-Up",
        "WWE '13 HIAC Roof Drop",
        "MOT1", "M008", 16, "01681", "01120000", None,
        0, 8, 0.0, 0.0, "hiac_roof_hole", False, False,
    ),
    (
        "w13_01672_roof_hole_climbdown",
        "WWE '12/'13: 01672 Voluntary Roof-Hole Climb-Down & Drop (Exact Brock Video Match)",
        "WWE '13 HIAC Roof Drop",
        "MOT1", "M008", 16, "01672", "00000000", None,
        0, 50, 0.0, 0.0, "hiac_roof_hole", False, False,
    ),
    (
        "w13_01697_roof_hole_dropdown",
        "WWE '13: 01697 Roof-Hole Panel Collapse Rim-Catch & Drop (Standing -> Feet)",
        "WWE '13 HIAC Roof Drop",
        "MOT1", "M008", 16, "01697", "00000000", None,
        0, 65, 0.0, 0.0, "hiac_roof_hole", False, False,
    ),
    (
        "w13_01695_roof_hole_hang_drop",
        "WWE '13: 01695 Roof-Hole Panel Collapse Rim-Catch & Drop (Supine -> Feet)",
        "WWE '13 HIAC Roof Drop",
        "MOT1", "M008", 16, "01695", "00000000", None,
        0, 64, 0.0, 0.0, "hiac_roof_hole", False, False,
    ),
    (
        "w13_01696_roof_hole_prone_hang_drop",
        "WWE '13: 01696 Roof-Hole Panel Collapse Rim-Catch & Drop (Prone -> Feet)",
        "WWE '13 HIAC Roof Drop",
        "MOT1", "M008", 16, "01696", "00000000", None,
        0, 64, 0.0, 0.0, "hiac_roof_hole", False, False,
    ),
    (
        "w13_01673_roof_crash_through",
        "WWE '12/'13: 01673 Crash Through Roof Hole into Ring (Supine)",
        "WWE '13 HIAC Roof Drop",
        "MOT1", "M008", 16, "01673", "00000000", None,
        0, 63, 0.0, 0.0, "hiac_roof_hole", False, False,
    ),
    (
        "w13_01674_roof_2man_crash",
        "WWE '12/'13: 01674 Two-Man Crash Through Roof Hole (Attacker + Victim)",
        "WWE '13 HIAC Roof Drop",
        "MOT1", "M008", 16, "01674", "00000000", "00000001",
        0, 63, 0.0, 0.0, "hiac_roof_hole", False, False,
    ),
    (
        "w13_01689_roof_hole_fall_back",
        "WWE '13: 01689 Standing Fall Backwards Through Roof Hole (Supine)",
        "WWE '13 HIAC Roof Drop",
        "MOT1", "M008", 16, "01689", "00000000", None,
        0, 45, 0.0, 0.0, "hiac_roof_hole", False, False,
    ),
    (
        "w13_01690_roof_hole_tumble_fwd",
        "WWE '13: 01690 Standing Tumble Forward Through Roof Hole (Supine)",
        "WWE '13 HIAC Roof Drop",
        "MOT1", "M008", 16, "01690", "00000000", None,
        0, 75, 0.0, 0.0, "hiac_roof_hole", False, False,
    ),
    (
        "w13_01691_roof_hole_supine_drop",
        "WWE '13: 01691 Supine Drop Straight Through Roof Hole",
        "WWE '13 HIAC Roof Drop",
        "MOT1", "M008", 16, "01691", "00000000", None,
        0, 60, 0.0, 0.0, "hiac_roof_hole", False, False,
    ),
    (
        "w13_01692_roof_hole_prone_drop",
        "WWE '13: 01692 Prone Drop Straight Through Roof Hole",
        "WWE '13 HIAC Roof Drop",
        "MOT1", "M008", 16, "01692", "00000000", None,
        0, 60, 0.0, 0.0, "hiac_roof_hole", False, False,
    ),
    # ---- WWE '13 HIAC Thrown Off The Cell Animations (MVMT / CELL pach 603, Attacker + Victim) ----
    (
        "w13_60350_throw_off_1",
        "WWE '13: 60350 Throw Off Cell #1 (High Lift / AA — Attacker + Victim)",
        "WWE '13 HIAC Throw Off Cell",
        "MVMT", "CELL", 603, "60350", "00000000", "00000001",
        0, 93, 0.0, 0.0, "hiac_throw_off", False, False,
    ),
    (
        "w13_60351_throw_off_2",
        "WWE '13: 60351 Throw Off Cell #2 (Chokeslam Toss — Attacker + Victim)",
        "WWE '13 HIAC Throw Off Cell",
        "MVMT", "CELL", 603, "60351", "00000000", "00000001",
        0, 69, 0.0, 0.0, "hiac_throw_off", False, False,
    ),
    (
        "w13_60352_throw_off_3",
        "WWE '13: 60352 Throw Off Cell #3 (Carry & Hurl — Attacker + Victim)",
        "WWE '13 HIAC Throw Off Cell",
        "MVMT", "CELL", 603, "60352", "00000000", "00000001",
        0, 137, 0.0, 0.0, "hiac_throw_off", False, False,
    ),
    (
        "w13_60353_throw_off_4",
        "WWE '13: 60353 Throw Off Cell #4 (Classic Shove / Toss — Attacker + Victim)",
        "WWE '13 HIAC Throw Off Cell",
        "MVMT", "CELL", 603, "60353", "00000000", "00000001",
        0, 53, 0.0, 0.0, "hiac_throw_off", False, False,
    ),
    (
        "w13_60354_throw_off_5",
        "WWE '13: 60354 Throw Off Cell #5 (Powerbomb Off — Attacker + Victim)",
        "WWE '13 HIAC Throw Off Cell",
        "MVMT", "CELL", 603, "60354", "00000000", "00000001",
        0, 125, 0.0, 0.0, "hiac_throw_off", False, False,
    ),
    (
        "w13_60355_throw_off_6",
        "WWE '13: 60355 Throw Off Cell #6 (Strike / Boot Off — Attacker + Victim)",
        "WWE '13 HIAC Throw Off Cell",
        "MVMT", "CELL", 603, "60355", "00000000", "00000001",
        0, 61, 0.0, 0.0, "hiac_throw_off", False, False,
    ),
    # ---- WWE '13 Barricade / Over-Top / Crowd Throw Candidates (Paired Attacker + Victim) ----
    (
        "w13_05900_barricade_throw",
        "WWE '13: 05900 Floor Throw Over Barrier (Attacker + Victim)",
        "WWE '13 Barricade / Over-Top",
        "MOT1", "M007", 59, "05900", "00000000", "00000001",
        0, 27, 0.0, -40.0, "barricade", False, True,
    ),
    (
        "w13_00813_barricade_flip",
        "WWE '13: 00813 High-Arc Flip Over Barrier (Attacker + Victim)",
        "WWE '13 Barricade / Over-Top",
        "MOT1", "M008", 8, "00813", "00010001", "00010000",
        0, 29, 0.0, 20.0, "barricade", False, True,
    ),
    (
        "w13_00905_barricade_tumble",
        "WWE '13: 00905 Tumble Flip Over Barrier (Attacker + Victim)",
        "WWE '13 Barricade / Over-Top",
        "MOT1", "M008", 9, "00905", "00000001", "00000000",
        0, 35, 0.0, -20.0, "barricade", False, True,
    ),
    (
        "w13_01285_vault",
        "WWE '13: 01285 Athletic Barricade Vault / Leap (Solo)",
        "WWE '13 Barricade / Over-Top",
        "MOT1", "M008", 12, "01285", "00000000", None,
        0, 27, 0.0, -140.0, "barricade", False, True,
    ),
    (
        "w13_05800_omg_launch",
        "WWE '13: 05800 High-Arc Launch Throw (Attacker + Victim)",
        "WWE '13 Barricade / Over-Top",
        "MOT1", "M007", 58, "05800", "00000000", "00000001",
        0, 29, 0.0, -140.0, "barricade", False, True,
    ),
    (
        "w13_05803_omg_crash",
        "WWE '13: 05803 Big Throw / Crash (Attacker + Victim)",
        "WWE '13 Barricade / Over-Top",
        "MOT1", "M007", 58, "05803", "00000000", "00000001",
        0, 71, 0.0, -140.0, "barricade", False, True,
    ),
    (
        "w13_60001_rumb_elim",
        "WWE '13: 60001 Over-Top Elimination 1 (Attacker + Victim)",
        "WWE '13 Barricade / Over-Top",
        "MVMT", "RUMB", 600, "60001", "00000000", "00000001",
        0, 46, 0.0, 80.0, "barricade", False, True,
    ),
    (
        "w13_60003_rumb_elim",
        "WWE '13: 60003 Over-Top Elimination 2 (Attacker + Victim)",
        "WWE '13 Barricade / Over-Top",
        "MVMT", "RUMB", 600, "60003", "00000000", "00000001",
        0, 45, 0.0, 80.0, "barricade", False, True,
    ),
    (
        "w13_60009_rumb_elim",
        "WWE '13: 60009 Over-Top Elimination 3 (Attacker + Victim)",
        "WWE '13 Barricade / Over-Top",
        "MVMT", "RUMB", 600, "60009", "00000000", "00000001",
        0, 39, 0.0, 80.0, "barricade", False, True,
    ),
    (
        "w13_60014_rumb_elim",
        "WWE '13: 60014 Over-Top Elimination 4 (Attacker + Victim)",
        "WWE '13 Barricade / Over-Top",
        "MVMT", "RUMB", 600, "60014", "00000000", "00000001",
        0, 55, 0.0, 80.0, "barricade", False, True,
    ),
    (
        "w13_60017_rumb_elim",
        "WWE '13: 60017 Over-Top Elimination 5 (Attacker + Victim)",
        "WWE '13 Barricade / Over-Top",
        "MVMT", "RUMB", 600, "60017", "00000000", "00000001",
        0, 44, 0.0, 50.0, "barricade", False, True,
    ),
]


def _yhash(name: str) -> int:
    h = 0
    for c in name.encode("latin1"):
        h = (((h << 7) | (h >> 25)) & 0xFFFFFFFF) ^ c
    return h


def _fp16_to_f32(u: int) -> float:
    sign = -1.0 if (u & 0x8000) else 1.0
    exp = (u >> 10) & 31
    mant = u & 0x3FF
    if exp == 0:
        return 0.0
    return sign * (2.0 ** (exp - 15)) * (1.0 + mant / 1024.0)


def _q_mul(a: Tuple[float, float, float, float], b: Tuple[float, float, float, float]) -> Tuple[float, float, float, float]:
    ax, ay, az, aw = a
    bx, by, bz, bw = b
    return (
        aw * bx + ax * bw + ay * bz - az * by,
        aw * by - ax * bz + ay * bw + az * bx,
        aw * bz + ax * by - ay * bx + az * bw,
        aw * bw - ax * bx - ay * by - az * bz,
    )


def _q_norm(q: Tuple[float, float, float, float]) -> Tuple[float, float, float, float]:
    n = math.sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3])
    if n < 1e-8:
        return (0.0, 0.0, 0.0, 1.0)
    return (q[0] / n, q[1] / n, q[2] / n, q[3] / n)


def _q_slerp(a: Tuple[float, float, float, float], b: Tuple[float, float, float, float], t: float) -> Tuple[float, float, float, float]:
    dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3]
    if dot < 0.0:
        b = (-b[0], -b[1], -b[2], -b[3])
        dot = -dot
    if dot > 0.9995:
        return _q_norm((a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]), a[2] + t * (b[2] - a[2]), a[3] + t * (b[3] - a[3])))
    th = math.acos(min(1.0, max(-1.0, dot)))
    st = math.sin(th)
    w0 = math.sin((1.0 - t) * th) / st
    w1 = math.sin(t * th) / st
    return (a[0] * w0 + b[0] * w1, a[1] * w0 + b[1] * w1, a[2] * w0 + b[2] * w1, a[3] * w0 + b[3] * w1)


def _q_axis(axis: int, ang: float) -> Tuple[float, float, float, float]:
    s = math.sin(ang * 0.5)
    c = math.cos(ang * 0.5)
    if axis == 0:
        return (s, 0.0, 0.0, c)
    if axis == 1:
        return (0.0, s, 0.0, c)
    return (0.0, 0.0, s, c)


def _q_euler_zyx(rx: float, ry: float, rz: float) -> Tuple[float, float, float, float]:
    return _q_mul(_q_mul(_q_axis(2, rz), _q_axis(1, ry)), _q_axis(0, rx))


def _q_to_mat3(q: Tuple[float, float, float, float]) -> np.ndarray:
    x, y, z, w = q
    return np.array([
        [1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y - z * w),       2.0 * (x * z + y * w)],
        [2.0 * (x * y + z * w),       1.0 - 2.0 * (x * x + z * z), 2.0 * (y * z - x * w)],
        [2.0 * (x * z - y * w),       2.0 * (y * z + x * w),       1.0 - 2.0 * (x * x + y * y)],
    ], dtype=np.float64)


def _mat3_euler_zyx(rx: float, ry: float, rz: float) -> np.ndarray:
    sx, cx = math.sin(rx), math.cos(rx)
    sy, cy = math.sin(ry), math.cos(ry)
    sz, cz = math.sin(rz), math.cos(rz)
    Rx = np.array([[1, 0, 0], [0, cx, -sx], [0, sx, cx]], dtype=np.float64)
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]], dtype=np.float64)
    Rz = np.array([[cz, -sz, 0], [sz, cz, 0], [0, 0, 1]], dtype=np.float64)
    return Rz @ Ry @ Rx


def _parse_yanm(y: bytes) -> Tuple[Dict[int, dict], int]:
    """Decode WWE '13 YANM binary tracks including exact 0x0001 leg IK / knee-bend tracks."""
    assert y[:4] == b"YANM", "Invalid YANM header"
    body = y[8:]
    tracks: Dict[int, dict] = {}
    p = 0x10
    max_t = 0
    while p + 8 <= len(body):
        fl, rsz, bh = struct.unpack_from(">HHI", body, p)
        if fl == 0 or rsz < 8 or p + rsz > len(body):
            break
        q = p + 8
        tr = {"fl": fl, "rot": None, "rot_fine": None, "rot_1ax": None, "ik_leg": None, "pos": None}
        if fl & 0x8000:
            q += 0x24 if (fl & 0x0020) else 0x18
        if fl & 0x4000:
            off_k, cnt_k = struct.unpack_from(">II", body, q)
            q += 16 if (fl & 4) else 8
            keys = []
            t = 0
            for i in range(cnt_k):
                rx, ry, rz, dt = struct.unpack_from(">bbbB", body, off_k + i * 4)
                t += dt
                keys.append((t, _q_euler_zyx(rx * K_ROT4000, ry * K_ROT4000, rz * K_ROT4000)))
            tr["rot"] = keys
            max_t = max(max_t, t)
        if fl & 0x2000:
            q += 16 if (fl & 4) else 8
        if fl & 0x1000:
            off_k, cnt_k = struct.unpack_from(">II", body, q)
            q += 16 if (fl & 4) else 8
            keys = []
            t = 0
            for i in range(cnt_k):
                rx, ry, rz, dt = struct.unpack_from(">bbbB", body, off_k + i * 4)
                t += dt
                keys.append((t, _q_euler_zyx(rx * K_ROT1000, ry * K_ROT1000, rz * K_ROT1000)))
            tr["rot_fine"] = keys
            max_t = max(max_t, t)
        if fl & 0x0800:
            off_k, cnt_k, axis = struct.unpack_from(">IHH", body, q)
            q += 16 if (fl & 4) else 8
            keys = []
            t = 0
            for i in range(cnt_k):
                a, dt = struct.unpack_from(">bB", body, off_k + i * 2)
                t += dt
                keys.append((t, a * K_ROT4000))
            tr["rot_1ax"] = (axis, keys)
            max_t = max(max_t, t)
        if fl & 0x0400:
            q += 16 if (fl & 4) else 8
        if fl & 0x0200:
            q += 16 if (fl & 4) else 8
        if fl & 0x0100:
            off_k, cnt_k, sc, bx, by, bz = struct.unpack_from(">IIffff", body, q)
            q += 0x20 if (fl & 4) else 0x18
            keys = []
            ix = iy = iz = 0
            t = 0
            if sc < 1e-7 or cnt_k == 0:
                keys.append((0, (bx, by, bz)))
            else:
                for i in range(cnt_k):
                    dx, dy, dz, dt = struct.unpack_from(">hhhH", body, off_k + i * 8)
                    t += dt
                    ix += dx
                    iy += dy
                    iz += dz
                    keys.append((t, (bx + ix * sc, by + iy * sc, bz + iz * sc)))
            tr["pos"] = keys
            max_t = max(max_t, t)
        if fl & 0x0010:
            q += 16 if (fl & 4) else 8
        if fl & 0x0008:
            q += 16 if (fl & 4) else 8
        if fl & 0x0004:
            q += 8
        if fl & 0x0001:
            # Leg IK track: 16B fp16 (offset[4], scale[4]) followed by cnt_k keys:
            #   - subfl & 0x0008 == 0: 8-bit keys  (5B/key): [dt, x, y, z, bend]
            #   - subfl & 0x0008 != 0: 12-bit keys (7B/key): [dt, x_hi, y_hi, z_hi, b_hi, (x_lo<<4)|y_lo, (z_lo<<4)|b_lo]
            #     (used on large vertical drops such as all 6 Throw Off Cell victim animations 60350..60355!)
            _subfl, cnt_k, off_k = struct.unpack_from(">HHI", body, q)
            ofs = [_fp16_to_f32(struct.unpack_from(">H", body, off_k + 2 * k)[0]) for k in range(4)]
            scl = [_fp16_to_f32(struct.unpack_from(">H", body, off_k + 8 + 2 * k)[0]) for k in range(4)]
            keys = []
            t = 0
            kp = off_k + 16
            if _subfl & 0x0008:
                for _ in range(cnt_k):
                    dt = body[kp]
                    hi0, hi1, hi2, hi3, lo01, lo23 = body[kp + 1 : kp + 7]
                    v4 = (
                        ((hi0 << 4) | ((lo01 >> 4) & 0xF)) * scl[0] + ofs[0],
                        ((hi1 << 4) | (lo01 & 0xF)) * scl[1] + ofs[1],
                        ((hi2 << 4) | ((lo23 >> 4) & 0xF)) * scl[2] + ofs[2],
                        ((hi3 << 4) | (lo23 & 0xF)) * scl[3] + ofs[3],
                    )
                    t += dt
                    keys.append((t, v4))
                    kp += 7
            else:
                for _ in range(cnt_k):
                    dt = body[kp]
                    v4 = tuple(body[kp + 1 + k] * scl[k] + ofs[k] for k in range(4))
                    t += dt
                    keys.append((t, v4))
                    kp += 5
            tr["ik_leg"] = keys
            max_t = max(max_t, t)

        tracks[bh] = tr
        p += rsz
        if bh == 0x5C7D3444:
            break
    return tracks, max_t


def _eval_quat(keys, f: float) -> Tuple[float, float, float, float]:
    if f <= keys[0][0]:
        return keys[0][1]
    if f >= keys[-1][0]:
        return keys[-1][1]
    for i in range(len(keys) - 1):
        t0, q0 = keys[i]
        t1, q1 = keys[i + 1]
        if t0 <= f <= t1:
            u = (f - t0) / (t1 - t0) if t1 > t0 else 0.0
            return _q_slerp(q0, q1, u)
    return keys[-1][1]


def _eval_scalar(keys, f: float) -> float:
    if f <= keys[0][0]:
        return keys[0][1]
    if f >= keys[-1][0]:
        return keys[-1][1]
    for i in range(len(keys) - 1):
        t0, v0 = keys[i]
        t1, v1 = keys[i + 1]
        if t0 <= f <= t1:
            u = (f - t0) / (t1 - t0) if t1 > t0 else 0.0
            return v0 + u * (v1 - v0)
    return keys[-1][1]


def _eval_vec(keys, f: float) -> Tuple[float, ...]:
    if f <= keys[0][0]:
        return keys[0][1]
    if f >= keys[-1][0]:
        return keys[-1][1]
    for i in range(len(keys) - 1):
        t0, v0 = keys[i]
        t1, v1 = keys[i + 1]
        if t0 <= f <= t1:
            u = (f - t0) / (t1 - t0) if t1 > t0 else 0.0
            return tuple(v0[k] + u * (v1[k] - v0[k]) for k in range(len(v0)))
    return keys[-1][1]


def _v_norm(v: np.ndarray) -> np.ndarray:
    n = float(np.linalg.norm(v))
    return (v / n).astype(np.float32) if n > 1e-6 else np.array([0.0, 1.0, 0.0], dtype=np.float32)


def _mat_from_yz(y_dir: np.ndarray, z_hint: np.ndarray) -> np.ndarray:
    """Build row-vector AKI basis [X_right_or_left, Y_up, Z_fwd] from Y axis and Z hint."""
    y = _v_norm(y_dir)
    x = np.cross(y, z_hint)
    if float(np.linalg.norm(x)) < 1e-4:
        fb = np.array([1.0, 0.0, 0.0], dtype=np.float32) if abs(float(y[0])) < 0.9 else np.array([0.0, 0.0, 1.0], dtype=np.float32)
        x = np.cross(y, fb)
    x = _v_norm(x)
    z = _v_norm(np.cross(x, y))
    return np.stack([x, y, z], axis=0).astype(np.float32)


def _solve_2bone_snap(hip: np.ndarray, knee_fk: np.ndarray, foot_tgt: np.ndarray, L1: float, L2: float) -> Tuple[np.ndarray, np.ndarray]:
    """Snap 2-bone leg onto WWE '13's exact world foot IK target preserving FK knee plane."""
    d = foot_tgt - hip
    dist = float(np.linalg.norm(d))
    min_d = abs(L1 - L2) + 1.0
    max_d = L1 + L2 - 0.1
    if dist < 1e-4:
        return knee_fk, foot_tgt
    dir_ac = d / dist
    dist = max(min_d, min(max_d, dist))
    a = (L1 * L1 + dist * dist - L2 * L2) / (2.0 * dist)
    h = math.sqrt(max(0.0, L1 * L1 - a * a))
    # Knee pole from FK knee position perpendicular to hip->foot axis
    pole = knee_fk - hip
    p_perp = pole - dir_ac * float(np.dot(pole, dir_ac))
    if float(np.linalg.norm(p_perp)) < 1e-4:
        p_perp = np.array([0.0, 0.0, -1.0], dtype=np.float64)
        p_perp = p_perp - dir_ac * float(np.dot(p_perp, dir_ac))
    p_perp = p_perp / max(1e-6, float(np.linalg.norm(p_perp)))
    new_knee = hip + dir_ac * a + p_perp * h
    new_foot = hip + dir_ac * dist
    return new_knee, new_foot


class Wwe13AnimStore:
    """Loads ch100 YOBJ skeleton and decodes WWE '13 YANM animations into AkiAnimation objects."""

    def __init__(self, cache_dir: Path = DEFAULT_CACHE_DIR):
        self.cache_dir = cache_dir
        self.bones: List[dict] = []
        self.name_to_idx: Dict[str, int] = {}
        self.mpac_path: Optional[Path] = next((p for p in DEFAULT_MPAC_CANDIDATES if p.is_file()), None)
        self.ch100_path: Optional[Path] = next((p for p in DEFAULT_CH100_CANDIDATES if p.is_file()), None)
        self._mpac_bytes: Optional[bytes] = None
        self._load_skeleton()

    def _load_skeleton(self) -> None:
        skel_cache = self.cache_dir / "ch100_skeleton.json"
        if skel_cache.is_file():
            self.bones = json.loads(skel_cache.read_text("utf-8"))
        elif self.ch100_path and self.ch100_path.is_file():
            import ypac
            ch = self.ch100_path.read_bytes()
            for _tag, _name, off, sz in ypac.epac(ch):
                body = ch[off : off + sz]
                if body[:4] == b"PACH":
                    for _pid, raw in ypac.pach(body):
                        u, _ = ypac.maybe_unpack(raw)
                        if u[:4] == b"DUMY" and u[0x18:0x1C] == b"YOBJ":
                            B = 0x20
                            nb, boff = struct.unpack_from(">II", u, B + 8)
                            for bi in range(nb):
                                rec = u[B + boff + bi * 0x50 : B + boff + (bi + 1) * 0x50]
                                bn = rec[:16].split(b"\x00", 1)[0].decode("latin1")
                                px, py, pz = struct.unpack_from(">3f", rec, 0x10)
                                rx, ry, rz = struct.unpack_from(">3f", rec, 0x20)
                                parent = struct.unpack_from(">i", rec, 0x30)[0]
                                self.bones.append({
                                    "idx": bi, "name": bn, "hash": _yhash(bn),
                                    "pos": [px, py, pz], "rot": [rx, ry, rz], "parent": parent,
                                })
                            break
                    if self.bones:
                        break
            if self.bones:
                self.cache_dir.mkdir(parents=True, exist_ok=True)
                skel_cache.write_text(json.dumps(self.bones), "utf-8")
        self.name_to_idx = {b["name"]: b["idx"] for b in self.bones}

    def is_available(self) -> bool:
        return bool(self.bones) and (
            (self.cache_dir / "01671.yanm").is_file() or (self.mpac_path is not None and self.mpac_path.is_file())
        )

    def _get_yanm_bytes(self, tag: str, name: str, pid: int, mot_id: str, sub_id: str) -> Optional[bytes]:
        cache_f = self.cache_dir / f"{mot_id}_{sub_id}.yanm"
        if cache_f.is_file():
            return cache_f.read_bytes()
        if sub_id == "00000000":
            legacy_f = self.cache_dir / f"{mot_id}.yanm"
            if legacy_f.is_file():
                return legacy_f.read_bytes()
        if not self.mpac_path or not self.mpac_path.is_file():
            return None
        import ypac
        if self._mpac_bytes is None:
            self._mpac_bytes = self.mpac_path.read_bytes()
        mp = self._mpac_bytes
        for t, nm, off, sz in ypac.epac(mp):
            if (t, nm) == (tag, name):
                for p_id, raw in ypac.pach(mp[off : off + sz]):
                    if p_id != pid:
                        continue
                    u, _ = ypac.maybe_unpack(raw)
                    tsize, _dsize, toff, doff = struct.unpack_from(">4I", u, 0)
                    n = tsize // 40
                    entries = []
                    for i in range(n):
                        e = u[toff + i * 40 : toff + (i + 1) * 40]
                        w0 = struct.unpack_from(">I", e, 0)[0]
                        enm = e[4:36].split(b"\x00", 1)[0].decode("latin1", errors="replace")
                        w9 = struct.unpack_from(">I", e, 36)[0]
                        entries.append((w0, enm, w9))
                    for w0, enm, w9 in entries:
                        if enm == mot_id and (w0 >> 24) != 0xFF:
                            cnt = w0 & 0xFFFF
                            for c in range(cnt):
                                _cw0, cnm, cw9 = entries[w9 + c]
                                if cnm == sub_id:
                                    # Find exact YANM slice length using next entry or end of u
                                    blob = u[doff + cw9 :]
                                    self.cache_dir.mkdir(parents=True, exist_ok=True)
                                    # Trim conservatively to YANM size header if present (word 1 is body len)
                                    ysz = struct.unpack_from(">I", blob, 4)[0] + 8 if len(blob) >= 8 else len(blob)
                                    if 64 <= ysz <= len(blob):
                                        blob = blob[:ysz]
                                    cache_f.write_bytes(blob)
                                    return blob
        return None

    def _eval_w13_world(self, tracks: Dict[int, dict], frame: float) -> Tuple[List[np.ndarray], List[np.ndarray]]:
        world_R: List[np.ndarray] = []
        world_P: List[np.ndarray] = []
        for b in self.bones:
            tr = tracks.get(b["hash"])
            bp = b["pos"]
            if tr and tr["pos"] is not None:
                tx, ty, tz = _eval_vec(tr["pos"], frame)
                lp = np.array([bp[0] + tx, bp[1] + ty, bp[2] + tz], dtype=np.float64)
            else:
                lp = np.array(bp, dtype=np.float64)

            if tr and tr["ik_leg"] is not None:
                # Apply exact +Y knee hinge angle first (refined with 2-bone foot snap below)
                _tx, _ty, _tz, ang = _eval_vec(tr["ik_leg"], frame)
                lR = _q_to_mat3(_q_axis(1, ang))
            elif tr and (tr["rot"] or tr["rot_1ax"]):
                if tr["rot"]:
                    q = _eval_quat(tr["rot"], frame)
                    if tr["rot_fine"]:
                        q = _q_mul(q, _eval_quat(tr["rot_fine"], frame))
                else:
                    ax, ks = tr["rot_1ax"]
                    q = _q_axis(ax, _eval_scalar(ks, frame))
                lR = _q_to_mat3(q)
            else:
                lR = _mat3_euler_zyx(*b["rot"])

            pi = b["parent"]
            if pi < 0:
                world_R.append(lR)
                world_P.append(lp)
            else:
                pR = world_R[pi]
                pP = world_P[pi]
                world_R.append(pR @ lR)
                world_P.append(pP + pR @ lp)

        # Snap Left & Right ankles to WWE '13's exact authored 0x0001 foot IK targets
        # (preserving exact 43.48cm thigh & calf lengths and FK knee plane!)
        for hip_nm, calf_nm, foot_nm, toe_nm in (
            ("Bip L Thigh", "Bip L Calf", "Bip L Foot", "Bip L Toe0"),
            ("Bip R Thigh", "Bip R Calf", "Bip R Foot", "Bip R Toe0"),
        ):
            hi = self.name_to_idx[hip_nm]
            ci = self.name_to_idx[calf_nm]
            fi = self.name_to_idx[foot_nm]
            ti = self.name_to_idx[toe_nm]
            tr = tracks.get(self.bones[ci]["hash"])
            if tr and tr["ik_leg"] is not None:
                tx, ty, tz, _ang = _eval_vec(tr["ik_leg"], frame)
                tgt = np.array([tx, ty, tz], dtype=np.float64)
                old_foot = world_P[fi].copy()
                new_knee, new_foot = _solve_2bone_snap(world_P[hi], world_P[ci], tgt, 43.48, 43.48)
                world_P[ci] = new_knee
                world_P[fi] = new_foot
                world_P[ti] = world_P[ti] + (new_foot - old_foot)

        return world_P, world_R

    def _w13_to_aki_pose(
        self,
        world_P: List[np.ndarray],
        world_R: List[np.ndarray],
        roof_y_up_cm: float,
        wall_z_cm: float,
        x_center_cm: float,
        scale: float = W13_TO_AKI_SCALE,
        flip_z_dir: bool = False,
        y_offset_aki: float = 90.0,
    ) -> EvaluatedPose:
        """Convert WWE '13 world skeleton (Y_down, cm) to AKI 19-bone EvaluatedPose (Y_up)."""
        # Proper rotation diag(-1, -1, +1) preserves right-handedness (det = +1) when converting Y_down -> Y_up!
        # For 01672 (where climbing direction faces +Z or -Z), optional 180-deg Y rotation aligns wall Z=0, roof Z<=0.
        def xform(p: np.ndarray) -> np.ndarray:
            x = -(p[0] - x_center_cm) * scale
            y = ((-p[1]) - roof_y_up_cm) * scale + y_offset_aki
            z = (p[2] - wall_z_cm) * scale
            if flip_z_dir:
                x = -x
                z = -z
            return np.array([x, y, z], dtype=np.float32)

        def pt(nm: str) -> np.ndarray:
            return xform(world_P[self.name_to_idx[nm]])

        joints = np.zeros((20, 3), dtype=np.float32)
        rot_mats = np.zeros((20, 3, 3), dtype=np.float32)
        for i in range(20):
            rot_mats[i] = np.eye(3, dtype=np.float32)

        # Map exact WWE '13 anatomical joints -> AKI 19-bone slots
        p_pelv = pt("Bip Pelvis")
        p_sp0 = pt("Bip Spine")
        p_sp1 = pt("Bip Spine1")
        p_neck = pt("Bip Neck")
        p_head = pt("Bip Head")
        p_lhip = pt("Bip L Thigh")
        p_lknee = pt("Bip L Calf")
        p_lfoot = pt("Bip L Foot")
        p_ltoe = pt("Bip L Toe0")
        p_rhip = pt("Bip R Thigh")
        p_rknee = pt("Bip R Calf")
        p_rfoot = pt("Bip R Foot")
        p_rtoe = pt("Bip R Toe0")
        p_lsh = pt("Bip L UpperArm")
        p_lelb = pt("Bip L Forearm")
        p_lhand = pt("Bip L Hand")
        p_rsh = pt("Bip R UpperArm")
        p_relb = pt("Bip R Forearm")
        p_rhand = pt("Bip R Hand")

        joints[1] = p_pelv
        joints[2] = p_sp0
        joints[3] = p_sp1
        joints[4] = p_neck
        joints[5] = p_head
        joints[7], joints[6], joints[8] = p_lhip, p_lknee, p_lfoot
        joints[14], joints[13], joints[15] = p_rhip, p_rknee, p_rfoot
        joints[12], joints[11], joints[9] = p_lsh, p_lelb, p_lhand
        joints[10] = p_lhand + _v_norm(p_lhand - p_lelb) * 9.0
        joints[19], joints[16], joints[17] = p_rsh, p_relb, p_rhand
        joints[18] = p_rhand + _v_norm(p_rhand - p_relb) * 9.0

        # Compute clean row-vector orientation matrices (AKI convention: row0=local X (toward L), row1=Y up, row2=Z forward)
        # Note: in AKI BONE_OFFS_XY, L_Hip is +X, R_Hip is -X, so (L - R) is local +X, and cross(Y, +X) = -Z?
        # Wait: verify right-handedness! X=(1,0,0), Y=(0,1,0), Z=(0,0,1) -> cross(X, Y) = +Z (forward)!
        # Wait: in _torso_orient(0, 0, 0) (facing -Z): X=(-1,0,0), Y=(0,1,0), Z=(0,0,-1).
        # Let's check: L_Hip is at -X when facing -Z, so (p_lhip - p_rhip) points along (-1,0,0) = X!
        # And cross(X, Y) = cross((-1,0,0), (0,1,0)) = (0,0,-1) = +Z_forward!! YES!!
        def frame_from_xy(x_vec: np.ndarray, y_vec: np.ndarray) -> np.ndarray:
            y = _v_norm(y_vec)
            z = np.cross(x_vec, y)
            if float(np.linalg.norm(z)) < 1e-4:
                z = np.array([0.0, 0.0, -1.0], dtype=np.float32)
            z = _v_norm(z)
            x = _v_norm(np.cross(y, z))
            return np.stack([x, y, z], axis=0).astype(np.float32)

        rot_mats[1] = frame_from_xy(p_lhip - p_rhip, p_sp0 - p_pelv)
        rot_mats[2] = frame_from_xy((p_lhip - p_rhip) * 0.5 + (p_lsh - p_rsh) * 0.5, p_sp1 - p_sp0)
        rot_mats[3] = frame_from_xy(p_lsh - p_rsh, p_neck - p_sp1)
        rot_mats[4] = frame_from_xy(p_lsh - p_rsh, p_head - p_neck)

        # Head forward vector straight from WWE '13's `hana` (nose) bone on `Bip Head`!
        if "hana" in self.name_to_idx:
            p_nose = pt("hana")
            h_fwd = _v_norm(p_nose - p_head)
            h_up = _v_norm(p_head - p_neck)
            h_x = _v_norm(np.cross(h_up, h_fwd))
            h_up = _v_norm(np.cross(h_fwd, h_x))
            rot_mats[5] = np.stack([h_x, h_up, h_fwd], axis=0).astype(np.float32)
        else:
            rot_mats[5] = rot_mats[4]

        # Limb segments (AKI bone local +Y points UP the limb from child to parent, matching _eval_ik_ctrl!)
        def limb_bend(A: np.ndarray, B: np.ndarray, C: np.ndarray, fb: np.ndarray) -> np.ndarray:
            bis = _v_norm(B - A) + _v_norm(B - C)
            return _v_norm(bis) if float(np.linalg.norm(bis)) > 0.15 else _v_norm(fb)

        lk_z = limb_bend(p_lhip, p_lknee, p_lfoot, rot_mats[1][2])
        rk_z = limb_bend(p_rhip, p_rknee, p_rfoot, rot_mats[1][2])
        le_z = -limb_bend(p_lsh, p_lelb, p_lhand, -rot_mats[3][2])
        re_z = -limb_bend(p_rsh, p_relb, p_rhand, -rot_mats[3][2])

        rot_mats[7] = _mat_from_yz(p_lhip - p_lknee, lk_z)
        rot_mats[6] = _mat_from_yz(p_lknee - p_lfoot, lk_z)
        rot_mats[8] = _mat_from_yz(np.array([0, 1, 0], np.float32), _v_norm(p_ltoe - p_lfoot))
        rot_mats[14] = _mat_from_yz(p_rhip - p_rknee, rk_z)
        rot_mats[13] = _mat_from_yz(p_rknee - p_rfoot, rk_z)
        rot_mats[15] = _mat_from_yz(np.array([0, 1, 0], np.float32), _v_norm(p_rtoe - p_rfoot))

        rot_mats[12] = _mat_from_yz(p_lsh - p_lelb, le_z)
        rot_mats[11] = _mat_from_yz(p_lelb - p_lhand, le_z)
        rot_mats[9] = rot_mats[10] = rot_mats[11]
        rot_mats[19] = _mat_from_yz(p_rsh - p_relb, re_z)
        rot_mats[16] = _mat_from_yz(p_relb - p_rhand, re_z)
        rot_mats[17] = rot_mats[18] = rot_mats[16]

        ys = joints[1:20, 1]
        zs = joints[1:20, 2]
        return EvaluatedPose(
            joints=joints,
            rot_mats=rot_mats,
            pelvis=joints[1].copy(),
            min_y=float(ys.min()),
            max_y=float(ys.max()),
            min_z=float(zs.min()),
            max_z=float(zs.max()),
        )

    def load_all_references(self) -> List[AkiAnimation]:
        """Load all configured WWE '13 reference animations as AkiAnimation objects with precomputed exact poses."""
        if not self.is_available():
            return []
        out: List[AkiAnimation] = []
        parsed_cache: Dict[Tuple[str, str], Tuple[Dict[int, dict], int]] = {}

        def get_parsed(tag: str, epac_nm: str, pid: int, mot_id: str, sub_id: str):
            ck = (mot_id, sub_id)
            if ck not in parsed_cache:
                raw = self._get_yanm_bytes(tag, epac_nm, pid, mot_id, sub_id)
                if not raw:
                    return None
                parsed_cache[ck] = _parse_yanm(raw)
            return parsed_cache[ck]

        for (aid, title, cat, tag, epac_nm, pid, mot_id, sub_id, partner_sub_id,
             sf, ef, roof_y, wall_z, preset, flip_z, floor_align) in W13_REFERENCE_SPECS:
            res = get_parsed(tag, epac_nm, pid, mot_id, sub_id)
            if res is None:
                continue
            tracks, max_t = res
            p_res = get_parsed(tag, epac_nm, pid, mot_id, partner_sub_id) if partner_sub_id else None
            p_tracks = p_res[0] if p_res is not None else None
            if p_res is not None:
                max_t = max(max_t, p_res[1])
            ef_clamped = min(ef, max_t)

            # Sample every 1 WWE '13 frame (exact 30Hz native motion!) into exact EvaluatedPoses
            raw_frames = []
            partner_raw = []
            pelv_xs = []
            for f in range(sf, ef_clamped + 1):
                wp, wr = self._eval_w13_world(tracks, float(f))
                raw_frames.append((wp, wr))
                pelv_xs.append(float(wp[self.name_to_idx["Bip Pelvis"]][0]))
                if p_tracks is not None:
                    pwp, pwr = self._eval_w13_world(p_tracks, float(f))
                    partner_raw.append((pwp, pwr))
                    pelv_xs.append(float(pwp[self.name_to_idx["Bip Pelvis"]][0]))
            x_center = float(np.mean(pelv_xs)) if pelv_xs else 0.0

            # For floor-to-floor barricade/throw animations, ground the lowest foot at Frame 0 onto Y = 0!
            y_off = 90.0
            if floor_align and raw_frames:
                wp0 = raw_frames[0][0]
                lfoot_y = -float(wp0[self.name_to_idx["Bip L Foot"]][1])
                rfoot_y = -float(wp0[self.name_to_idx["Bip R Foot"]][1])
                min_f_cm = min(lfoot_y, rfoot_y)
                if partner_raw:
                    pwp0 = partner_raw[0][0]
                    plf = -float(pwp0[self.name_to_idx["Bip L Foot"]][1])
                    prf = -float(pwp0[self.name_to_idx["Bip R Foot"]][1])
                    min_f_cm = min(min_f_cm, plf, prf)
                # Boot sole sits ~11u below ankle joint -> set ankle at +11u above Y=0 floor
                y_off = 11.0 - (min_f_cm - roof_y) * W13_TO_AKI_SCALE

            # Build exact per-frame poses (stored on the animation for zero-loss rendering)
            exact_poses: List[EvaluatedPose] = []
            partner_poses: List[EvaluatedPose] = []
            kfs: List[AkiKeyframe] = []
            for wp, wr in raw_frames:
                ep = self._w13_to_aki_pose(wp, wr, roof_y, wall_z, x_center, flip_z_dir=flip_z, y_offset_aki=y_off)
                exact_poses.append(ep)
            for pwp, pwr in partner_raw:
                pep = self._w13_to_aki_pose(pwp, pwr, roof_y, wall_z, x_center, flip_z_dir=flip_z, y_offset_aki=y_off)
                partner_poses.append(pep)

            # Also populate keyframes (every 2 frames) for compatibility with trail & frame count
            for i in range(0, len(exact_poses), 2):
                ep = exact_poses[i]
                rot = np.zeros((20, 3), dtype=np.float32)
                pos = np.zeros((20, 3), dtype=np.float32)
                for b in range(1, 20):
                    rot[b] = mat_to_aki_euler(ep.rot_mats[b])
                    pos[b] = ep.joints[b]
                kfs.append(AkiKeyframe(rot=rot, pos=pos))
            if (len(exact_poses) - 1) % 2 == 1:
                ep = exact_poses[-1]
                rot = np.zeros((20, 3), dtype=np.float32)
                pos = np.zeros((20, 3), dtype=np.float32)
                for b in range(1, 20):
                    rot[b] = mat_to_aki_euler(ep.rot_mats[b])
                    pos[b] = ep.joints[b]
                kfs.append(AkiKeyframe(rot=rot, pos=pos))

            sub_desc = f"{mot_id} [{sub_id} + {partner_sub_id}]" if partner_sub_id else f"{mot_id} [{sub_id}]"
            anim = AkiAnimation(
                anim_id=aid,
                title=title,
                category=cat,
                source=f"WWE '13 {sub_desc} (f{sf}..{ef_clamped})",
                frame_count=len(exact_poses),
                keyframes=kfs,
                ref_preset=preset,
                notes_hint=f"Exact WWE '13 YANM {sub_desc} frames {sf}..{ef_clamped}.",
            )
            # Attach exact 1-frame-resolution poses (and paired Victim/Partner poses if 2-man!)
            anim.w13_exact_poses = exact_poses  # type: ignore[attr-defined]
            if partner_poses:
                anim.w13_partner_poses = partner_poses  # type: ignore[attr-defined]
            out.append(anim)
        return out


def _interp_exact_poses(exact: List[EvaluatedPose], frame_f: float) -> EvaluatedPose:
    n = len(exact)
    f = max(0.0, min(float(n - 1), frame_f))
    i0 = int(math.floor(f))
    i1 = min(n - 1, i0 + 1)
    u = f - i0
    if u <= 1e-4 or i0 == i1:
        return exact[i0]
    p0, p1 = exact[i0], exact[i1]
    j = p0.joints * (1.0 - u) + p1.joints * u
    rm = p0.rot_mats * (1.0 - u) + p1.rot_mats * u
    for b in range(1, 20):
        y = _v_norm(rm[b, 1])
        z = _v_norm(rm[b, 2])
        x = _v_norm(np.cross(y, z))
        z = _v_norm(np.cross(x, y))
        rm[b] = np.stack([x, y, z], axis=0)
    ys = j[1:20, 1]
    zs = j[1:20, 2]
    return EvaluatedPose(
        joints=j.astype(np.float32),
        rot_mats=rm.astype(np.float32),
        pelvis=j[1].copy(),
        min_y=float(ys.min()),
        max_y=float(ys.max()),
        min_z=float(zs.min()),
        max_z=float(zs.max()),
    )


def evaluate_any_pose(anim: AkiAnimation, frame_f: float) -> EvaluatedPose:
    """Evaluate either a standard AKI animation OR a WWE '13 exact-pose reference animation."""
    exact: Optional[List[EvaluatedPose]] = getattr(anim, "w13_exact_poses", None)
    if exact:
        return _interp_exact_poses(exact, frame_f)
    from aki_anim import evaluate_pose_at_frame
    return evaluate_pose_at_frame(anim, frame_f)


def evaluate_partner_pose(anim: Optional[AkiAnimation], frame_f: float) -> Optional[EvaluatedPose]:
    """Evaluate paired Victim / Partner wrestler pose for 2-man animations (or None if solo)."""
    if anim is None:
        return None
    partner: Optional[List[EvaluatedPose]] = getattr(anim, "w13_partner_poses", None)
    if not partner:
        return None
    return _interp_exact_poses(partner, frame_f)


def max_frame_for_anim(anim: AkiAnimation) -> float:
    exact = getattr(anim, "w13_exact_poses", None)
    if exact:
        return float(max(0, len(exact) - 1))
    return float(max(0, (len(anim.keyframes) - 1) * 2))


# ==============================================================================
# Quantitative Frame-by-Frame Accuracy Comparison
# ==============================================================================

COMPARE_LANDMARKS: List[Tuple[int, str, float]] = [
    # (aki_bone_idx, label, weight)
    (1,  "Pelvis",  1.6),
    (3,  "Chest",   1.2),
    (5,  "Head",    1.4),
    (9,  "L_Hand",  1.2),
    (17, "R_Hand",  1.2),
    (11, "L_Elbow", 0.7),
    (16, "R_Elbow", 0.7),
    (6,  "L_Knee",  1.1),
    (13, "R_Knee",  1.1),
    (8,  "L_Foot",  1.4),
    (15, "R_Foot",  1.4),
]


def _torso_pitch_deg(pose: EvaluatedPose) -> float:
    """Forward pitch of torso from vertical (+Y) toward forward (-Z) in degrees (0=upright, 90=horizontal)."""
    v = pose.joints[5] - pose.joints[1]  # Pelvis -> Head vector
    return math.degrees(math.atan2(float(-v[2]), float(v[1])))


def compute_pose_accuracy(aki_pose: EvaluatedPose, ref_pose: EvaluatedPose, align_pelvis: bool = False) -> dict:
    """Compute exact quantitative joint-by-joint error and 0..100 accuracy score between two poses."""
    offset = (ref_pose.pelvis - aki_pose.pelvis) if align_pelvis else np.zeros(3, dtype=np.float32)

    per_joint: Dict[str, float] = {}
    w_sum = 0.0
    sq_sum = 0.0
    for idx, label, w in COMPARE_LANDMARKS:
        d = float(np.linalg.norm((aki_pose.joints[idx] + offset) - ref_pose.joints[idx]))
        per_joint[label] = round(d, 1)
        sq_sum += w * d * d
        w_sum += w
    rms = math.sqrt(sq_sum / max(1e-6, w_sum))

    aki_pitch = _torso_pitch_deg(aki_pose)
    ref_pitch = _torso_pitch_deg(ref_pose)
    pitch_err = abs(aki_pitch - ref_pitch)

    # Roof clipping check (bone penetrates under roof deck Y<84 while Z<-6)
    aki_clips = [i for i in range(1, 20) if aki_pose.joints[i, 2] < -6.0 and aki_pose.joints[i, 1] < 84.0]
    ref_clips = [i for i in range(1, 20) if ref_pose.joints[i, 2] < -6.0 and ref_pose.joints[i, 1] < 84.0]

    # Normalized score: 0u error -> 100%, 25u RMS -> ~55%, 50u+ RMS -> ~15%, plus torso pitch & clipping penalties
    pos_score = 100.0 * math.exp(-rms / 42.0)
    pitch_pen = min(20.0, pitch_err * 0.25)
    clip_pen = min(15.0, len(aki_clips) * 3.0)
    score = max(0.0, min(100.0, pos_score - pitch_pen - clip_pen))

    return {
        "score_pct": round(score, 1),
        "rms_u": round(rms, 1),
        "aki_pitch_deg": round(aki_pitch, 1),
        "ref_pitch_deg": round(ref_pitch, 1),
        "pitch_err_deg": round(pitch_err, 1),
        "aki_pelvis": [round(float(x), 1) for x in aki_pose.pelvis],
        "ref_pelvis": [round(float(x), 1) for x in ref_pose.pelvis],
        "per_joint_u": per_joint,
        "aki_roof_clips": aki_clips,
        "ref_roof_clips": ref_clips,
    }
