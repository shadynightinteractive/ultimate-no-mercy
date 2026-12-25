"""Ultimate No Mercy — Standalone 3D Animation Inspector & Refinement Studio.

Pure native desktop app (Tkinter + ModernGL hardware-accelerated 3D, zero browser/webapp).
Features:
  - Isolated close-up 3D inspection of live C++ HIAC animations, stock No Mercy ROM
    animations (curated + any hex ID), and custom wrestler move .bin files
  - Exact 19-bone WWF No Mercy skeleton, HIAC wall/roof reference overlay, onion-skin
    ghosting, root-motion trail, L/R limb tinting, and full orbit/pan/zoom presets
  - Persistent per-animation and per-frame refinement notes saved to both
    tools/anim_viewer/anim_notes.json and tools/anim_viewer/ANIMATION_NOTES.md
    for review and revision tracking.
"""
from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import time
import tkinter as tk
from pathlib import Path
from tkinter import filedialog, messagebox, ttk
from typing import Dict, List, Optional, Tuple

from PIL import ImageTk

# Make sibling imports and tools/mod_importer importable regardless of cwd
APP_DIR = Path(__file__).resolve().parent
REPO_ROOT = APP_DIR.parent.parent
for p in (str(APP_DIR), str(REPO_ROOT)):
    if p not in sys.path:
        sys.path.insert(0, p)

from aki_anim import (
    CURATED_STOCK_ANIMS,
    AkiAnimation,
    AkiKeyframe,
    EvaluatedPose,
    compute_pelvis_trail,
    decode_aki_anim_bytes,
    evaluate_pose_at_frame,
    parse_hiac_cpp_animations,
)
import numpy as np
from gl_viewport import GLAnimViewport, RenderOptions
from notes_store import STATUS_OPTIONS, NotesStore
from tools.mod_importer.rom_extractor import AkiRom
from wwe13_anim import (
    Wwe13AnimStore,
    compute_pose_accuracy,
    evaluate_any_pose,
    evaluate_partner_pose,
    max_frame_for_anim,
)

AUTO_REF_PAIRS: Dict[str, str] = {
    "hiac_mount_roof": "w13_01671_mount",
    "hiac_dismount_roof": "w13_01672_dismount",
    "hiac_attach_wall": "w13_01671_attach",
    "hiac_detach_wall": "w13_01672_detach",
    "hiac_crash_through": "w13_60304_cell_omg_5",
    "hiac_omg4_wall_break": "w13_60303_cell_omg_4",
    "hiac_roof_drop_stand": "w13_01697_roof_hole_dropdown",
    "hiac_roof_drop_hang": "w13_01695_roof_hole_hang_drop",
    "hiac_roof_crash_solo": "w13_01673_roof_crash_through",
    "hiac_roof_crash_2man": "w13_01674_roof_2man_crash",
    "hiac_throw_off_6": "w13_60355_throw_off_6",
    "hiac_cur_hole_dropdown": "w13_01697_roof_hole_dropdown",
    "hiac_cur_throw_off_cell": "w13_60355_throw_off_6",
    "stock_0x3249": "w13_01671_mount",
    "stock_0x32D8": "w13_01671_mount",
    "stock_0x32D9": "w13_01672_dismount",
    "stock_0x3214": "w13_01532_cagetop",
    "stock_0x2F70": "w13_00813_barricade_flip",
    "stock_0x2EDC": "w13_05900_barricade_throw",
    "stock_0x2F5B": "w13_01285_vault",
    "stock_0x32E6": "w13_01285_vault",
}


# Dark studio color palette
BG_MAIN = "#12151C"
BG_PANEL = "#1A1F2B"
BG_CARD = "#222838"
BG_INPUT = "#0E1117"
FG_TEXT = "#E6ECF5"
FG_DIM = "#8E9BB0"
ACCENT = "#3B82F6"
ACCENT_GOLD = "#F5B942"
BORDER = "#2C3548"


def find_no_mercy_rom(extra_dirs: List[Path]) -> Optional[Path]:
    """Locate WWF No Mercy Rev 1 ROM across configured or repository directories."""
    env_roms = os.environ.get("UNM_ROMS_DIR")
    search_roots = list(extra_dirs) + [
        *( [Path(env_roms)] if env_roms else [] ),
        REPO_ROOT,
        REPO_ROOT / "roms",
        REPO_ROOT.parent / "roms",
    ]
    preferred = ("WWF No Mercy (USA) (Rev 1).z64", "WWF No Mercy (USA) (Rev 1).v64")
    for root in search_roots:
        if not root or not root.is_dir():
            continue
        for name in preferred:
            cand = root / name
            if cand.is_file():
                return cand
        for p in root.glob("*.z64"):
            if "no mercy" in p.name.lower() and "rev 1" in p.name.lower():
                return p
    return None


def find_hiac_cpp() -> Optional[Path]:
    cands = [
        REPO_ROOT / "exe" / "WWFNoMercyRecomp" / "src" / "main" / "native" / "native_hiac_anim.cpp",
    ]
    for c in cands:
        if c.is_file():
            return c
    return None


