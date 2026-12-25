"""Exact WWF No Mercy (AKI) 19-bone animation decoder, FK evaluator, and live C++ HIAC parser.

Matches exe/WWFNoMercyRecomp/src/main/arcade_bones.cpp and native_hiac_anim.cpp bit-for-bit:
  - 19-bone skeleton hierarchy (BONE_ORDER, BONE_PARENT, BONE_OFFS_XY extracted from NM Rev 1 ROM)
  - 4-byte header + 98-byte (or variable-length) big-endian packed AKI keyframes
  - Row-vector AKI Euler rotation matrix (aki_rot_mat) and SLERP odd-frame interpolation
  - Live parser for native_hiac_anim.cpp (kMountCtrls, kDismountCtrls, kAttachCtrls, kDetachCtrls)
"""
from __future__ import annotations

import math
import os
import re
import struct
from dataclasses import dataclass, field
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple

import numpy as np

# Exact WWF No Mercy Rev 1 skeleton tables (0x80047ED0, 0x80047EF8, 0x80047F0C)
BONE_OFFS_XY: List[Tuple[int, int]] = [
    (0, 0),     # 0: unused
    (0, 10),    # 1: Pelvis (root)
    (0, 23),    # 2: Waist (root)
    (0, 35),    # 3: Chest (root)
    (0, 58),    # 4: Neck (parent 3)
    (0, 72),    # 5: Head (parent 4)
    (9, -31),   # 6: Left Knee / Shin (parent 7)
    (9, 6),     # 7: Left Hip / Thigh (root)
    (9, -74),   # 8: Left Ankle / Boot (parent 6)
    (24, 7),    # 9: Left Wrist / Hand (parent 11)
    (24, -4),   # 10: Left Fingers (parent 9)
    (24, 29),   # 11: Left Elbow / Forearm (parent 12)
    (22, 56),   # 12: Left Shoulder / Upper Arm (root)
    (-9, -31),  # 13: Right Knee / Shin (parent 14)
    (-9, 6),    # 14: Right Hip / Thigh (root)
    (-9, -74),  # 15: Right Ankle / Boot (parent 13)
    (-24, 29),  # 16: Right Elbow / Forearm (parent 19)
    (-24, 7),   # 17: Right Wrist / Hand (parent 16)
    (-24, -4),  # 18: Right Fingers (parent 17)
    (-22, 56),  # 19: Right Shoulder / Upper Arm (root)
]

BONE_ORDER: List[int] = [0, 1, 2, 3, 4, 5, 7, 6, 8, 12, 11, 9, 10, 14, 13, 15, 19, 16, 17, 18]
BONE_PARENT: List[int] = [0, 0, 0, 0, 3, 4, 7, 0, 6, 11, 9, 12, 0, 14, 0, 13, 19, 16, 17, 0]

BONE_NAMES: Dict[int, str] = {
    1: "Pelvis", 2: "Waist", 3: "Chest", 4: "Neck", 5: "Head",
    6: "L_Knee", 7: "L_Hip", 8: "L_Boot", 9: "L_Hand", 10: "L_Fingers",
    11: "L_Elbow", 12: "L_Shoulder",
    13: "R_Knee", 14: "R_Hip", 15: "R_Boot", 16: "R_Elbow",
    17: "R_Hand", 18: "R_Fingers", 19: "R_Shoulder",
}

DEG_TO_RAD = math.pi / 180.0
RAD_TO_DEG = 180.0 / math.pi
KA = 360.0 / 1024.0


@dataclass
class AkiKeyframe:
    rot: np.ndarray  # shape (20, 3), degrees [0..360)
    pos: np.ndarray  # shape (20, 3), local XYZ for root bones (1,2,3,7,12,14,19)


@dataclass
class AkiAnimation:
    anim_id: str
    title: str
    category: str
    source: str
    frame_count: int
    keyframes: List[AkiKeyframe]
    ref_preset: str = "floor"   # "floor", "hiac_mount", "hiac_attach", "cage_wall"
    notes_hint: str = ""
    raw_file_id: Optional[int] = None


@dataclass
class EvaluatedPose:
    joints: np.ndarray     # shape (20, 3) world joint origins
    rot_mats: np.ndarray   # shape (20, 3, 3) row-vector orientation matrices (matching arcade_bones.cpp)
    pelvis: np.ndarray     # shape (3,)
    min_y: float
    max_y: float
    min_z: float
    max_z: float


def aki_rot_mat(deg_x: float, deg_y: float, deg_z: float) -> np.ndarray:
    """Exact row-vector 3x3 rotation matrix matching arcade_bones.cpp rotation()."""
    rx = deg_x * DEG_TO_RAD
    ry = deg_y * DEG_TO_RAD
    rz = deg_z * DEG_TO_RAD
    sx, cx = math.sin(rx), math.cos(rx)
    sy, cy = math.sin(ry), math.cos(ry)
    sz, cz = math.sin(rz), math.cos(rz)
    czsy = cz * sy
    szsy = sz * sy
    return np.array([
        [cz * cy,  sz * cx + czsy * sx, sz * sx - czsy * cx],
        [-sz * cy, cz * cx - szsy * sx, cz * sx + szsy * cx],
        [sy,       -cy * sx,            cy * cx],
    ], dtype=np.float32)