class AnimationLibrary:
    def __init__(self, rom_path: Optional[Path], hiac_cpp: Optional[Path]):
        self.rom_path = rom_path
        self.hiac_cpp = hiac_cpp
        self.aki_rom: Optional[AkiRom] = None
        if rom_path and rom_path.is_file():
            try:
                self.aki_rom = AkiRom(str(rom_path))
            except Exception as exc:
                print(f"[anim_viewer] Failed to load ROM {rom_path}: {exc}", file=sys.stderr)
        self.animations: List[AkiAnimation] = []
        self.by_id: Dict[str, AkiAnimation] = {}
        self.stock_kf0: Dict[int, AkiKeyframe] = {}
        self.w13_store = Wwe13AnimStore()
        self.reload()

    def _load_rom_anim(self, fid: int, title: str, cat: str, ref_preset: str) -> Optional[AkiAnimation]:
        if self.aki_rom is None or fid < 0 or fid >= self.aki_rom.count:
            return None
        raw = self.aki_rom.file(fid)
        if not raw:
            return None
        return decode_aki_anim_bytes(
            raw,
            anim_id=f"stock_0x{fid:04X}",
            title=title,
            category=cat,
            source=f"ROM file 0x{fid:04X}",
            ref_preset=ref_preset,
            raw_file_id=fid,
        )

    def reload(self) -> None:
        self.animations.clear()
        self.by_id.clear()
        self.stock_kf0.clear()

        # Pre-decode endpoint stock animations needed by native_hiac_anim.cpp
        for fid in (0x31C9, 0x3207, 0x3208):
            a = self._load_rom_anim(fid, f"0x{fid:04X}", "Stock", "floor")
            if a and a.keyframes:
                self.stock_kf0[fid] = a.keyframes[0]

        # 1. Live C++ HIAC animations parsed directly from native_hiac_anim.cpp
        if self.hiac_cpp and self.hiac_cpp.is_file():
            hiac_list = parse_hiac_cpp_animations(self.hiac_cpp, self.stock_kf0)
            for a in hiac_list:
                if a.anim_id == "hiac_crash_through":
                    self._attach_crash_through_attacker(a)
                self.add_animation(a)

        # 1b. Current In-Game HIAC Composite Previews (exact native_hiac.cpp trajectories for QA & refinement)
        cur_drop = self._build_current_hole_dropdown()
        if cur_drop is not None:
            self.add_animation(cur_drop)
        cur_throw = self._build_current_throw_off_cell()
        if cur_throw is not None:
            self.add_animation(cur_throw)

        # 2. Exact WWE '13 Reference Animations (from local m.pac / private cache)
        for a in self.w13_store.load_all_references():
            self.add_animation(a)

        # 3. Curated stock No Mercy animations
        for fid, title, cat, preset in CURATED_STOCK_ANIMS:
            a = self._load_rom_anim(fid, title, cat, preset)
            if a is not None:
                self.add_animation(a)

    def _attach_crash_through_attacker(self, anim: AkiAnimation) -> None:
        """Pair the C++ HIAC Crash-Through victim animation with a stock strong strike attacker
        (Standing Clothesline 01, 0x3AB6) + 16-frame wall-groggy (0x2F18) wind-up so both
        attacker and victim are visible together from wind-up through impact and crash-out."""
        atk = self._load_rom_anim(0x3AB6, "Standing Clothesline 01", "Stock", "floor")
        groggy = self._load_rom_anim(0x2F18, "Wall Groggy", "Stock", "floor")
        stand = self._load_rom_anim(0x31C9, "Stand Idle", "Stock", "floor")
        if atk is None:
            return

        lead_in = 16          # wind-up frames before impact (attacker f0..15, victim slumped groggy at Z=-22)
        impact_atk_f = 18.0   # exact peak clothesline contact frame in 0x3AB6
        victim_n = anim.frame_count
        total_f = lead_in + victim_n

        # Rotate attacker 180 deg around Y (facing +Z toward victim at Z=-22) and anchor so at impact_atk_f
        # the attacker's pelvis is at Z=-86 (striking arm extends cleanly to Z=-16.. -22 across victim's chest!).
        rot_y180 = np.diag([-1.0, 1.0, -1.0]).astype(np.float32)
        p_imp = evaluate_pose_at_frame(atk, impact_atk_f)
        atk_imp_x = float(-p_imp.pelvis[0])  # rotated X at impact
        atk_imp_z = float(-p_imp.pelvis[2])  # rotated Z at impact
        atk_shift_x = -atk_imp_x
        atk_shift_z = -84.0 - atk_imp_z
        atk_end_p = evaluate_pose_at_frame(atk, float(atk.frame_count - 1))
        atk_end_z_rot = float(-atk_end_p.pelvis[2]) + atk_shift_z
        atk_end_x_rot = float(-atk_end_p.pelvis[0]) + atk_shift_x

        def xform_pose(p: EvaluatedPose, shift_x: float, shift_y: float, shift_z: float, flip_y180: bool) -> EvaluatedPose:
            j = p.joints.copy()
            rm = p.rot_mats.copy()
            if flip_y180:
                j[1:20, 0] = -j[1:20, 0]
                j[1:20, 2] = -j[1:20, 2]
                for b in range(1, 20):
                    rm[b] = rm[b] @ rot_y180
            j[1:20, 0] += shift_x
            j[1:20, 1] += shift_y
            j[1:20, 2] += shift_z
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

        victim_poses: List[EvaluatedPose] = []
        attacker_poses: List[EvaluatedPose] = []
        v_f0 = evaluate_pose_at_frame(anim, 0.0)

        for f in range(total_f):
            # --- Victim pose ---
            if f < lead_in:
                if groggy is not None:
                    gp = evaluate_pose_at_frame(groggy, float(f % max(1, groggy.frame_count)))
                    # Anchor groggy slump cleanly at victim's f0 pelvis (-22) with feet on floor (Y=0)
                    sy = float(v_f0.pelvis[1] - gp.pelvis[1])
                    sz = float(v_f0.pelvis[2] - gp.pelvis[2])
                    sx = float(v_f0.pelvis[0] - gp.pelvis[0])
                    vp = xform_pose(gp, sx, sy, sz, flip_y180=False)
                else:
                    vp = v_f0
            else:
                vp = evaluate_pose_at_frame(anim, float(f - lead_in))
            victim_poses.append(vp)

            # --- Attacker pose (0x3AB6 Standing Clothesline 01 -> settle cleanly into 0x31C9 stance) ---
            af = float(f)
            if af < float(atk.frame_count):
                ap_raw = evaluate_pose_at_frame(atk, af)
                ap = xform_pose(ap_raw, atk_shift_x, 0.0, atk_shift_z, flip_y180=True)
            else:
                # Smoothly hold/settle attacker at follow-through inside the Cell watching the crash!
                if stand is not None:
                    blend_u = min(1.0, (af - float(atk.frame_count - 1)) / 8.0)
                    sp = evaluate_pose_at_frame(stand, 0.0)
                    ap_end = xform_pose(atk_end_p, atk_shift_x, 0.0, atk_shift_z, flip_y180=True)
                    ap_std = xform_pose(sp, atk_end_x_rot - float(-sp.pelvis[0]),
                                        float(ap_end.pelvis[1] - sp.pelvis[1]),
                                        min(-42.0, atk_end_z_rot) - float(-sp.pelvis[2]), flip_y180=True)
                    j = ap_end.joints * (1.0 - blend_u) + ap_std.joints * blend_u
                    rm = ap_end.rot_mats * (1.0 - blend_u) + ap_std.rot_mats * blend_u
                    ys = j[1:20, 1]
                    zs = j[1:20, 2]
                    ap = EvaluatedPose(
                        joints=j.astype(np.float32),
                        rot_mats=rm.astype(np.float32),
                        pelvis=j[1].copy(),
                        min_y=float(ys.min()),
                        max_y=float(ys.max()),
                        min_z=float(zs.min()),
                        max_z=float(zs.max()),
                    )
                else:
                    ap = xform_pose(atk_end_p, atk_shift_x, 0.0, atk_shift_z, flip_y180=True)
            attacker_poses.append(ap)

        anim.title = "HIAC: Crash Through Wall / Door (Attacker + Victim)"
        anim.frame_count = total_f
        anim.w13_exact_poses = victim_poses      # type: ignore[attr-defined]
        anim.w13_partner_poses = attacker_poses  # type: ignore[attr-defined]
        anim.notes_hint = (
            "Paired 2-man preview: Attacker (blue/silver) lands Strong Standing Clothesline (0x3AB6, f0..33) "
            "on wall-groggy Victim (0x2F18 f0..15 -> C++ kCrashThroughCtrls f16..60) blasting them through "
            "the Z=0 steel wall/door onto outside floor Z=+126. (In-game, ANY strong or running strike triggers this!)"
        )

    def _build_current_hole_dropdown(self) -> Optional[AkiAnimation]:
        """Exact replay of what native_hiac.cpp currently executes in SlotZone::DescendingRoofHole:
        plays stock 0x32D9 (kAnimClimbOffRoof) while sliding into the hole and dropping with gravity
        (vy -= 1.25f) from Roof Y=+90 down to Ring Mat Y=-290, then snaps to 0x31C9 StandIdle."""
        drop_a = self._load_rom_anim(0x32D9, "Climb Off Roof", "Stock", "floor")
        stand = self._load_rom_anim(0x31C9, "Stand Idle", "Stock", "floor")
        if drop_a is None:
            return None

        def shift_pose(p: EvaluatedPose, dy: float, dz: float) -> EvaluatedPose:
            j = p.joints.copy()
            j[1:20, 1] += dy
            j[1:20, 2] += dz
            ys, zs = j[1:20, 1], j[1:20, 2]
            return EvaluatedPose(
                joints=j.astype(np.float32), rot_mats=p.rot_mats.copy(),
                pelvis=j[1].copy(), min_y=float(ys.min()), max_y=float(ys.max()),
                min_z=float(zs.min()), max_z=float(zs.max()),
            )

        poses: List[EvaluatedPose] = []
        lift_y = 90.0
        mat_y = -290.0  # 380u drop matching roof_y(470) -> kRingMatY(90)
        vy = -2.0
        landed_at = -1
        for f in range(52):
            if landed_at < 0:
                t = min(1.0, float(f) / 14.0)
                u = t * t * (3.0 - 2.0 * t)
                dz = -40.0 * u
                if f > 10:
                    vy -= 1.25
                    lift_y += vy
                if lift_y <= mat_y:
                    lift_y = mat_y
                    landed_at = f
                    base = evaluate_pose_at_frame(stand or drop_a, 0.0)
                else:
                    base = evaluate_pose_at_frame(drop_a, float(min(f, drop_a.frame_count - 1)))
                poses.append(shift_pose(base, lift_y, dz))
            else:
                base = evaluate_pose_at_frame(stand or drop_a, float((f - landed_at) % max(1, (stand or drop_a).frame_count)))
                poses.append(shift_pose(base, mat_y, -40.0))

        anim = AkiAnimation(
            anim_id="hiac_cur_hole_dropdown",
            title="HIAC: Current Roof-Hole Dropdown (In-Game — 0x32D9 + Gravity)",
            category="HIAC / Custom C++",
            source="native_hiac.cpp::DescendingRoofHole",
            frame_count=len(poses),
            keyframes=drop_a.keyframes,
            ref_preset="hiac_roof_hole",
            notes_hint="Current in-game DescendingRoofHole (0x32D9 + gravity vy-=1.25 from Roof Y=+90 to Ring Mat Y=-290). Compare side-by-side against WWE '13 01697!",
        )
        anim.w13_exact_poses = poses  # type: ignore[attr-defined]
        return anim

    def _build_current_throw_off_cell(self) -> Optional[AkiAnimation]:
        """Exact replay of what native_hiac.cpp currently executes for RoofThrowSetup + FallingOffCell + CrashLanding:
        Attacker plays 0x2EDF edge shove at Roof Z=-52; Victim teeters (0x32F4, 26f), launches off (0x3240, 8f),
        flails in free-fall (0x3241, gravity vy-=1.35f down 470u), and crashes onto floor (0x3242, 22f)."""
        shove = self._load_rom_anim(0x2EDF, "Edge Shove", "Stock", "floor")
        stand = self._load_rom_anim(0x31C9, "Stand Idle", "Stock", "floor")
        teeter = self._load_rom_anim(0x32F4, "Edge Teeter", "Stock", "floor")
        launch = self._load_rom_anim(0x3240, "Fall Launch", "Stock", "floor")
        midair = self._load_rom_anim(0x3241, "Fall Mid-Air", "Stock", "floor")
        land = self._load_rom_anim(0x3242, "Fall Crash Land", "Stock", "floor")
        if shove is None or teeter is None or launch is None or land is None:
            return None
        if midair is None:
            midair = launch

        rot_y180 = np.diag([-1.0, 1.0, -1.0]).astype(np.float32)

        def xform(p: EvaluatedPose, dy: float, dz: float, flip180: bool) -> EvaluatedPose:
            j = p.joints.copy()
            rm = p.rot_mats.copy()
            if flip180:
                j[1:20, 0] = -j[1:20, 0]
                j[1:20, 2] = -j[1:20, 2]
                for b in range(1, 20):
                    rm[b] = rm[b] @ rot_y180
            j[1:20, 1] += dy
            j[1:20, 2] += dz
            ys, zs = j[1:20, 1], j[1:20, 2]
            return EvaluatedPose(
                joints=j.astype(np.float32), rot_mats=rm, pelvis=j[1].copy(),
                min_y=float(ys.min()), max_y=float(ys.max()), min_z=float(zs.min()), max_z=float(zs.max()),
            )

        atk_poses: List[EvaluatedPose] = []
        vic_poses: List[EvaluatedPose] = []
        roof_y = 90.0
        floor_y = -380.0  # 470u drop matching roof_y(470) -> floor(0)
        vy = 3.5
        vz = 5.8
        vic_y = roof_y
        vic_z = 0.0
        landed_f = -1

        for f in range(82):
            if f < 26:
                ap = evaluate_pose_at_frame(shove, float(min(f, shove.frame_count - 1)))
            else:
                ap = evaluate_pose_at_frame(stand or shove, float((f - 26) % max(1, (stand or shove).frame_count)))
            atk_poses.append(xform(ap, roof_y, -52.0, True))

            if f < 26:
                vp = evaluate_pose_at_frame(teeter, float(min(f, teeter.frame_count - 1)))
                vic_poses.append(xform(vp, roof_y, 0.0, False))
            elif landed_f < 0:
                ff = f - 26
                vy -= 1.35
                vic_y += vy
                vic_z += vz
                if vic_y <= floor_y:
                    vic_y = floor_y
                    landed_f = f
                    vp = evaluate_pose_at_frame(land, 0.0)
                elif ff < 8:
                    vp = evaluate_pose_at_frame(launch, float(min(ff, launch.frame_count - 1)))
                else:
                    vp = evaluate_pose_at_frame(midair, float((ff - 8) % max(1, midair.frame_count)))
                vic_poses.append(xform(vp, vic_y, vic_z, False))
            else:
                lf = f - landed_f
                vp = evaluate_pose_at_frame(land, float(min(lf, land.frame_count - 1)))
                vic_poses.append(xform(vp, floor_y, vic_z, False))

        anim = AkiAnimation(
            anim_id="hiac_cur_throw_off_cell",
            title="HIAC: Current Throw Off Cell (In-Game — Attacker + Victim)",
            category="HIAC / Custom C++",
            source="native_hiac.cpp::RoofThrowSetup+FallingOffCell",
            frame_count=len(atk_poses),
            keyframes=shove.keyframes,
            ref_preset="hiac_throw_off",
            notes_hint="Current in-game Throw Off Cell (0x2EDF shove + 0x32F4 teeter -> 0x3240/0x3241/0x3242 fall). Compare side-by-side against WWE '13 60350..60355!",
        )
        anim.w13_exact_poses = atk_poses      # type: ignore[attr-defined]
        anim.w13_partner_poses = vic_poses    # type: ignore[attr-defined]
        return anim

    def add_animation(self, anim: AkiAnimation) -> None:
        if anim.anim_id in self.by_id:
            idx = next((i for i, x in enumerate(self.animations) if x.anim_id == anim.anim_id), -1)
            if idx >= 0:
                self.animations[idx] = anim
        else:
            self.animations.append(anim)
        self.by_id[anim.anim_id] = anim

    def load_hex_id(self, hex_str: str) -> Optional[AkiAnimation]:
        s = hex_str.strip().lower().replace("0x", "")
        if not s:
            return None
        fid = int(s, 16)
        aid = f"stock_0x{fid:04X}"
        if aid in self.by_id:
            return self.by_id[aid]
        a = self._load_rom_anim(fid, f"0x{fid:04X} — ROM Animation", "Loaded by Hex ID", "floor")
        if a is not None:
            self.add_animation(a)
        return a

    def load_bin_file(self, bin_path: Path) -> Optional[AkiAnimation]:
        raw = bin_path.read_bytes()
        aid = f"file_{bin_path.stem}"
        a = decode_aki_anim_bytes(
            raw,
            anim_id=aid,
            title=f"File: {bin_path.name}",
            category="Custom .bin Files",
            source=str(bin_path),
            ref_preset="floor",
        )
        if a is not None:
            self.add_animation(a)
        return a


class AnimViewerApp:
    def __init__(self, root: tk.Tk, lib: AnimationLibrary, notes: NotesStore):
        self.root = root
        self.lib = lib
        self.notes = notes
        self.root.title("Ultimate No Mercy — 3D Animation Inspector & Refinement Studio")
        self.root.geometry("1480x880")
        self.root.minsize(1160, 700)
        self.root.configure(bg=BG_MAIN)

        self.gl = GLAnimViewport(760, 560)
        self.opts = RenderOptions()
        self.current_anim: Optional[AkiAnimation] = None
        self.current_trail = None
        self.ref_anim: Optional[AkiAnimation] = None
        self.ref_trail = None
        self._ref_choice_ids: List[str] = []
        self.frame_f: float = 0.0
        self.playing: bool = True
        self.loop: bool = True
        self.speed: float = 1.0
        self.last_tick: float = time.perf_counter()
        self._photo_ref: Optional[ImageTk.PhotoImage] = None
        self._drag_mode: Optional[str] = None
        self._drag_last: Tuple[int, int] = (0, 0)
        self._filtered_anims: List[AkiAnimation] = []
        self._suppress_notes_save = False

        self._setup_style()
        self._build_ui()
        self._bind_keys()
        self._refresh_anim_list()

        if self._filtered_anims:
            start_anim = self.lib.by_id.get("hiac_throw_off_6") or self._filtered_anims[0]
            self._select_anim(start_anim)
            if start_anim in self._filtered_anims:
                idx = self._filtered_anims.index(start_anim)
                self.anim_listbox.selection_clear(0, tk.END)
                self.anim_listbox.selection_set(idx)
                self.anim_listbox.see(idx)

        self.root.protocol("WM_DELETE_WINDOW", self._on_close)
        self.root.after(16, self._loop_tick)

    def _setup_style(self) -> None:
        st = ttk.Style(self.root)
        st.theme_use("clam")
        st.configure(".", background=BG_PANEL, foreground=FG_TEXT, fieldbackground=BG_INPUT, bordercolor=BORDER)
        st.configure("TFrame", background=BG_PANEL)
        st.configure("Main.TFrame", background=BG_MAIN)
        st.configure("Card.TFrame", background=BG_CARD)
        st.configure("TLabel", background=BG_PANEL, foreground=FG_TEXT, font=("Segoe UI", 9))
        st.configure("Title.TLabel", background=BG_PANEL, foreground=FG_TEXT, font=("Segoe UI", 10, "bold"))
        st.configure("Dim.TLabel", background=BG_PANEL, foreground=FG_DIM, font=("Segoe UI", 8))
        st.configure("TButton", background=BG_CARD, foreground=FG_TEXT, padding=(8, 4), font=("Segoe UI", 9))
        st.map("TButton", background=[("active", "#303A52"), ("pressed", ACCENT)])
        st.configure("Accent.TButton", background=ACCENT, foreground="#FFFFFF", padding=(10, 4), font=("Segoe UI", 9, "bold"))
        st.map("Accent.TButton", background=[("active", "#2563EB")])
        st.configure("TCheckbutton", background=BG_PANEL, foreground=FG_TEXT, font=("Segoe UI", 9))
        st.configure("TCombobox", fieldbackground=BG_INPUT, background=BG_CARD, foreground=FG_TEXT)
        st.configure("TEntry", fieldbackground=BG_INPUT, foreground=FG_TEXT, insertcolor=FG_TEXT)
        st.configure("Horizontal.TScale", background=BG_PANEL, troughcolor=BG_INPUT)

    def _build_ui(self) -> None:
        # Top toolbar
        top = tk.Frame(self.root, bg=BG_PANEL, height=42, highlightbackground=BORDER, highlightthickness=1)
        top.pack(side=tk.TOP, fill=tk.X)
        tk.Label(top, text="ULTIMATE NO MERCY  |  ANIMATION INSPECTOR", bg=BG_PANEL, fg=ACCENT_GOLD,
                 font=("Segoe UI", 10, "bold")).pack(side=tk.LEFT, padx=12, pady=8)

        ttk.Button(top, text="Reload C++ (F5)", command=self._reload_cpp).pack(side=tk.LEFT, padx=4)
        ttk.Button(top, text="Open .bin...", command=self._open_bin_dialog).pack(side=tk.LEFT, padx=4)

        tk.Label(top, text="ROM Hex ID:", bg=BG_PANEL, fg=FG_DIM, font=("Segoe UI", 9)).pack(side=tk.LEFT, padx=(14, 4))
        self.hex_var = tk.StringVar()
        hex_ent = ttk.Entry(top, textvariable=self.hex_var, width=10)
        hex_ent.pack(side=tk.LEFT, padx=2)
        hex_ent.bind("<Return>", lambda _e: self._load_hex_id())
        ttk.Button(top, text="Load ID", command=self._load_hex_id).pack(side=tk.LEFT, padx=4)

        self.rom_status_lbl = tk.Label(
            top,
            text=f"ROM: {self.lib.rom_path.name}" if self.lib.rom_path else "ROM: Not found",
            bg=BG_PANEL, fg="#6EE7B7" if self.lib.rom_path else "#FCA5A5", font=("Segoe UI", 8),
        )
        self.rom_status_lbl.pack(side=tk.RIGHT, padx=12)

        # Main 3-pane body
        body = tk.Frame(self.root, bg=BG_MAIN)
        body.pack(side=tk.TOP, fill=tk.BOTH, expand=True, padx=6, pady=6)

        # ---------------- LEFT: Animation Library ----------------
        left = tk.Frame(body, bg=BG_PANEL, width=290, highlightbackground=BORDER, highlightthickness=1)
        left.pack(side=tk.LEFT, fill=tk.Y, padx=(0, 6))
        left.pack_propagate(False)

        tk.Label(left, text="ANIMATIONS", bg=BG_PANEL, fg=FG_TEXT, font=("Segoe UI", 9, "bold")).pack(anchor="w", padx=10, pady=(8, 4))

        self.cat_var = tk.StringVar(value="HIAC / Custom C++")
        self.cat_combo = ttk.Combobox(
            left, textvariable=self.cat_var, state="readonly",
            values=["HIAC / Custom C++", "All", "WWE '13 HIAC Throw Off Cell", "WWE '13 HIAC Roof Drop",
                    "WWE '13 HIAC OMG! Wall Break", "WWE '13 Reference", "WWE '13 Barricade / Over-Top",
                    "Stock Barricade / Crowd", "Stock Cage / Climb",
                    "Stock Entrances / Taunts", "Stock Combat / Stances", "Loaded by Hex ID",
                    "Custom .bin Files", "Noted Only"],
        )
        self.cat_combo.pack(fill=tk.X, padx=10, pady=(0, 6))
        self.cat_combo.bind("<<ComboboxSelected>>", lambda _e: self._refresh_anim_list())

        search_row = tk.Frame(left, bg=BG_PANEL)
        search_row.pack(fill=tk.X, padx=10, pady=(0, 6))
        tk.Label(search_row, text="Filter:", bg=BG_PANEL, fg=FG_DIM, font=("Segoe UI", 8)).pack(side=tk.LEFT)
        self.search_var = tk.StringVar()
        self.search_var.trace_add("write", lambda *_: self._refresh_anim_list())
        ttk.Entry(search_row, textvariable=self.search_var).pack(side=tk.LEFT, fill=tk.X, expand=True, padx=(6, 0))

        list_wrap = tk.Frame(left, bg=BG_INPUT)
        list_wrap.pack(fill=tk.BOTH, expand=True, padx=10, pady=(0, 10))
        self.anim_listbox = tk.Listbox(
            list_wrap, bg=BG_INPUT, fg=FG_TEXT, selectbackground=ACCENT, selectforeground="#FFFFFF",
            borderwidth=0, highlightthickness=0, font=("Segoe UI", 9), activestyle="none",
        )
        sb = ttk.Scrollbar(list_wrap, orient=tk.VERTICAL, command=self.anim_listbox.yview)
        self.anim_listbox.configure(yscrollcommand=sb.set)
        self.anim_listbox.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        sb.pack(side=tk.RIGHT, fill=tk.Y)
        self.anim_listbox.bind("<<ListboxSelect>>", self._on_listbox_select)

        # ---------------- RIGHT: Refinement Notes (AI-Readable) ----------------
        right = tk.Frame(body, bg=BG_PANEL, width=360, highlightbackground=BORDER, highlightthickness=1)
        right.pack(side=tk.RIGHT, fill=tk.Y, padx=(6, 0))
        right.pack_propagate(False)

        hdr_r = tk.Frame(right, bg=BG_PANEL)
        hdr_r.pack(fill=tk.X, padx=10, pady=(8, 4))
        tk.Label(hdr_r, text="REFINEMENT NOTES", bg=BG_PANEL, fg=ACCENT_GOLD,
                 font=("Segoe UI", 9, "bold")).pack(side=tk.LEFT)

        status_row = tk.Frame(right, bg=BG_PANEL)
        status_row.pack(fill=tk.X, padx=10, pady=(2, 6))
        tk.Label(status_row, text="Status:", bg=BG_PANEL, fg=FG_DIM, font=("Segoe UI", 9)).pack(side=tk.LEFT)
        self.status_var = tk.StringVar(value=STATUS_OPTIONS[0])
        self.status_combo = ttk.Combobox(status_row, textvariable=self.status_var, state="readonly", values=STATUS_OPTIONS, width=18)
        self.status_combo.pack(side=tk.LEFT, padx=6)
        self.status_combo.bind("<<ComboboxSelected>>", lambda _e: self._save_general_notes())

        self.saved_badge = tk.Label(status_row, text="Saved", bg=BG_PANEL, fg="#6EE7B7", font=("Segoe UI", 8))
        self.saved_badge.pack(side=tk.RIGHT)

        tk.Label(right, text="Overall Notes for This Animation:", bg=BG_PANEL, fg=FG_DIM,
                 font=("Segoe UI", 8, "bold")).pack(anchor="w", padx=10, pady=(2, 2))
        self.general_text = tk.Text(
            right, height=7, bg=BG_INPUT, fg=FG_TEXT, insertbackground=FG_TEXT,
            relief=tk.FLAT, font=("Segoe UI", 9), wrap=tk.WORD, padx=6, pady=6,
            highlightbackground=BORDER, highlightthickness=1,
        )
        self.general_text.pack(fill=tk.X, padx=10, pady=(0, 6))
        self.general_text.bind("<KeyRelease>", lambda _e: self._schedule_general_save())

        gen_btns = tk.Frame(right, bg=BG_PANEL)
        gen_btns.pack(fill=tk.X, padx=10, pady=(0, 8))
        ttk.Button(gen_btns, text="Save Notes", style="Accent.TButton", command=self._save_general_notes).pack(side=tk.LEFT)
        ttk.Button(gen_btns, text="Open ANIMATION_NOTES.md", command=self._open_notes_md).pack(side=tk.RIGHT)

        # Frame-specific note entry
        tk.Label(right, text="Add Frame-Specific Note (stamps current frame & pelvis XYZ):", bg=BG_PANEL, fg=FG_DIM,
                 font=("Segoe UI", 8, "bold")).pack(anchor="w", padx=10, pady=(4, 2))
        self.frame_note_var = tk.StringVar()
        fn_entry = ttk.Entry(right, textvariable=self.frame_note_var)
        fn_entry.pack(fill=tk.X, padx=10, pady=(0, 4))
        fn_entry.bind("<Return>", lambda _e: self._add_frame_note())

        fn_btn_row = tk.Frame(right, bg=BG_PANEL)
        fn_btn_row.pack(fill=tk.X, padx=10, pady=(0, 6))
        self.add_fn_btn = ttk.Button(fn_btn_row, text="+ Add Note @ Frame 0", style="Accent.TButton", command=self._add_frame_note)
        self.add_fn_btn.pack(side=tk.LEFT)
        ttk.Button(fn_btn_row, text="Delete Selected", command=self._delete_selected_frame_note).pack(side=tk.RIGHT)

        tk.Label(right, text="Frame Notes (click a note to jump straight to that frame):", bg=BG_PANEL, fg=FG_DIM,
                 font=("Segoe UI", 8)).pack(anchor="w", padx=10, pady=(2, 2))
        fn_wrap = tk.Frame(right, bg=BG_INPUT)
        fn_wrap.pack(fill=tk.BOTH, expand=True, padx=10, pady=(0, 6))
        self.frame_notes_list = tk.Listbox(
            fn_wrap, bg=BG_INPUT, fg=FG_TEXT, selectbackground="#334155", selectforeground=ACCENT_GOLD,
            borderwidth=0, highlightthickness=0, font=("Segoe UI", 9), activestyle="none",
        )
        fsb = ttk.Scrollbar(fn_wrap, orient=tk.VERTICAL, command=self.frame_notes_list.yview)
        self.frame_notes_list.configure(yscrollcommand=fsb.set)
        self.frame_notes_list.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        fsb.pack(side=tk.RIGHT, fill=tk.Y)
        self.frame_notes_list.bind("<<ListboxSelect>>", self._on_frame_note_click)

        tk.Label(
            right,
            text=f"Saved to: {self.notes.md_path.name}",
            bg=BG_PANEL, fg=FG_DIM, font=("Segoe UI", 8),
        ).pack(anchor="w", padx=10, pady=(0, 8))

        # ---------------- CENTER: 3D Viewport + Controls + Timeline ----------------
        center = tk.Frame(body, bg=BG_PANEL, highlightbackground=BORDER, highlightthickness=1)
        center.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)

        # Camera & Display options top strip
        cam_bar = tk.Frame(center, bg=BG_PANEL)
        cam_bar.pack(fill=tk.X, padx=8, pady=(6, 4))
        tk.Label(cam_bar, text="Cam:", bg=BG_PANEL, fg=FG_DIM, font=("Segoe UI", 8, "bold")).pack(side=tk.LEFT, padx=(0, 4))
        for label, preset in [
            ("3/4", "3/4"), ("Side R", "side_r"), ("Side L", "side_l"),
            ("Front", "front"), ("Back", "back"), ("Top", "top"), ("Close-Up", "closeup"),
        ]:
            ttk.Button(cam_bar, text=label, width=7 if label != "Close-Up" else 9,
                       command=lambda p=preset: self._set_cam(p)).pack(side=tk.LEFT, padx=2)

        tk.Label(cam_bar, text="Ref:", bg=BG_PANEL, fg=FG_DIM, font=("Segoe UI", 8, "bold")).pack(side=tk.LEFT, padx=(10, 4))
        self.ref_var = tk.StringVar(value="Auto")
        ref_cb = ttk.Combobox(cam_bar, textvariable=self.ref_var, state="readonly", width=15,
                              values=["Auto", "Barricade (105u)", "HIAC Mount/Roof", "HIAC Attach", "Cage Wall", "Floor Only"])
        ref_cb.pack(side=tk.LEFT, padx=2)
        ref_cb.bind("<<ComboboxSelected>>", lambda _e: self._apply_toggles())

        # Visual toggle row
        tog_bar = tk.Frame(center, bg=BG_PANEL)
        tog_bar.pack(fill=tk.X, padx=8, pady=(0, 3))
        self.v_mannequin = tk.BooleanVar(value=True)
        self.v_skeleton = tk.BooleanVar(value=False)
        self.v_onion = tk.BooleanVar(value=False)
        self.v_trail = tk.BooleanVar(value=True)
        self.v_lrtint = tk.BooleanVar(value=True)
        self.v_follow = tk.BooleanVar(value=True)
        self.v_grid = tk.BooleanVar(value=True)
        for text, var in [
            ("Mannequin", self.v_mannequin), ("Skeleton", self.v_skeleton),
            ("Onion Skin", self.v_onion), ("Root Trail", self.v_trail),
            ("L/R Tint", self.v_lrtint), ("Follow Pelvis", self.v_follow),
            ("Grid", self.v_grid),
        ]:
            ttk.Checkbutton(tog_bar, text=text, variable=var, command=self._apply_toggles).pack(side=tk.LEFT, padx=5)

        # Compare / WWE '13 Side-by-Side & Overlap bar
        cmp_bar = tk.Frame(center, bg=BG_CARD, highlightbackground=BORDER, highlightthickness=1)
        cmp_bar.pack(fill=tk.X, padx=8, pady=(0, 4))
        tk.Label(cmp_bar, text="Compare:", bg=BG_CARD, fg=ACCENT_GOLD, font=("Segoe UI", 8, "bold")).pack(side=tk.LEFT, padx=(8, 4), pady=4)
        self.cmp_mode_var = tk.StringVar(value="Side-by-Side" if self.lib.w13_store.is_available() else "Single")
        cmp_cb = ttk.Combobox(cmp_bar, textvariable=self.cmp_mode_var, state="readonly", width=12,
                              values=["Single", "Side-by-Side", "Overlap"])
        cmp_cb.pack(side=tk.LEFT, padx=2, pady=3)
        cmp_cb.bind("<<ComboboxSelected>>", lambda _e: self._apply_toggles())

        tk.Label(cmp_bar, text="Ref:", bg=BG_CARD, fg=FG_DIM, font=("Segoe UI", 8)).pack(side=tk.LEFT, padx=(8, 3))
        self.ref_anim_var = tk.StringVar(value="Auto-Pair (WWE '13)")
        self.ref_anim_combo = ttk.Combobox(cmp_bar, textvariable=self.ref_anim_var, state="readonly", width=32)
        self.ref_anim_combo.pack(side=tk.LEFT, padx=2, pady=3)
        self.ref_anim_combo.bind("<<ComboboxSelected>>", lambda _e: self._on_ref_anim_select())

        tk.Label(cmp_bar, text="Offset:", bg=BG_CARD, fg=FG_DIM, font=("Segoe UI", 8)).pack(side=tk.LEFT, padx=(8, 2))
        self.ref_offset_var = tk.IntVar(value=0)
        off_spin = tk.Spinbox(cmp_bar, from_=-25, to=25, width=4, textvariable=self.ref_offset_var,
                              bg=BG_INPUT, fg=FG_TEXT, buttonbackground=BG_PANEL, relief=tk.FLAT,
                              command=self._render_now)
        off_spin.pack(side=tk.LEFT, padx=2)
        off_spin.bind("<Return>", lambda _e: self._render_now())

        tk.Label(cmp_bar, text="Alpha:", bg=BG_CARD, fg=FG_DIM, font=("Segoe UI", 8)).pack(side=tk.LEFT, padx=(8, 2))
        self.ref_alpha_var = tk.DoubleVar(value=0.52)
        ttk.Scale(cmp_bar, from_=0.15, to=0.90, length=68, variable=self.ref_alpha_var,
                  command=lambda _v: self._apply_toggles()).pack(side=tk.LEFT, padx=2)

        self.v_align_pelvis = tk.BooleanVar(value=False)
        self.v_err_lines = tk.BooleanVar(value=True)
        ttk.Checkbutton(cmp_bar, text="Align Pelvis", variable=self.v_align_pelvis, command=self._apply_toggles).pack(side=tk.LEFT, padx=5)
        ttk.Checkbutton(cmp_bar, text="Error Lines", variable=self.v_err_lines, command=self._apply_toggles).pack(side=tk.LEFT, padx=4)

        # 3D Canvas
        self.canvas = tk.Canvas(center, bg="#151820", highlightthickness=0, cursor="fleur")
        self.canvas.pack(fill=tk.BOTH, expand=True, padx=8, pady=4)
        self.canvas.bind("<Configure>", self._on_canvas_resize)
        self.canvas.bind("<ButtonPress-1>", self._on_mouse_down)
        self.canvas.bind("<B1-Motion>", self._on_mouse_move)
        self.canvas.bind("<ButtonPress-3>", self._on_rmouse_down)
        self.canvas.bind("<B3-Motion>", self._on_mouse_move)
        self.canvas.bind("<ButtonPress-2>", self._on_rmouse_down)
        self.canvas.bind("<B2-Motion>", self._on_mouse_move)
        self.canvas.bind("<MouseWheel>", self._on_mouse_wheel)

        # Telemetry & hint strip
        self.telem_lbl = tk.Label(
            center, text="Left-drag: Orbit | Right-drag: Pan | Scroll: Zoom | Space: Play/Pause | Left/Right: Step Frame",
            bg=BG_CARD, fg=FG_TEXT, font=("Consolas", 9), anchor="w", padx=10, pady=4,
        )
        self.telem_lbl.pack(fill=tk.X, padx=8, pady=(2, 4))

        # Timeline note-marker bar + scrubber
        self.marker_canvas = tk.Canvas(center, height=14, bg=BG_PANEL, highlightthickness=0)
        self.marker_canvas.pack(fill=tk.X, padx=16, pady=(0, 0))

        self.scrub_var = tk.DoubleVar(value=0.0)
        self.scrubber = ttk.Scale(center, from_=0.0, to=44.0, variable=self.scrub_var, command=self._on_scrub)
        self.scrubber.pack(fill=tk.X, padx=12, pady=(0, 4))

        # Transport buttons
        ctrl = tk.Frame(center, bg=BG_PANEL)
        ctrl.pack(fill=tk.X, padx=10, pady=(0, 8))
        self.play_btn = ttk.Button(ctrl, text="Pause (Space)", style="Accent.TButton", width=14, command=self._toggle_play)
        self.play_btn.pack(side=tk.LEFT, padx=2)
        ttk.Button(ctrl, text="|<", width=4, command=lambda: self._jump_frame(0)).pack(side=tk.LEFT, padx=2)
        ttk.Button(ctrl, text="< Frame", width=8, command=lambda: self._step_frame(-1)).pack(side=tk.LEFT, padx=2)
        ttk.Button(ctrl, text="Frame >", width=8, command=lambda: self._step_frame(1)).pack(side=tk.LEFT, padx=2)
        ttk.Button(ctrl, text=">|", width=4, command=self._jump_end).pack(side=tk.LEFT, padx=2)

        self.loop_var = tk.BooleanVar(value=True)
        ttk.Checkbutton(ctrl, text="Loop", variable=self.loop_var, command=self._apply_toggles).pack(side=tk.LEFT, padx=(10, 4))

        tk.Label(ctrl, text="Speed:", bg=BG_PANEL, fg=FG_DIM, font=("Segoe UI", 9)).pack(side=tk.LEFT, padx=(8, 4))
        self.speed_var = tk.StringVar(value="1.0x")
        spd_cb = ttk.Combobox(ctrl, textvariable=self.speed_var, state="readonly", width=6,
                              values=["0.1x", "0.25x", "0.5x", "1.0x", "1.5x"])
        spd_cb.pack(side=tk.LEFT)
        spd_cb.bind("<<ComboboxSelected>>", self._on_speed_change)

        self.anim_info_lbl = tk.Label(ctrl, text="", bg=BG_PANEL, fg=FG_DIM, font=("Segoe UI", 8))
        self.anim_info_lbl.pack(side=tk.RIGHT, padx=4)

        self._general_save_after: Optional[str] = None

    def _bind_keys(self) -> None:
        def not_typing() -> bool:
            w = self.root.focus_get()
            return not isinstance(w, (tk.Text, tk.Entry, ttk.Entry))

        self.root.bind("<space>", lambda _e: self._toggle_play() if not_typing() else None)
        self.root.bind("<Left>", lambda _e: self._step_frame(-1) if not_typing() else None)
        self.root.bind("<Right>", lambda _e: self._step_frame(1) if not_typing() else None)
        self.root.bind("<Shift-Left>", lambda _e: self._step_frame(-2) if not_typing() else None)
        self.root.bind("<Shift-Right>", lambda _e: self._step_frame(2) if not_typing() else None)
        self.root.bind("<F5>", lambda _e: self._reload_cpp())

    def _refresh_anim_list(self) -> None:
        cat = self.cat_var.get()
        q = self.search_var.get().strip().lower()
        items: List[AkiAnimation] = []
        for a in self.lib.animations:
            if cat == "Noted Only":
                if not self.notes.has_notes(a.anim_id):
                    continue
            elif cat != "All" and a.category != cat:
                continue
            if q and q not in a.title.lower() and q not in a.anim_id.lower() and q not in a.category.lower():
                continue
            items.append(a)
        self._filtered_anims = items
        self.anim_listbox.delete(0, tk.END)
        for a in items:
            mark = "* " if self.notes.has_notes(a.anim_id) else "  "
            self.anim_listbox.insert(tk.END, f"{mark}{a.title} ({a.frame_count}f)")
        self._refresh_ref_combo()

    def _refresh_ref_combo(self) -> None:
        choices = ["Auto-Pair (WWE '13)"]
        ids = ["__auto__"]
        for a in self.lib.animations:
            if a.category.startswith("WWE '13"):
                choices.append(a.title)
                ids.append(a.anim_id)
        for a in self.lib.animations:
            if not a.category.startswith("WWE '13"):
                choices.append(a.title)
                ids.append(a.anim_id)
        self._ref_choice_ids = ids
        self.ref_anim_combo.configure(values=choices)
        if self.ref_anim_var.get() not in choices:
            self.ref_anim_var.set("Auto-Pair (WWE '13)")

    def _resolve_ref_anim(self) -> Optional[AkiAnimation]:
        if self.current_anim is None:
            return None
        vals = list(self.ref_anim_combo.cget("values"))
        cur = self.ref_anim_var.get()
        if cur in vals:
            idx = vals.index(cur)
            rid = self._ref_choice_ids[idx]
            if rid != "__auto__":
                return self.lib.by_id.get(rid)
        auto_id = AUTO_REF_PAIRS.get(self.current_anim.anim_id)
        if auto_id and auto_id in self.lib.by_id:
            return self.lib.by_id[auto_id]
        if self.current_anim.category not in ("WWE '13 Reference", "WWE '13 Barricade / Over-Top"):
            return self.lib.by_id.get("w13_01671_mount")
        return None

    def _on_ref_anim_select(self) -> None:
        self.ref_anim = self._resolve_ref_anim()
        self.ref_trail = compute_pelvis_trail(self.ref_anim) if self.ref_anim else None
        self._render_now()

    def _on_listbox_select(self, _e=None) -> None:
        sel = self.anim_listbox.curselection()
        if not sel:
            return
        idx = int(sel[0])
        if 0 <= idx < len(self._filtered_anims):
            self._select_anim(self._filtered_anims[idx])

    def _select_anim(self, anim: AkiAnimation) -> None:
        self.current_anim = anim
        self.current_trail = compute_pelvis_trail(anim)
        self.ref_anim = self._resolve_ref_anim()
        self.ref_trail = compute_pelvis_trail(self.ref_anim) if self.ref_anim else None
        self.frame_f = 0.0
        max_f = max(1.0, max_frame_for_anim(anim))
        self.scrubber.configure(to=float(max_f))
        self.scrub_var.set(0.0)
        self._apply_toggles()
        self._load_notes_for_current()
        self.anim_info_lbl.configure(text=f"{anim.frame_count}f ({len(anim.keyframes)} KF)  |  {anim.source}")
        self._render_now()

    def _apply_toggles(self) -> None:
        self.opts.show_mannequin = self.v_mannequin.get()
        self.opts.show_skeleton = self.v_skeleton.get()
        self.opts.show_onion_skin = self.v_onion.get()
        self.opts.show_root_trail = self.v_trail.get()
        self.opts.lr_tint = self.v_lrtint.get()
        self.opts.follow_pelvis = self.v_follow.get()
        self.opts.show_floor_grid = self.v_grid.get()
        self.loop = self.loop_var.get()

        cmap = {"Single": "single", "Side-by-Side": "side_by_side", "Overlap": "overlap"}
        self.opts.compare_mode = cmap.get(self.cmp_mode_var.get(), "single")
        self.opts.ref_alpha = float(self.ref_alpha_var.get())
        self.opts.align_pelvis = self.v_align_pelvis.get()
        self.opts.show_error_lines = self.v_err_lines.get()

        rmap = {
            "Barricade (105u)": "barricade",
            "HIAC Mount/Roof": "hiac_mount",
            "HIAC Attach": "hiac_attach",
            "Cage Wall": "cage_wall",
            "Floor Only": "floor",
        }
        rv = self.ref_var.get()
        if rv == "Auto" and self.current_anim is not None:
            self.opts.ref_preset = self.current_anim.ref_preset
        else:
            self.opts.ref_preset = rmap.get(rv, "floor")
        self.opts.show_ref_prop = (self.opts.ref_preset != "floor")
        self._render_now()

    def _set_cam(self, preset: str) -> None:
        self.gl.set_preset(preset)
        self._render_now()

    def _on_canvas_resize(self, ev) -> None:
        if ev.width >= 64 and ev.height >= 64:
            self.gl.resize(ev.width, ev.height)
            self._render_now()

    def _on_mouse_down(self, ev) -> None:
        self._drag_mode = "pan" if (ev.state & 0x0001) else "orbit"
        self._drag_last = (ev.x, ev.y)
        self.canvas.focus_set()

    def _on_rmouse_down(self, ev) -> None:
        self._drag_mode = "pan"
        self._drag_last = (ev.x, ev.y)
        self.canvas.focus_set()

    def _on_mouse_move(self, ev) -> None:
        dx = ev.x - self._drag_last[0]
        dy = ev.y - self._drag_last[1]
        self._drag_last = (ev.x, ev.y)
        if self._drag_mode == "orbit":
            self.gl.orbit(dx, dy)
        elif self._drag_mode == "pan":
            self.gl.pan(dx, dy)
        self._render_now()

    def _on_mouse_wheel(self, ev) -> None:
        self.gl.zoom(ev.delta)
        self._render_now()

    def _toggle_play(self) -> None:
        self.playing = not self.playing
        self.play_btn.configure(text="Pause (Space)" if self.playing else "Play (Space)")
        self.last_tick = time.perf_counter()

    def _on_speed_change(self, _e=None) -> None:
        try:
            self.speed = float(self.speed_var.get().replace("x", ""))
        except ValueError:
            self.speed = 1.0

    def _jump_frame(self, f: float) -> None:
        if self.current_anim is None:
            return
        max_f = max_frame_for_anim(self.current_anim)
        self.frame_f = max(0.0, min(max_f, float(f)))
        self.scrub_var.set(self.frame_f)
        self._render_now()

    def _jump_end(self) -> None:
        if self.current_anim is not None:
            self._jump_frame(max_frame_for_anim(self.current_anim))

    def _step_frame(self, delta: int) -> None:
        self.playing = False
        self.play_btn.configure(text="Play (Space)")
        self._jump_frame(round(self.frame_f) + delta)

    def _on_scrub(self, val_str: str) -> None:
        try:
            self.frame_f = float(val_str)
            self._render_now()
        except ValueError:
            pass

    def _reload_cpp(self) -> None:
        keep_id = self.current_anim.anim_id if self.current_anim else None
        keep_f = self.frame_f
        self.lib.reload()
        self._refresh_anim_list()
        if keep_id and keep_id in self.lib.by_id:
            self._select_anim(self.lib.by_id[keep_id])
            self._jump_frame(keep_f)
        self.saved_badge.configure(text="C++ Reloaded", fg="#93C5FD")

    def _load_hex_id(self) -> None:
        try:
            anim = self.lib.load_hex_id(self.hex_var.get())
        except Exception as exc:
            messagebox.showerror("Invalid Hex ID", f"Could not parse hex ID: {exc}")
            return
        if anim is None:
            messagebox.showwarning("Not Found", f"Animation ID '{self.hex_var.get()}' could not be decoded from the ROM.")
            return
        self.cat_var.set("All")
        self._refresh_anim_list()
        self._select_anim(anim)

    def _open_bin_dialog(self) -> None:
        p = filedialog.askopenfilename(
            title="Open AKI Animation .bin",
            filetypes=[("AKI Animation Binary", "*.bin"), ("All Files", "*.*")],
        )
        if not p:
            return
        anim = self.lib.load_bin_file(Path(p))
        if anim is None:
            messagebox.showerror("Decode Failed", f"Could not decode AKI 19-bone animation from:\n{p}")
            return
        self.cat_var.set("All")
        self._refresh_anim_list()
        self._select_anim(anim)

    # ---------------- Notes UI ----------------
    def _load_notes_for_current(self) -> None:
        if self.current_anim is None:
            return
        self._suppress_notes_save = True
        e = self.notes.get_entry(self.current_anim.anim_id, self.current_anim.title,
                                 self.current_anim.category, self.current_anim.source)
        self.status_var.set(e.get("status", STATUS_OPTIONS[0]))
        self.general_text.delete("1.0", tk.END)
        self.general_text.insert("1.0", e.get("general_notes", ""))
        self._refresh_frame_notes_list(e.get("frame_notes", []))
        self._suppress_notes_save = False
        self.saved_badge.configure(text="Saved", fg="#6EE7B7")

    def _refresh_frame_notes_list(self, fns: List[dict]) -> None:
        self.frame_notes_list.delete(0, tk.END)
        for fn in fns:
            self.frame_notes_list.insert(tk.END, f"[F{fn['frame']:02d} / KF{fn['kf']:02d}]  {fn['text']}")
        self._draw_timeline_markers(fns)

    def _draw_timeline_markers(self, fns: List[dict]) -> None:
        self.marker_canvas.delete("all")
        if self.current_anim is None or not fns:
            return
        w = max(100, self.marker_canvas.winfo_width())
        max_f = max(1.0, float((len(self.current_anim.keyframes) - 1) * 2))
        for fn in fns:
            x = int(round((fn["frame"] / max_f) * (w - 16))) + 8
            self.marker_canvas.create_oval(x - 4, 3, x + 4, 11, fill=ACCENT_GOLD, outline="#FFFFFF", width=1)

    def _schedule_general_save(self) -> None:
        if self._suppress_notes_save:
            return
        self.saved_badge.configure(text="Unsaved...", fg=ACCENT_GOLD)
        if self._general_save_after is not None:
            self.root.after_cancel(self._general_save_after)
        self._general_save_after = self.root.after(600, self._save_general_notes)

    def _save_general_notes(self) -> None:
        if self._suppress_notes_save or self.current_anim is None:
            return
        self._general_save_after = None
        txt = self.general_text.get("1.0", tk.END)
        self.notes.set_general_and_status(
            self.current_anim.anim_id,
            self.current_anim.title,
            self.current_anim.category,
            self.current_anim.source,
            self.status_var.get(),
            txt,
        )
        self.saved_badge.configure(text="Saved", fg="#6EE7B7")
        self._refresh_anim_list()

    def _add_frame_note(self) -> None:
        if self.current_anim is None:
            return
        txt = self.frame_note_var.get().strip()
        if not txt:
            return
        pose = evaluate_any_pose(self.current_anim, self.frame_f)
        cur_f = int(round(self.frame_f))
        cur_kf = cur_f // 2
        self.notes.add_frame_note(
            self.current_anim.anim_id,
            self.current_anim.title,
            self.current_anim.category,
            self.current_anim.source,
            cur_f,
            self.current_anim.frame_count,
            cur_kf,
            pose.pelvis.tolist(),
            txt,
        )
        self.frame_note_var.set("")
        e = self.notes.get_entry(self.current_anim.anim_id)
        self._refresh_frame_notes_list(e.get("frame_notes", []))
        self._refresh_anim_list()
        self.saved_badge.configure(text="Saved", fg="#6EE7B7")

    def _delete_selected_frame_note(self) -> None:
        if self.current_anim is None:
            return
        sel = self.frame_notes_list.curselection()
        if not sel:
            return
        self.notes.delete_frame_note(self.current_anim.anim_id, int(sel[0]))
        e = self.notes.get_entry(self.current_anim.anim_id)
        self._refresh_frame_notes_list(e.get("frame_notes", []))
        self._refresh_anim_list()

    def _on_frame_note_click(self, _e=None) -> None:
        if self.current_anim is None:
            return
        sel = self.frame_notes_list.curselection()
        if not sel:
            return
        e = self.notes.get_entry(self.current_anim.anim_id)
        fns = e.get("frame_notes", [])
        idx = int(sel[0])
        if 0 <= idx < len(fns):
            self.playing = False
            self.play_btn.configure(text="Play (Space)")
            self._jump_frame(fns[idx]["frame"])

    def _open_notes_md(self) -> None:
        self.notes.save()
        try:
            os.startfile(str(self.notes.md_path))
        except Exception:
            messagebox.showinfo("Notes Path", f"Notes file:\n{self.notes.md_path}")

    # ---------------- Frame Loop ----------------
    def _render_now(self) -> None:
        if self.current_anim is None:
            return
        max_f = max(1.0, max_frame_for_anim(self.current_anim))
        pose = evaluate_any_pose(self.current_anim, self.frame_f)
        partner_pose = evaluate_partner_pose(self.current_anim, self.frame_f)
        prev_pose = evaluate_any_pose(self.current_anim, max(0.0, self.frame_f - 2.0)) if self.opts.show_onion_skin else None
        next_pose = evaluate_any_pose(self.current_anim, min(max_f, self.frame_f + 2.0)) if self.opts.show_onion_skin else None

        ref_pose = None
        ref_partner_pose = None
        ref_f = 0.0
        left_lbl = ""
        right_lbl = ""
        acc = None
        if self.opts.compare_mode != "single" and self.ref_anim is not None:
            ref_max = max(1.0, max_frame_for_anim(self.ref_anim))
            prog = self.frame_f / max_f
            try:
                off = int(self.ref_offset_var.get())
            except Exception:
                off = 0
            ref_f = max(0.0, min(ref_max, prog * ref_max + off))
            ref_pose = evaluate_any_pose(self.ref_anim, ref_f)
            ref_partner_pose = evaluate_partner_pose(self.ref_anim, ref_f)
            left_lbl = f"{self.current_anim.title} [F{int(round(self.frame_f)):02d}/{int(max_f):02d}]"
            right_lbl = f"{self.ref_anim.title} [F{int(round(ref_f)):02d}/{int(ref_max):02d}]"
            acc = compute_pose_accuracy(pose, ref_pose, align_pelvis=self.opts.align_pelvis)

        img = self.gl.render(
            pose, self.opts, prev_pose=prev_pose, next_pose=next_pose, trail=self.current_trail,
            ref_pose=ref_pose, ref_trail=self.ref_trail, left_label=left_lbl, right_label=right_lbl,
            partner_pose=partner_pose, ref_partner_pose=ref_partner_pose,
        )
        self._photo_ref = ImageTk.PhotoImage(img)
        self.canvas.delete("all")
        self.canvas.create_image(0, 0, anchor=tk.NW, image=self._photo_ref)

        cur_f = int(round(self.frame_f))
        cur_kf = cur_f // 2
        px, py, pz = pose.pelvis
        clip_warn = ""
        if self.opts.ref_preset == "hiac_mount":
            j = pose.joints[1:20]
            clipped = [i + 1 for i in range(19) if j[i, 2] < -6.0 and j[i, 1] < 84.0]
            if clipped:
                clip_warn = f"  |  CLIP UNDER ROOF: bones {clipped}"

        if acc is not None:
            worst_j, worst_d = max(acc["per_joint_u"].items(), key=lambda kv: kv[1])
            sc = acc["score_pct"]
            fg_col = "#FCA5A5" if (clip_warn or sc < 60.0) else ("#FDE68A" if sc < 80.0 else "#6EE7B7")
            self.telem_lbl.configure(
                text=f"F{cur_f:02d}/{int(max_f):02d} (KF{cur_kf:02d}) vs Ref F{int(round(ref_f)):02d}  |  "
                     f"ACCURACY: {sc:5.1f}%  (RMS {acc['rms_u']:4.1f}u)  |  "
                     f"Pitch: {acc['aki_pitch_deg']:+.0f} vs {acc['ref_pitch_deg']:+.0f} deg  |  "
                     f"Worst: {worst_j} ({worst_d:.1f}u){clip_warn}",
                fg=fg_col,
            )
        else:
            self.telem_lbl.configure(
                text=f"Frame {cur_f:02d}/{int(max_f):02d}  (KF {cur_kf:02d})  |  "
                     f"Pelvis ({px:+5.1f}, {py:+5.1f}, {pz:+5.1f})  |  "
                     f"Y:[{pose.min_y:+5.1f}..{pose.max_y:+5.1f}]  Z:[{pose.min_z:+5.1f}..{pose.max_z:+5.1f}]{clip_warn}",
                fg="#FCA5A5" if clip_warn else FG_TEXT,
            )
        self.add_fn_btn.configure(text=f"+ Add Note @ Frame {cur_f}")

    def _loop_tick(self) -> None:
        now = time.perf_counter()
        dt = min(0.1, now - self.last_tick)
        self.last_tick = now

        if self.playing and self.current_anim is not None:
            max_f = max(1.0, max_frame_for_anim(self.current_anim))
            self.frame_f += dt * 30.0 * self.speed
            if self.frame_f > max_f:
                if self.loop:
                    self.frame_f = self.frame_f % (max_f + 1.0)
                else:
                    self.frame_f = max_f
                    self.playing = False
                    self.play_btn.configure(text="Play (Space)")
            self.scrub_var.set(self.frame_f)
            self._render_now()

        self.root.after(16, self._loop_tick)

    def _on_close(self) -> None:
        self._save_general_notes()
        self.gl.release()
        self.root.destroy()