def mat_to_aki_euler(M: np.ndarray) -> Tuple[float, float, float]:
    sy = max(-1.0, min(1.0, float(M[2, 0])))
    ry = math.asin(sy)
    cy = math.cos(ry)
    if abs(cy) > 1e-4:
        rx = math.atan2(-float(M[2, 1]), float(M[2, 2]))
        rz = math.atan2(-float(M[1, 0]), float(M[0, 0]))
    else:
        rx = math.atan2(float(M[1, 2]), float(M[1, 1]))
        rz = 0.0
    return (
        (rx * RAD_TO_DEG) % 360.0,
        (ry * RAD_TO_DEG) % 360.0,
        (rz * RAD_TO_DEG) % 360.0,
    )


def mat_to_quat(M: np.ndarray) -> np.ndarray:
    tr = float(M[0, 0] + M[1, 1] + M[2, 2])
    if tr > 0.0:
        s = math.sqrt(tr + 1.0) * 2.0
        q = [(M[2, 1] - M[1, 2]) / s, (M[0, 2] - M[2, 0]) / s, (M[1, 0] - M[0, 1]) / s, 0.25 * s]
    elif M[0, 0] > M[1, 1] and M[0, 0] > M[2, 2]:
        s = math.sqrt(1.0 + float(M[0, 0] - M[1, 1] - M[2, 2])) * 2.0
        q = [0.25 * s, (M[0, 1] + M[1, 0]) / s, (M[0, 2] + M[2, 0]) / s, (M[2, 1] - M[1, 2]) / s]
    elif M[1, 1] > M[2, 2]:
        s = math.sqrt(1.0 + float(M[1, 1] - M[0, 0] - M[2, 2])) * 2.0
        q = [(M[0, 1] + M[1, 0]) / s, 0.25 * s, (M[1, 2] + M[2, 1]) / s, (M[0, 2] - M[2, 0]) / s]
    else:
        s = math.sqrt(1.0 + float(M[2, 2] - M[0, 0] - M[1, 1])) * 2.0
        q = [(M[0, 2] + M[2, 0]) / s, (M[1, 2] + M[2, 1]) / s, 0.25 * s, (M[1, 0] - M[0, 1]) / s]
    arr = np.array(q, dtype=np.float32)
    n = float(np.linalg.norm(arr))
    return arr / n if n > 1e-6 else np.array([0.0, 0.0, 0.0, 1.0], dtype=np.float32)


def quat_to_mat(q: np.ndarray) -> np.ndarray:
    x, y, z, w = float(q[0]), float(q[1]), float(q[2]), float(q[3])
    return np.array([
        [1.0 - 2.0 * (y * y + z * z), 2.0 * (x * y - z * w),       2.0 * (x * z + y * w)],
        [2.0 * (x * y + z * w),       1.0 - 2.0 * (x * x + z * z), 2.0 * (y * z - x * w)],
        [2.0 * (x * z - y * w),       2.0 * (y * z + x * w),       1.0 - 2.0 * (x * x + y * y)],
    ], dtype=np.float32)


def quat_slerp(qa: np.ndarray, qb: np.ndarray, t: float) -> np.ndarray:
    dot = float(np.dot(qa, qb))
    if dot < 0.0:
        qb = -qb
        dot = -dot
    if dot > 0.9995:
        r = qa + t * (qb - qa)
        n = float(np.linalg.norm(r))
        return r / n if n > 1e-6 else np.array([0.0, 0.0, 0.0, 1.0], dtype=np.float32)
    th = math.acos(max(-1.0, min(1.0, dot)))
    st = math.sin(th)
    w0 = math.sin((1.0 - t) * th) / st
    w1 = math.sin(t * th) / st
    return (qa * w0 + qb * w1).astype(np.float32)