def run_compare_report(lib: AnimationLibrary, out_dir: Path, pair_filter: str = "") -> int:
    """Render complete frame-by-frame Side-by-Side + Overlap sheets AND quantitative JSON/MD report."""
    from PIL import Image, ImageDraw
    out_dir.mkdir(parents=True, exist_ok=True)
    pairs = [
        ("throw_off_6", "hiac_throw_off_6", "w13_60355_throw_off_6"),
        ("omg4", "hiac_omg4_wall_break", "w13_60303_cell_omg_4"),
        ("roof_crash_2man", "hiac_roof_crash_2man", "w13_01674_roof_2man_crash"),
        ("roof_crash_solo", "hiac_roof_crash_solo", "w13_01673_roof_crash_through"),
        ("roof_drop_stand", "hiac_roof_drop_stand", "w13_01697_roof_hole_dropdown"),
        ("roof_drop_hang", "hiac_roof_drop_hang", "w13_01695_roof_hole_hang_drop"),
        ("mount", "hiac_mount_roof", "w13_01671_mount"),
        ("dismount", "hiac_dismount_roof", "w13_01672_dismount"),
        ("attach", "hiac_attach_wall", "w13_01671_attach"),
        ("detach", "hiac_detach_wall", "w13_01672_detach"),
        ("crash_wall", "hiac_crash_through", "w13_60304_cell_omg_5"),
    ]
    if pair_filter:
        pairs = [p for p in pairs if p[0] == pair_filter]

    summary_lines = ["# Frame-by-Frame HIAC Animation Accuracy Report (Native C++ AKI vs WWE '13)\n"]
    full_json = {}

    for tag, aki_id, ref_id in pairs:
        aki_a = lib.by_id.get(aki_id)
        ref_a = lib.by_id.get(ref_id)
        if not aki_a or not ref_a:
            print(f"[compare-report] Skipping {tag}: missing {aki_id} or {ref_id}", file=sys.stderr)
            continue

        aki_max = max_frame_for_anim(aki_a)
        ref_max = max_frame_for_anim(ref_a)
        n_kf = len(aki_a.keyframes)

        rows = []
        for kf in range(n_kf):
            af = float(min(aki_max, kf * 2))
            rf = (af / max(1.0, aki_max)) * ref_max
            p_aki = evaluate_any_pose(aki_a, af)
            p_ref = evaluate_any_pose(ref_a, rf)
            m_world = compute_pose_accuracy(p_aki, p_ref, align_pelvis=False)
            m_local = compute_pose_accuracy(p_aki, p_ref, align_pelvis=True)
            rows.append({
                "kf": kf,
                "aki_frame": int(af),
                "ref_frame": round(rf, 1),
                "world": m_world,
                "posture_aligned": m_local,
                "aki_joints": {
                    "pelvis": [round(float(x), 1) for x in p_aki.joints[1]],
                    "head": [round(float(x), 1) for x in p_aki.joints[5]],
                    "l_hand": [round(float(x), 1) for x in p_aki.joints[9]],
                    "r_hand": [round(float(x), 1) for x in p_aki.joints[17]],
                    "l_knee": [round(float(x), 1) for x in p_aki.joints[6]],
                    "r_knee": [round(float(x), 1) for x in p_aki.joints[13]],
                    "l_foot": [round(float(x), 1) for x in p_aki.joints[8]],
                    "r_foot": [round(float(x), 1) for x in p_aki.joints[15]],
                },
                "ref_joints": {
                    "pelvis": [round(float(x), 1) for x in p_ref.joints[1]],
                    "head": [round(float(x), 1) for x in p_ref.joints[5]],
                    "l_hand": [round(float(x), 1) for x in p_ref.joints[9]],
                    "r_hand": [round(float(x), 1) for x in p_ref.joints[17]],
                    "l_knee": [round(float(x), 1) for x in p_ref.joints[6]],
                    "r_knee": [round(float(x), 1) for x in p_ref.joints[13]],
                    "l_foot": [round(float(x), 1) for x in p_ref.joints[8]],
                    "r_foot": [round(float(x), 1) for x in p_ref.joints[15]],
                },
            })

        mean_world = sum(r["world"]["score_pct"] for r in rows) / len(rows)
        mean_local = sum(r["posture_aligned"]["score_pct"] for r in rows) / len(rows)
        mean_rms = sum(r["world"]["rms_u"] for r in rows) / len(rows)
        mean_pitch_err = sum(r["world"]["pitch_err_deg"] for r in rows) / len(rows)
        full_json[tag] = {
            "aki_id": aki_id, "ref_id": ref_id,
            "mean_world_score_pct": round(mean_world, 1),
            "mean_posture_score_pct": round(mean_local, 1),
            "mean_rms_u": round(mean_rms, 1),
            "mean_pitch_err_deg": round(mean_pitch_err, 1),
            "keyframes": rows,
        }

        summary_lines.append(f"## {tag.upper()}: `{aki_a.title}` vs `{ref_a.title}`")
        summary_lines.append(
            f"- **Mean World Accuracy:** `{mean_world:.1f}%` (Mean RMS `{mean_rms:.1f}u`, Mean Pitch Error `{mean_pitch_err:.1f}°`)"
        )
        summary_lines.append(f"- **Mean Posture-Aligned Accuracy:** `{mean_local:.1f}%`\n")
        summary_lines.append("| KF | AKI F | W13 F | World% | Post% | RMS(u) | Pitch AKI/W13 | Pelv(u) | Head(u) | LH(u) | RH(u) | LK(u) | RK(u) | LF(u) | RF(u) | Clips |")
        summary_lines.append("|---:|---:|---:|---:|---:|---:|:---:|---:|---:|---:|---:|---:|---:|---:|---:|:---:|")
        for r in rows:
            w = r["world"]
            pj = w["per_joint_u"]
            clips = ",".join(str(b) for b in w["aki_roof_clips"]) if w["aki_roof_clips"] else "-"
            summary_lines.append(
                f"| {r['kf']:02d} | {r['aki_frame']:02d} | {r['ref_frame']:4.1f} | {w['score_pct']:5.1f}% | "
                f"{r['posture_aligned']['score_pct']:5.1f}% | {w['rms_u']:4.1f} | "
                f"{w['aki_pitch_deg']:+4.0f}/{w['ref_pitch_deg']:+4.0f} | "
                f"{pj['Pelvis']:4.1f} | {pj['Head']:4.1f} | {pj['L_Hand']:4.1f} | {pj['R_Hand']:4.1f} | "
                f"{pj['L_Knee']:4.1f} | {pj['R_Knee']:4.1f} | {pj['L_Foot']:4.1f} | {pj['R_Foot']:4.1f} | {clips} |"
            )
        summary_lines.append("")

        for mode_name, cw, ch, cols in [("side_by_side", 520, 290, 4), ("overlap", 340, 300, 6)]:
            for cam_tag, cam_preset in [("side", "side_r"), ("3_4", "3/4")]:
                gl = GLAnimViewport(cw, ch)
                gl.set_preset(cam_preset)
                gl.distance = 265.0 if mode_name == "side_by_side" else 255.0
                opts = RenderOptions(
                    ref_preset=aki_a.ref_preset, show_ref_prop=True, show_root_trail=False,
                    lr_tint=True, follow_pelvis=True, compare_mode=mode_name,
                    ref_alpha=0.52, align_pelvis=False, show_error_lines=(mode_name == "overlap"),
                )
                grid_rows = (n_kf + cols - 1) // cols
                sheet = Image.new("RGB", (cols * cw, grid_rows * ch + 34), (12, 15, 21))
                dr = ImageDraw.Draw(sheet)
                dr.text(
                    (12, 9),
                    f"{tag.upper()} | {mode_name.upper()} ({cam_tag}) | Mean Acc: {mean_world:.1f}% (RMS {mean_rms:.1f}u, PitchErr {mean_pitch_err:.1f} deg) | LEFT/SOLID=AKI C++  RIGHT/CYAN=WWE '13",
                    fill=(245, 200, 80),
                )
                for idx, r in enumerate(rows):
                    af = float(r["aki_frame"])
                    rf = float(r["ref_frame"])
                    p_aki = evaluate_any_pose(aki_a, af)
                    p_ref = evaluate_any_pose(ref_a, rf)
                    im = gl.render(p_aki, opts, ref_pose=p_ref)
                    gx, gy = (idx % cols) * cw, 34 + (idx // cols) * ch
                    sheet.paste(im, (gx, gy))
                    dr.rectangle([gx, gy, gx + cw - 1, gy + ch - 1], outline=(48, 56, 74))
                    w = r["world"]
                    sc = w["score_pct"]
                    sc_col = (110, 235, 165) if sc >= 80 else ((250, 215, 100) if sc >= 60 else (255, 115, 115))
                    dr.rectangle([gx + 4, gy + 4, gx + cw - 5, gy + 24], fill=(10, 13, 19))
                    dr.text(
                        (gx + 8, gy + 7),
                        f"KF{r['kf']:02d} (F{r['aki_frame']:02d}/W{r['ref_frame']:4.1f}) Acc:{sc:4.1f}% P:{w['aki_pitch_deg']:+.0f}/{w['ref_pitch_deg']:+.0f}",
                        fill=sc_col,
                    )
                out_png = out_dir / f"{tag}_{mode_name}_{cam_tag}.png"
                sheet.save(out_png)
                gl.release()
                print(f"[compare-report] Saved {out_png}")

    (out_dir / "accuracy_report.json").write_text(json.dumps(full_json, indent=2), "utf-8")
    (out_dir / "accuracy_report.md").write_text("\n".join(summary_lines), "utf-8")
    print(f"[compare-report] Saved {out_dir / 'accuracy_report.md'}")
    return 0


def run_selftest(lib: AnimationLibrary, out_png: Path) -> int:
    """Headless visual self-test: render Side-by-Side frames of HIAC Mount Roof vs WWE '13."""
    from PIL import Image
    anim = lib.by_id.get("hiac_mount_roof") or (lib.animations[0] if lib.animations else None)
    ref = lib.by_id.get("w13_01671_mount")
    if anim is None:
        print("Selftest failed: no animations loaded", file=sys.stderr)
        return 1
    gl = GLAnimViewport(640, 380)
    gl.set_preset("3/4")
    opts = RenderOptions(
        ref_preset=anim.ref_preset, show_ref_prop=True, show_root_trail=True, lr_tint=True,
        compare_mode="side_by_side" if ref else "single", ref_alpha=0.52,
    )
    trail = compute_pelvis_trail(anim)
    ref_trail = compute_pelvis_trail(ref) if ref else None
    frames = [0, 14, 22, 32, 38, 44]
    sheet = Image.new("RGB", (640 * 2, 380 * 3), (14, 17, 23))
    for idx, fr in enumerate(frames):
        pose = evaluate_any_pose(anim, float(fr))
        ref_pose = evaluate_any_pose(ref, (fr / 44.0) * max_frame_for_anim(ref)) if ref else None
        im = gl.render(
            pose, opts, trail=trail, ref_pose=ref_pose, ref_trail=ref_trail,
            left_label=f"AKI C++ F{fr}/44", right_label="WWE '13 01671",
        )
        r, c = divmod(idx, 2)
        sheet.paste(im, (c * 640, r * 380))
    out_png.parent.mkdir(parents=True, exist_ok=True)
    sheet.save(out_png)
    gl.release()
    print(f"Selftest OK: {len(lib.animations)} anims loaded; saved {out_png}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="Ultimate No Mercy 3D Animation Inspector")
    parser.add_argument("--game-dir", default="", help="Optional game folder containing roms/")
    parser.add_argument("--selftest", default="", help="Render headless contact sheet PNG and exit")
    parser.add_argument("--compare-report", default="", help="Render full frame-by-frame Side-by-Side/Overlap report into folder and exit")
    parser.add_argument("--pair", default="", help="Optional filter for --compare-report: mount or dismount")
    args = parser.parse_args()

    extra = [Path(args.game_dir) / "roms", Path(args.game_dir)] if args.game_dir else []
    rom_path = find_no_mercy_rom(extra)
    hiac_cpp = find_hiac_cpp()
    lib = AnimationLibrary(rom_path, hiac_cpp)
    notes = NotesStore(APP_DIR)

    if args.compare_report:
        return run_compare_report(lib, Path(args.compare_report), pair_filter=args.pair)

    if args.selftest:
        return run_selftest(lib, Path(args.selftest))

    root = tk.Tk()
    AnimViewerApp(root, lib, notes)
    root.mainloop()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