def decode_aki_anim_bytes(
    raw: bytes,
    anim_id: str,
    title: str,
    category: str,
    source: str,
    ref_preset: str = "floor",
    raw_file_id: Optional[int] = None,
) -> Optional[AkiAnimation]:
    """Decode any WWF No Mercy binary animation stream (4-byte header + packed 19-bone keyframes)."""
    if not raw or len(raw) < 102:
        return None
    _flags, n_frames = struct.unpack_from(">HH", raw, 0)
    if n_frames == 0 or n_frames > 2400:
        return None

    keyframes: List[AkiKeyframe] = []
    p = 4
    n_bytes = len(raw)
    max_kf = max(1, (n_frames + 2) // 2 + 2)

    while p + 76 <= n_bytes and len(keyframes) < max_kf:
        rot = np.zeros((20, 3), dtype=np.float32)
        pos = np.zeros((20, 3), dtype=np.float32)
        last = np.zeros(3, dtype=np.float32)
        ok = True
        for i in range(1, 20):
            if p + 4 > n_bytes:
                ok = False
                break
            w = struct.unpack_from(">I", raw, p)[0]
            p += 4
            rot[i, 0] = (w & 0x3FF) * KA
            rot[i, 1] = ((w >> 10) & 0x3FF) * KA
            rot[i, 2] = ((w >> 20) & 0x3FF) * KA
            if w & 0x80000000:
                if w & 0x40000000:
                    if p + 3 > n_bytes:
                        ok = False
                        break
                    c0, c1, c2 = raw[p], raw[p + 1], raw[p + 2]
                    p += 3
                    dx = -(c0 & 0x7F) if (c0 & 0x80) else (c0 & 0x7F)
                    dy = -(c1 & 0x7F) if (c1 & 0x80) else (c1 & 0x7F)
                    dz = -(c2 & 0x7F) if (c2 & 0x80) else (c2 & 0x7F)
                    pos[i, 0] = last[0] + dx * 0.5
                    pos[i, 1] = last[1] + dy * 0.5
                    pos[i, 2] = last[2] + dz * 0.5
                else:
                    if p + 4 > n_bytes:
                        ok = False
                        break
                    v = struct.unpack_from(">I", raw, p)[0]
                    p += 4
                    ax, ay, az = v, v >> 11, v >> 22
                    x = -(ax & 0x3FF) if (ax & 0x400) else (ax & 0x3FF)
                    y = -(ay & 0x3FF) if (ay & 0x400) else (ay & 0x3FF)
                    z = -(az & 0x1FF) if (az & 0x200) else (az & 0x1FF)
                    pos[i, 0] = float(x)
                    pos[i, 1] = float(y)
                    pos[i, 2] = float(z)
                    last = pos[i].copy()
        if not ok:
            break
        keyframes.append(AkiKeyframe(rot=rot, pos=pos))

    if not keyframes:
        return None
    return AkiAnimation(
        anim_id=anim_id,
        title=title,
        category=category,
        source=source,
        frame_count=int(n_frames),
        keyframes=keyframes,
        ref_preset=ref_preset,
        raw_file_id=raw_file_id,
    )


def evaluate_pose_at_frame(anim: AkiAnimation, frame_f: float) -> EvaluatedPose:
    """Evaluate exact 19-bone FK pose at fractional 30 Hz frame `frame_f` (2 frames per keyframe)."""
    n_kf = len(anim.keyframes)
    kf_pos = max(0.0, min(float(n_kf - 1), frame_f * 0.5))
    k0 = int(math.floor(kf_pos))
    k1 = min(n_kf - 1, k0 + 1)
    frac = kf_pos - k0

    a = anim.keyframes[k0]
    b = anim.keyframes[k1]

    rot_mats = np.zeros((20, 3, 3), dtype=np.float32)
    joints = np.zeros((20, 3), dtype=np.float32)

    for b_idx in BONE_ORDER[1:]:
        p_idx = BONE_PARENT[b_idx]
        if p_idx != 0:
            dx = float(BONE_OFFS_XY[b_idx][0] - BONE_OFFS_XY[p_idx][0])
            dy = float(BONE_OFFS_XY[b_idx][1] - BONE_OFFS_XY[p_idx][1])
            q = rot_mats[p_idx]
            # Row-vector convention from arcade_bones.cpp: [dx, dy, 0] @ q + joints[p]
            joints[b_idx, 0] = q[0, 0] * dx + q[1, 0] * dy + joints[p_idx, 0]
            joints[b_idx, 1] = q[0, 1] * dx + q[1, 1] * dy + joints[p_idx, 1]
            joints[b_idx, 2] = q[0, 2] * dx + q[1, 2] * dy + joints[p_idx, 2]
        else:
            joints[b_idx] = a.pos[b_idx] * (1.0 - frac) + b.pos[b_idx] * frac

        ma = aki_rot_mat(float(a.rot[b_idx, 0]), float(a.rot[b_idx, 1]), float(a.rot[b_idx, 2]))
        if frac <= 1e-4 or k0 == k1:
            rot_mats[b_idx] = ma
        else:
            mb = aki_rot_mat(float(b.rot[b_idx, 0]), float(b.rot[b_idx, 1]), float(b.rot[b_idx, 2]))
            rot_mats[b_idx] = quat_to_mat(quat_slerp(mat_to_quat(ma), mat_to_quat(mb), frac))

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


def compute_pelvis_trail(anim: AkiAnimation) -> np.ndarray:
    """Return (N, 3) pelvis trajectory across all keyframes for root-motion visualization."""
    return np.array([kf.pos[1] for kf in anim.keyframes], dtype=np.float32)


# ==============================================================================
# Live C++ HIAC Animation Synthesizer (mirrors native_hiac_anim.cpp directly!)
# ==============================================================================

def _v_norm(v: np.ndarray) -> np.ndarray:
    n = float(np.linalg.norm(v))
    return (v / n).astype(np.float32) if n > 1e-6 else np.array([0.0, 1.0, 0.0], dtype=np.float32)


def _smoothstep(t: float) -> float:
    t = max(0.0, min(1.0, t))
    return t * t * (3.0 - 2.0 * t)


def _mat_from_yz(y_dir: np.ndarray, z_hint: np.ndarray) -> np.ndarray:
    y = _v_norm(y_dir)
    x = np.cross(y, z_hint)
    if float(np.linalg.norm(x)) < 1e-4:
        fb = np.array([1.0, 0.0, 0.0], dtype=np.float32) if abs(float(y[0])) < 0.9 else np.array([0.0, 0.0, 1.0], dtype=np.float32)
        x = np.cross(y, fb)
    x = _v_norm(x)
    z = _v_norm(np.cross(x, y))
    return np.stack([x, y, z], axis=0).astype(np.float32)


def _solve_2bone_ik(A: np.ndarray, C: np.ndarray, L1: float, L2: float, pole: np.ndarray) -> Tuple[np.ndarray, np.ndarray]:
    d = C - A
    dist = float(np.linalg.norm(d))
    min_d = abs(L1 - L2) + 2.0
    max_d = L1 + L2 - 0.5
    if dist < 1e-4:
        dir_ac = np.array([0.0, -1.0, 0.0], dtype=np.float32)
        dist = min_d
    else:
        dir_ac = d / dist
        dist = max(min_d, min(max_d, dist))
    a = (L1 * L1 + dist * dist - L2 * L2) / (2.0 * dist)
    h = math.sqrt(max(0.0, L1 * L1 - a * a))
    p_perp = pole - dir_ac * float(np.dot(pole, dir_ac))
    if float(np.linalg.norm(p_perp)) < 1e-4:
        p_perp = np.cross(dir_ac, np.array([1.0, 0.0, 0.0], dtype=np.float32))
    p_perp = _v_norm(p_perp)
    out_B = A + dir_ac * a + p_perp * h
    out_C = A + dir_ac * dist
    return out_B.astype(np.float32), out_C.astype(np.float32)


def _torso_orient(pitch_deg: float, yaw_deg: float, roll_deg: float) -> np.ndarray:
    rp, ry, rr = pitch_deg * DEG_TO_RAD, yaw_deg * DEG_TO_RAD, roll_deg * DEG_TO_RAD
    sp, cp = math.sin(rp), math.cos(rp)
    sy, cy = math.sin(ry), math.cos(ry)
    sr, cr = math.sin(rr), math.cos(rr)
    P = np.array([[-1.0, 0.0, 0.0], [0.0, cp, -sp], [0.0, -sp, -cp]], dtype=np.float32)
    Y = np.array([[cy, 0.0, -sy], [0.0, 1.0, 0.0], [sy, 0.0, cy]], dtype=np.float32)
    R = np.array([[cr, sr, 0.0], [-sr, cr, 0.0], [0.0, 0.0, 1.0]], dtype=np.float32)
    return (R @ Y @ P).astype(np.float32)


def _eval_ik_ctrl_mats(
    c: dict,
    M_pelv: np.ndarray,
    M_mid: np.ndarray,
    M_torso: np.ndarray,
    M_head: np.ndarray,
) -> AkiKeyframe:
    M_neck = quat_to_mat(quat_slerp(mat_to_quat(M_torso), mat_to_quat(M_head), 0.5))

    p_pelv = np.array(c["pelvis"], dtype=np.float32)
    p_mid = p_pelv + M_pelv[1] * 15.5
    p_chest = p_mid + M_mid[1] * 15.5
    p_lhip = p_pelv + M_pelv[0] * 10.2
    p_rhip = p_pelv + M_pelv[0] * (-10.2)
    p_lsh = p_chest + M_torso[0] * 20.5 + M_torso[1] * 21.0
    p_rsh = p_chest + M_torso[0] * (-20.5) + M_torso[1] * 21.0

    lknee, lfoot_e = _solve_2bone_ik(p_lhip, np.array(c["l_foot"], np.float32), 37.0, 43.0, np.array(c["l_kp"], np.float32))
    rknee, rfoot_e = _solve_2bone_ik(p_rhip, np.array(c["r_foot"], np.float32), 37.0, 43.0, np.array(c["r_kp"], np.float32))
    lelb, lhand_e = _solve_2bone_ik(p_lsh, np.array(c["l_hand"], np.float32), 27.0, 22.0, np.array(c["l_ep"], np.float32))
    relb, rhand_e = _solve_2bone_ik(p_rsh, np.array(c["r_hand"], np.float32), 27.0, 22.0, np.array(c["r_ep"], np.float32))

    def bend_dir(A, B, C, fb):
        bis = _v_norm(B - A) + _v_norm(B - C)
        return _v_norm(bis) if float(np.linalg.norm(bis)) > 0.15 else _v_norm(np.array(fb, np.float32))

    lk_z = bend_dir(p_lhip, lknee, lfoot_e, c["l_kp"])
    rk_z = bend_dir(p_rhip, rknee, rfoot_e, c["r_kp"])
    le_z = -bend_dir(p_lsh, lelb, lhand_e, c["l_ep"])
    re_z = -bend_dir(p_rsh, relb, rhand_e, c["r_ep"])

    mats = [np.eye(3, dtype=np.float32) for _ in range(20)]
    mats[1], mats[2], mats[3], mats[4], mats[5] = M_pelv, M_mid, M_torso, M_neck, M_head
    mats[7] = _mat_from_yz(p_lhip - lknee, lk_z)
    mats[6] = _mat_from_yz(lknee - lfoot_e, lk_z)
    mats[8] = _torso_orient(0.0, c.get("l_foot_yaw", 0.0), 0.0)
    mats[14] = _mat_from_yz(p_rhip - rknee, rk_z)
    mats[13] = _mat_from_yz(rknee - rfoot_e, rk_z)
    mats[15] = _torso_orient(0.0, c.get("r_foot_yaw", 0.0), 0.0)
    mats[12] = _mat_from_yz(p_lsh - lelb, le_z)
    mats[11] = _mat_from_yz(lelb - lhand_e, le_z)
    mats[9] = mats[10] = mats[11]
    mats[19] = _mat_from_yz(p_rsh - relb, re_z)
    mats[16] = _mat_from_yz(relb - rhand_e, re_z)
    mats[17] = mats[18] = mats[16]

    rot = np.zeros((20, 3), dtype=np.float32)
    pos = np.zeros((20, 3), dtype=np.float32)
    for b in range(1, 20):
        rot[b] = mat_to_aki_euler(mats[b])
    pos[1], pos[2], pos[3] = p_pelv, p_mid, p_chest
    pos[7], pos[14], pos[12], pos[19] = p_lhip, p_rhip, p_lsh, p_rsh
    return AkiKeyframe(rot=rot, pos=pos)


def _eval_ik_ctrl(c: dict) -> AkiKeyframe:
    return _eval_ik_ctrl_mats(
        c,
        _torso_orient(*c["pelv_rot"]),
        _torso_orient(*c["waist_rot"]),
        _torso_orient(*c["chest_rot"]),
        _torso_orient(*c["head_rot"]),
    )


def _blend_kf(a: AkiKeyframe, b: AkiKeyframe, t: float) -> AkiKeyframe:
    rot = np.zeros((20, 3), dtype=np.float32)
    pos = a.pos * (1.0 - t) + b.pos * t
    for i in range(1, 20):
        qa = mat_to_quat(aki_rot_mat(*a.rot[i]))
        qb = mat_to_quat(aki_rot_mat(*b.rot[i]))
        rot[i] = mat_to_aki_euler(quat_to_mat(quat_slerp(qa, qb, t)))
    return AkiKeyframe(rot=rot, pos=pos.astype(np.float32))


def _shift_kf(src: AkiKeyframe, delta: Sequence[float]) -> AkiKeyframe:
    pos = src.pos.copy()
    d = np.array(delta, dtype=np.float32)
    for b in (1, 2, 3, 7, 12, 14, 19):
        pos[b] = pos[b] + d
    return AkiKeyframe(rot=src.rot.copy(), pos=pos)


def parse_hiac_cpp_animations(
    cpp_path: Path,
    stock_kf0: Dict[int, AkiKeyframe],
) -> List[AkiAnimation]:
    """Parse kMountCtrls / kDismountCtrls / kAttachCtrls / kDetachCtrls straight out of native_hiac_anim.cpp."""
    if not cpp_path.is_file():
        return []
    src = cpp_path.read_text("utf-8", errors="replace")
    roof_inl = cpp_path.parent / "native_hiac_anim_roof_tables.inl"
    if roof_inl.is_file():
        src = src + "\n" + roof_inl.read_text("utf-8", errors="replace")

    # Parse pole vector constants (constexpr V3 kDefLE{ ... }, ...)
    consts: Dict[str, Tuple[float, float, float]] = {}
    for m in re.finditer(
        r"\b(k[A-Za-z0-9_]+)\s*\{\s*([-\d.]+)f?\s*,\s*([-\d.]+)f?\s*,\s*([-\d.]+)f?\s*\}",
        src,
    ):
        consts[m.group(1)] = (float(m.group(2)), float(m.group(3)), float(m.group(4)))

    def parse_ctrl_array(arr_name: str) -> List[dict]:
        m = re.search(rf"{arr_name}\[\]\s*=\s*\{{(.*?)\n\s*\}};", src, re.S)
        if not m:
            return []
        body = m.group(1)
        out: List[dict] = []
        v3_lit = r"\{\s*([-\d.]+)f?\s*,\s*([-\d.]+)f?\s*,\s*([-\d.]+)f?\s*\}"
        v3_or_id = r"(?:\{\s*[-\d.]+f?\s*,\s*[-\d.]+f?\s*,\s*[-\d.]+f?\s*\}|[A-Za-z0-9_]+)"
        row_re = re.compile(
            rf"\{{\s*(\d+)\s*,\s*({v3_or_id})\s*,\s*({v3_or_id})\s*,\s*({v3_or_id})\s*,\s*({v3_or_id})\s*,\s*({v3_or_id})\s*,"
            rf"\s*({v3_or_id})\s*,\s*({v3_or_id})\s*,\s*({v3_or_id})\s*,\s*({v3_or_id})\s*,"
            rf"\s*({v3_or_id})\s*,\s*({v3_or_id})\s*,\s*({v3_or_id})\s*,\s*({v3_or_id})"
            rf"(?:\s*,\s*([-\d.]+)f?\s*,\s*([-\d.]+)f?)?\s*\}}"
        )
        v3_parse = re.compile(v3_lit)

        def to_v3(tok: str, fb: Tuple[float, float, float]) -> Tuple[float, float, float]:
            vm = v3_parse.match(tok.strip())
            if vm:
                return (float(vm.group(1)), float(vm.group(2)), float(vm.group(3)))
            return consts.get(tok.strip(), fb)

        for rm in row_re.finditer(body):
            g = rm.groups()
            out.append({
                "kf": int(g[0]),
                "pelvis": to_v3(g[1], (0.0, 0.0, 0.0)),
                "pelv_rot": to_v3(g[2], (0.0, 0.0, 0.0)),
                "waist_rot": to_v3(g[3], (0.0, 0.0, 0.0)),
                "chest_rot": to_v3(g[4], (0.0, 0.0, 0.0)),
                "head_rot": to_v3(g[5], (0.0, 0.0, 0.0)),
                "l_hand": to_v3(g[6], (0.0, 0.0, 0.0)),
                "r_hand": to_v3(g[7], (0.0, 0.0, 0.0)),
                "l_foot": to_v3(g[8], (0.0, 0.0, 0.0)),
                "r_foot": to_v3(g[9], (0.0, 0.0, 0.0)),
                "l_kp": to_v3(g[10], (-0.2, 0.05, -1.0)),
                "r_kp": to_v3(g[11], (0.2, 0.05, -1.0)),
                "l_ep": to_v3(g[12], (-0.6, -0.75, 0.6)),
                "r_ep": to_v3(g[13], (0.6, -0.75, 0.6)),
                "l_foot_yaw": float(g[14]) if g[14] is not None else 0.0,
                "r_foot_yaw": float(g[15]) if g[15] is not None else 0.0,
            })
        return out

    def lerp_angle_deg(a: float, b: float, t: float) -> float:
        d = ((b - a + 540.0) % 360.0) - 180.0
        return a + d * t

    def _sdelta(a: float, b: float) -> float:
        return ((b - a + 180.0) % 360.0) - 180.0

    def _unwrap_euler(prev_r: np.ndarray, cur_r: np.ndarray) -> np.ndarray:
        alt = np.array([(cur_r[0] + 180.0) % 360.0, (180.0 - cur_r[1]) % 360.0, (cur_r[2] + 180.0) % 360.0], dtype=np.float32)
        d1 = sum(_sdelta(float(prev_r[k]), float(cur_r[k])) ** 2 for k in range(3))
        d2 = sum(_sdelta(float(prev_r[k]), float(alt[k])) ** 2 for k in range(3))
        return alt if d2 < d1 else cur_r

    def build_track(
        ctrls: List[dict],
        n_kf: int,
        last_active: int,
        start_kf: Optional[AkiKeyframe],
        end_kf: Optional[AkiKeyframe],
        blend_ends: bool = True,
    ) -> List[AkiKeyframe]:
        kfs: List[AkiKeyframe] = []
        for kf in range(n_kf):
            if kf == 0 and start_kf is not None:
                pose = start_kf
            elif kf >= last_active and end_kf is not None:
                pose = end_kf
            else:
                interp = dict(ctrls[0])
                M_pelv = _torso_orient(*interp["pelv_rot"])
                M_mid = _torso_orient(*interp["waist_rot"])
                M_torso = _torso_orient(*interp["chest_rot"])
                M_head = _torso_orient(*interp["head_rot"])

                def _slerp_torso(ea: Sequence[float], eb: Sequence[float], t: float) -> np.ndarray:
                    ma = _torso_orient(*ea)
                    mb = _torso_orient(*eb)
                    return quat_to_mat(quat_slerp(mat_to_quat(ma), mat_to_quat(mb), t))

                for k in range(len(ctrls) - 1):
                    a, b = ctrls[k], ctrls[k + 1]
                    if a["kf"] <= kf <= b["kf"]:
                        span = float(b["kf"] - a["kf"])
                        u = max(0.0, min(1.0, (kf - a["kf"]) / span)) if span > 0 else 0.0
                        for fld in ("pelvis", "l_hand", "r_hand", "l_foot", "r_foot", "l_kp", "r_kp", "l_ep", "r_ep"):
                            interp[fld] = tuple(a[fld][i] + (b[fld][i] - a[fld][i]) * u for i in range(3))
                        # True 3D quaternion SLERP on torso/head (mirrors native_hiac_anim.cpp bit-for-bit!)
                        M_pelv = _slerp_torso(a["pelv_rot"], b["pelv_rot"], u)
                        M_mid = _slerp_torso(a["waist_rot"], b["waist_rot"], u)
                        M_torso = _slerp_torso(a["chest_rot"], b["chest_rot"], u)
                        M_head = _slerp_torso(a["head_rot"], b["head_rot"], u)
                        interp["l_foot_yaw"] = lerp_angle_deg(a["l_foot_yaw"], b["l_foot_yaw"], u)
                        interp["r_foot_yaw"] = lerp_angle_deg(a["r_foot_yaw"], b["r_foot_yaw"], u)
                        break
                pose = _eval_ik_ctrl_mats(interp, M_pelv, M_mid, M_torso, M_head)
                if blend_ends and kf == 1 and start_kf is not None:
                    pose = _blend_kf(start_kf, pose, 0.55)
                if blend_ends and kf + 1 == last_active and end_kf is not None:
                    pose = _blend_kf(pose, end_kf, 0.55)
            if kfs:
                rot = pose.rot.copy()
                for b in range(1, 20):
                    rot[b] = _unwrap_euler(kfs[-1].rot[b], rot[b])
                pose = AkiKeyframe(rot=rot, pos=pose.pos.copy())
            kfs.append(pose)
        return kfs

    p_stand = stock_kf0.get(0x31C9)
    p_climb_u = stock_kf0.get(0x3207)
    p_climb_d = stock_kf0.get(0x3208)

    specs = [
        ("hiac_mount_roof", "HIAC: Mount Roof (C++ Live)", "kMountCtrls", 38, 75, 37,
         p_climb_u, _shift_kf(p_stand, (0.0, 90.0, -45.0)) if p_stand else None, "hiac_mount",
         "Anchor lift_y=380 -> Roof surface at Y=90, Wall plane at Z=0, Target roof stand at Z=-45 (75f = 2.50s)."),
        ("hiac_dismount_roof", "HIAC: Dismount Roof (C++ Live)", "kDismountCtrls", 34, 67, 33,
         _shift_kf(p_stand, (0.0, 90.0, -45.0)) if p_stand else None, p_climb_d, "hiac_mount",
         "Anchor lift_y=380 -> Roof surface at Y=90, Wall plane at Z=0, lowers to 0x3208 ClimbDown (67f = 2.23s)."),
        ("hiac_attach_wall", "HIAC: Attach Wall (C++ Live)", "kAttachCtrls", 10, 17, 8,
         _shift_kf(p_stand, (0.0, -92.0, 53.0)) if p_stand else None, p_climb_u, "hiac_attach",
         "Anchor lift_y=92 -> Ringside floor at Y=-92, Wall plane at Z=0, grabs wall into 0x3207."),
        ("hiac_detach_wall", "HIAC: Detach Wall (C++ Live)", "kDetachCtrls", 10, 17, 8,
         p_climb_d, _shift_kf(p_stand, (0.0, -92.0, 59.0)) if p_stand else None, "hiac_attach",
         "Anchor lift_y=92 -> Steps off wall Z=0 onto ringside floor Y=-92 at Z=+59."),
        ("hiac_crash_through", "HIAC: Crash Through Wall / Door (C++ Live)", "kCrashThroughCtrls", 23, 45, 21,
         None, None, "hiac_wall_crash",
         "Anchor at Cell wall/door plane Z=0 on floor Y=0 -> Victim slumped groggy at Z=-22 blasts backward THROUGH steel panel/door onto outside floor Z=+126 (45f = 1.50s)."),
    ]
    out: List[AkiAnimation] = []
    for aid, title, arr, n_kf, hdr_f, last_a, s_kf, e_kf, r_preset, hint in specs:
        ctrls = parse_ctrl_array(arr)
        if not ctrls:
            continue
        kfs = build_track(ctrls, n_kf, last_a, s_kf, e_kf)
        out.append(AkiAnimation(
            anim_id=aid,
            title=title,
            category="HIAC / Custom C++",
            source=str(cpp_path),
            frame_count=hdr_f,
            keyframes=kfs,
            ref_preset=r_preset,
            notes_hint=hint,
        ))

    # Paired 2-man OMG! Cell Break #4 (kOmg4AtkCtrls + kOmg4VicCtrls — pure native C++ 19-bone synthesis,
    # paced to Round 8's live 104 frames / 53 KF @ 30 Hz matching native_hiac_anim.cpp bit-for-bit!)
    omg4_atk = parse_ctrl_array("kOmg4AtkCtrls")
    omg4_vic = parse_ctrl_array("kOmg4VicCtrls")
    if omg4_atk and omg4_vic:
        omg4_kf = 53
        omg4_frames = 104
        omg4_atk_paced = [{**c, "kf": int(round(c["kf"] * (omg4_kf - 1) / 32.0))} for c in omg4_atk]
        omg4_vic_paced = [{**c, "kf": int(round(c["kf"] * (omg4_kf - 1) / 32.0))} for c in omg4_vic]
        atk_kfs = build_track(omg4_atk_paced, omg4_kf, omg4_kf - 1,
                              _eval_ik_ctrl(omg4_atk[0]), _eval_ik_ctrl(omg4_atk[-1]), blend_ends=False)
        vic_kfs = build_track(omg4_vic_paced, omg4_kf, omg4_kf - 1,
                              _eval_ik_ctrl(omg4_vic[0]), _eval_ik_ctrl(omg4_vic[-1]), blend_ends=False)
        vic_anim = AkiAnimation(
            anim_id="hiac_omg4_vic_tmp", title="Victim", category="HIAC / Custom C++",
            source=str(cpp_path), frame_count=omg4_frames, keyframes=vic_kfs, ref_preset="hiac_wall_crash",
        )
        omg4_anim = AkiAnimation(
            anim_id="hiac_omg4_wall_break",
            title="HIAC: Cell Break OMG #4 (C++ Live — Attacker + Victim)",
            category="HIAC / Custom C++",
            source=str(cpp_path),
            frame_count=omg4_frames,
            keyframes=atk_kfs,
            ref_preset="hiac_wall_crash",
            notes_hint="Special-button breakout on wall-groggy opponent at weak Cell wall/door (104f = 3.47s). Wall bursts at f=57, floor slam at f=72.",
        )
        omg4_anim.w13_partner_poses = [evaluate_pose_at_frame(vic_anim, float(f)) for f in range(omg4_frames)]
        out.append(omg4_anim)

    # Pure C++ Live Roof Drops (01697, 01695, 01673, 01674 2-man) & Throw Off Cell #6 (60355 2-man)
    roof_solo_specs = [
        ("hiac_roof_drop_stand", "HIAC: Roof-Hole Dropdown — Standing (C++ Live)", "kRoofDropStandCtrls", 60, 118, "hiac_roof_hole",
         "Pure native C++ 19-bone Roof-Hole Dropdown (Standing -> Feet, 118f @ 30Hz NM speed, mat land f=92)."),
        ("hiac_roof_drop_hang", "HIAC: Roof-Hole Hang & Drop (C++ Live)", "kRoofDropHangCtrls", 58, 114, "hiac_roof_hole",
         "Pure native C++ 19-bone Roof-Hole Hang & Drop (Crouch/Hang -> Feet, 114f @ 30Hz NM speed, mat land f=90)."),
        ("hiac_roof_crash_solo", "HIAC: Crash Through Roof — Solo (C++ Live)", "kRoofCrashSoloCtrls", 51, 100, "hiac_roof_hole",
         "Pure native C++ 19-bone Solo Crash Through Broken Roof Panel into Ring (100f @ 30Hz NM gravity, mat slam f=24)."),
    ]
    for aid, title, arr, n_kf, hdr_f, r_preset, hint in roof_solo_specs:
        ctrls = parse_ctrl_array(arr)
        if ctrls:
            kfs = build_track(ctrls, n_kf, n_kf - 1, _eval_ik_ctrl(ctrls[0]), _eval_ik_ctrl(ctrls[-1]), blend_ends=False)
            out.append(AkiAnimation(
                anim_id=aid, title=title, category="HIAC / Custom C++", source=str(roof_inl),
                frame_count=hdr_f, keyframes=kfs, ref_preset=r_preset, notes_hint=hint,
            ))

    paired_roof_specs = [
        ("hiac_roof_crash_2man", "HIAC: Two-Man Crash Through Roof (C++ Live — Attacker + Victim)",
         "kRoofCrash2AtkCtrls", "kRoofCrash2VicCtrls", 66, 130, "hiac_roof_hole",
         "Pure native C++ 19-bone Two-Man Crash Through Roof Panel into Ring (130f @ 30Hz NM gravity, vic slam f=28, atk land f=104)."),
        ("hiac_throw_off_6", "HIAC: Throw Off Cell #6 — Strike/Boot Off (C++ Live — Attacker + Victim)",
         "kThrowOff6AtkCtrls", "kThrowOff6VicCtrls", 61, 120, "hiac_throw_off",
         "Pure native C++ 19-bone Throw Off Cell #6 (120f @ 30Hz NM gravity, boot launch f=54, floor/table crash f=92)."),
    ]
    for aid, title, atk_arr, vic_arr, n_kf, hdr_f, r_preset, hint in paired_roof_specs:
        a_c = parse_ctrl_array(atk_arr)
        v_c = parse_ctrl_array(vic_arr)
        if a_c and v_c:
            a_kfs = build_track(a_c, n_kf, n_kf - 1, _eval_ik_ctrl(a_c[0]), _eval_ik_ctrl(a_c[-1]), blend_ends=False)
            v_kfs = build_track(v_c, n_kf, n_kf - 1, _eval_ik_ctrl(v_c[0]), _eval_ik_ctrl(v_c[-1]), blend_ends=False)
            v_tmp = AkiAnimation(anim_id=aid + "_v", title="Victim", category="HIAC / Custom C++",
                                 source=str(roof_inl), frame_count=hdr_f, keyframes=v_kfs, ref_preset=r_preset)
            p_anim = AkiAnimation(anim_id=aid, title=title, category="HIAC / Custom C++", source=str(roof_inl),
                                  frame_count=hdr_f, keyframes=a_kfs, ref_preset=r_preset, notes_hint=hint)
            p_anim.w13_partner_poses = [evaluate_pose_at_frame(v_tmp, float(f)) for f in range(hdr_f)]
            out.append(p_anim)
    return out


# Curated stock animations most useful for HIAC, entrances, taunts, and combat refinement
CURATED_STOCK_ANIMS: List[Tuple[int, str, str, str]] = [
    # (file_id, title, category, ref_preset)
    (0x3204, "0x3204 — Cage Climb Hold (Idle)",          "Stock Cage / Climb", "cage_wall"),
    (0x3207, "0x3207 — Cage Climb Up",                   "Stock Cage / Climb", "cage_wall"),
    (0x3208, "0x3208 — Cage Climb Down",                 "Stock Cage / Climb", "cage_wall"),
    (0x3209, "0x3209 — Cage Climb Right",                "Stock Cage / Climb", "cage_wall"),
    (0x320A, "0x320A — Cage Climb Left",                 "Stock Cage / Climb", "cage_wall"),
    (0x320E, "0x320E — Cage Climb Up (Fast)",            "Stock Cage / Climb", "cage_wall"),
    (0x320F, "0x320F — Cage Climb Down (Fast)",          "Stock Cage / Climb", "cage_wall"),
    (0x3214, "0x3214 — Cage Top Transition (41f)",       "Stock Cage / Climb", "hiac_mount"),
    (0x3249, "0x3249 — Cage Hoist Over Top (45f)",       "Stock Cage / Climb", "hiac_mount"),
    (0x32D8, "0x32D8 — AKI Native Climb Onto Roof (31f)","Stock Cage / Climb", "hiac_mount"),
    (0x32D9, "0x32D9 — AKI Native Climb Off Roof (31f)", "Stock Cage / Climb", "hiac_mount"),
    (0x32F4, "0x32F4 — Roof Edge Teeter",                "Stock Cage / Climb", "floor"),
    (0x2F14, "0x2F14 — Wall / Door Smash Impact",        "Stock Cage / Climb", "hiac_wall_crash"),
    (0x2F18, "0x2F18 — Wall / Door Groggy Leaning",      "Stock Cage / Climb", "hiac_wall_crash"),
    (0x3240, "0x3240 — Fall Off Roof Launch",            "Stock Cage / Climb", "floor"),
    (0x3242, "0x3242 — Fall Crash Landing",              "Stock Cage / Climb", "floor"),
    (0x322B, "0x322B — Roof Dive Launch",                "Stock Cage / Climb", "floor"),
    (0x322D, "0x322D — Roof Dive Splash Land",           "Stock Cage / Climb", "floor"),
    (0x31C9, "0x31C9 — Standing Combat Idle",            "Stock Combat / Stances", "floor"),
    (0x2EDF, "0x2EDF — Edge Shove / Throw",              "Stock Combat / Stances", "floor"),
    (0x2F70, "0x2F70 — Over-Top Clothesline Flip (Current Crowd Flip)", "Stock Barricade / Crowd", "barricade"),
    (0x2F6F, "0x2F6F — Over-Top Tumble Victim",                         "Stock Barricade / Crowd", "barricade"),
    (0x2EDB, "0x2EDB — Throw Out Attacker",                             "Stock Barricade / Crowd", "barricade"),
    (0x2EDC, "0x2EDC — Throw Out Victim (Current Crowd Throw-Back)",    "Stock Barricade / Crowd", "barricade"),
    (0x2F5B, "0x2F5B — Standing Vault Over Rail (Current Vault)",       "Stock Barricade / Crowd", "barricade"),
    (0x32E6, "0x32E6 — Running Hurdle Over Rail (Current Run Vault)",   "Stock Barricade / Crowd", "barricade"),
    (0x43CE, "0x43CE — Stone Cold 4-Corner Turnbuckle",  "Stock Entrances / Taunts", "floor"),
    (0x43CF, "0x43CF — The Rock Turnbuckle Pose",        "Stock Entrances / Taunts", "floor"),
    (0x446A, "0x446A — Entrance Walk Cycle (Standard)",  "Stock Entrances / Taunts", "floor"),
    (0x446B, "0x446B — Entrance Walk Cycle (Alt 1)",     "Stock Entrances / Taunts", "floor"),
    (0x446C, "0x446C — Entrance Walk Cycle (Alt 2)",     "Stock Entrances / Taunts", "floor"),
    (0x446D, "0x446D — Entrance Walk Cycle (Swagger)",   "Stock Entrances / Taunts", "floor"),
]
