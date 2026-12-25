"""Hardware-accelerated ModernGL 3D Wrestler & HIAC Reference Viewport (offscreen MSAA FBO).

Renders the exact 19-bone WWF No Mercy wrestler mannequin with Phong studio lighting,
exact HIAC cell wall / top rail / roof reference geometry, optional X-ray skeleton,
onion-skin ghosts, root-motion trail, and full orbit/pan/zoom camera presets.
"""
from __future__ import annotations

import math
from dataclasses import dataclass
from typing import List, Optional, Tuple

import moderngl
import numpy as np
from PIL import Image

from aki_anim import BONE_OFFS_XY, BONE_PARENT, EvaluatedPose


def _perspective(fov_deg: float, aspect: float, near: float, far: float) -> np.ndarray:
    f = 1.0 / math.tan(math.radians(fov_deg) * 0.5)
    m = np.zeros((4, 4), dtype=np.float32)
    m[0, 0] = f / max(aspect, 1e-4)
    m[1, 1] = f
    m[2, 2] = (far + near) / (near - far)
    m[2, 3] = (2.0 * far * near) / (near - far)
    m[3, 2] = -1.0
    return m


def _look_at(eye: np.ndarray, target: np.ndarray, up: np.ndarray) -> np.ndarray:
    f = target - eye
    fn = float(np.linalg.norm(f))
    f = f / fn if fn > 1e-6 else np.array([0.0, 0.0, -1.0], dtype=np.float32)
    s = np.cross(f, up)
    sn = float(np.linalg.norm(s))
    s = s / sn if sn > 1e-6 else np.array([1.0, 0.0, 0.0], dtype=np.float32)
    u = np.cross(s, f)
    m = np.eye(4, dtype=np.float32)
    m[0, 0:3] = s
    m[1, 0:3] = u
    m[2, 0:3] = -f
    m[0, 3] = -float(np.dot(s, eye))
    m[1, 3] = -float(np.dot(u, eye))
    m[2, 3] = float(np.dot(f, eye))
    return m


def _build_unit_box() -> np.ndarray:
    """Return (36, 6) float32 array of (x,y,z, nx,ny,nz) for a unit cube [-0.5..+0.5]^3."""
    faces = [
        # normal, 4 corners CCW
        ((0, 0, 1),  [(-0.5, -0.5,  0.5), ( 0.5, -0.5,  0.5), ( 0.5,  0.5,  0.5), (-0.5,  0.5,  0.5)]),
        ((0, 0, -1), [( 0.5, -0.5, -0.5), (-0.5, -0.5, -0.5), (-0.5,  0.5, -0.5), ( 0.5,  0.5, -0.5)]),
        ((1, 0, 0),  [( 0.5, -0.5,  0.5), ( 0.5, -0.5, -0.5), ( 0.5,  0.5, -0.5), ( 0.5,  0.5,  0.5)]),
        ((-1, 0, 0), [(-0.5, -0.5, -0.5), (-0.5, -0.5,  0.5), (-0.5,  0.5,  0.5), (-0.5,  0.5, -0.5)]),
        ((0, 1, 0),  [(-0.5,  0.5,  0.5), ( 0.5,  0.5,  0.5), ( 0.5,  0.5, -0.5), (-0.5,  0.5, -0.5)]),
        ((0, -1, 0), [(-0.5, -0.5, -0.5), ( 0.5, -0.5, -0.5), ( 0.5, -0.5,  0.5), (-0.5, -0.5,  0.5)]),
    ]
    verts = []
    for n, cs in faces:
        for idx in (0, 1, 2, 0, 2, 3):
            verts.append((*cs[idx], *n))
    return np.array(verts, dtype=np.float32)


def _build_unit_sphere(stacks: int = 10, slices: int = 14) -> np.ndarray:
    """Return (N, 6) float32 array of (x,y,z, nx,ny,nz) for a unit sphere of radius 1."""
    verts = []
    for i in range(stacks):
        p0 = math.pi * (-0.5 + i / stacks)
        p1 = math.pi * (-0.5 + (i + 1) / stacks)
        cp0, sp0 = math.cos(p0), math.sin(p0)
        cp1, sp1 = math.cos(p1), math.sin(p1)
        for j in range(slices):
            t0 = 2.0 * math.pi * j / slices
            t1 = 2.0 * math.pi * (j + 1) / slices
            v00 = (cp0 * math.cos(t0), sp0, cp0 * math.sin(t0))
            v10 = (cp0 * math.cos(t1), sp0, cp0 * math.sin(t1))
            v11 = (cp1 * math.cos(t1), sp1, cp1 * math.sin(t1))
            v01 = (cp1 * math.cos(t0), sp1, cp1 * math.sin(t0))
            for v in (v00, v10, v11, v00, v11, v01):
                verts.append((*v, *v))
    return np.array(verts, dtype=np.float32)


def _build_unit_cylinder(slices: int = 12) -> np.ndarray:
    """Return (N, 6) float32 array for a vertical cylinder Y in [0..1], radius 1."""
    verts = []
    for j in range(slices):
        t0 = 2.0 * math.pi * j / slices
        t1 = 2.0 * math.pi * (j + 1) / slices
        c0, s0 = math.cos(t0), math.sin(t0)
        c1, s1 = math.cos(t1), math.sin(t1)
        # Side quad
        v00, v10 = (c0, 0.0, s0), (c1, 0.0, s1)
        v11, v01 = (c1, 1.0, s1), (c0, 1.0, s0)
        n0, n1 = (c0, 0.0, s0), (c1, 0.0, s1)
        verts.extend([(*v00, *n0), (*v10, *n1), (*v11, *n1), (*v00, *n0), (*v11, *n1), (*v01, *n0)])
        # Caps
        verts.extend([(0.0, 1.0, 0.0, 0.0, 1.0, 0.0), (*v11, 0.0, 1.0, 0.0), (*v01, 0.0, 1.0, 0.0)])
        verts.extend([(0.0, 0.0, 0.0, 0.0, -1.0, 0.0), (*v00, 0.0, -1.0, 0.0), (*v10, 0.0, -1.0, 0.0)])
    return np.array(verts, dtype=np.float32)


@dataclass
class RenderOptions:
    show_mannequin: bool = True
    show_skeleton: bool = False
    show_floor_grid: bool = True
    show_ref_prop: bool = True
    ref_preset: str = "hiac_mount"   # "floor", "hiac_mount", "hiac_attach", "cage_wall"
    show_onion_skin: bool = False
    show_root_trail: bool = True
    lr_tint: bool = False
    follow_pelvis: bool = True
    compare_mode: str = "single"     # "single", "side_by_side", "overlap"
    ref_alpha: float = 0.52
    align_pelvis: bool = False
    show_error_lines: bool = True


_MESH_VERT = """
#version 330
in vec3 in_pos;
in vec3 in_nrm;
uniform mat4 u_vp;
uniform mat4 u_model;
out vec3 v_nrm;
out vec3 v_wpos;
void main() {
    vec4 wp = u_model * vec4(in_pos, 1.0);
    v_wpos = wp.xyz;
    v_nrm = normalize(mat3(u_model) * in_nrm);
    gl_Position = u_vp * wp;
}
"""

_MESH_FRAG = """
#version 330
in vec3 v_nrm;
in vec3 v_wpos;
uniform vec4 u_color;
uniform vec3 u_eye;
out vec4 fragColor;
void main() {
    vec3 N = normalize(v_nrm);
    vec3 L1 = normalize(vec3(0.55, 0.85, 0.65));
    vec3 L2 = normalize(vec3(-0.65, 0.35, -0.55));
    vec3 V = normalize(u_eye - v_wpos);
    float d1 = max(dot(N, L1), 0.0);
    float d2 = max(dot(N, L2), 0.0) * 0.45;
    vec3 H = normalize(L1 + V);
    float spec = pow(max(dot(N, H), 0.0), 28.0) * 0.22;
    float hemi = 0.24 + 0.14 * (N.y * 0.5 + 0.5);
    vec3 rgb = u_color.rgb * (hemi + 0.72 * d1 + d2) + vec3(spec);
    fragColor = vec4(rgb, u_color.a);
}
"""

_LINE_VERT = """
#version 330
in vec3 in_pos;
in vec3 in_col;
uniform mat4 u_vp;
out vec3 v_col;
void main() {
    v_col = in_col;
    gl_Position = u_vp * vec4(in_pos, 1.0);
}
"""

_LINE_FRAG = """
#version 330
in vec3 v_col;
uniform float u_alpha;
out vec4 fragColor;
void main() {
    fragColor = vec4(v_col, u_alpha);
}
"""


class GLAnimViewport:
    """Offscreen hardware-accelerated ModernGL 3D renderer for the animation viewer."""

    def __init__(self, width: int = 860, height: int = 640):
        self.width = max(64, width)
        self.height = max(64, height)

        # Orbit camera state (in AKI units: wrestler height ~165u)
        self.yaw_deg = 38.0
        self.pitch_deg = 16.0
        self.distance = 270.0
        self.pan_offset = np.array([0.0, 25.0, 0.0], dtype=np.float32)

        self.ctx = moderngl.create_standalone_context()
        self.ctx.enable(moderngl.DEPTH_TEST)
        self.ctx.enable(moderngl.BLEND)
        self.ctx.blend_func = moderngl.SRC_ALPHA, moderngl.ONE_MINUS_SRC_ALPHA

        self.mesh_prog = self.ctx.program(vertex_shader=_MESH_VERT, fragment_shader=_MESH_FRAG)
        self.line_prog = self.ctx.program(vertex_shader=_LINE_VERT, fragment_shader=_LINE_FRAG)

        self.box_vbo = self.ctx.buffer(_build_unit_box().tobytes())
        self.box_vao = self.ctx.vertex_array(self.mesh_prog, [(self.box_vbo, "3f 3f", "in_pos", "in_nrm")])
        self.sph_vbo = self.ctx.buffer(_build_unit_sphere().tobytes())
        self.sph_vao = self.ctx.vertex_array(self.mesh_prog, [(self.sph_vbo, "3f 3f", "in_pos", "in_nrm")])
        self.cyl_vbo = self.ctx.buffer(_build_unit_cylinder().tobytes())
        self.cyl_vao = self.ctx.vertex_array(self.mesh_prog, [(self.cyl_vbo, "3f 3f", "in_pos", "in_nrm")])

        self.msaa_fbo = None
        self.resolve_fbo = None
        self.color_rb = None
        self.depth_rb = None
        self.resolve_tex = None
        self._alloc_fbo(self.width, self.height)

    def _alloc_fbo(self, w: int, h: int) -> None:
        for obj in (self.msaa_fbo, self.resolve_fbo, self.color_rb, self.depth_rb, self.resolve_tex):
            if obj is not None:
                obj.release()
        self.width = max(64, int(w))
        self.height = max(64, int(h))
        self.color_rb = self.ctx.renderbuffer((self.width, self.height), components=4, samples=4)
        self.depth_rb = self.ctx.depth_renderbuffer((self.width, self.height), samples=4)
        self.msaa_fbo = self.ctx.framebuffer(color_attachments=[self.color_rb], depth_attachment=self.depth_rb)
        self.resolve_tex = self.ctx.texture((self.width, self.height), components=4)
        self.resolve_fbo = self.ctx.framebuffer(color_attachments=[self.resolve_tex])

    def resize(self, w: int, h: int) -> None:
        w = max(64, int(w))
        h = max(64, int(h))
        if abs(w - self.width) >= 4 or abs(h - self.height) >= 4:
            self._alloc_fbo(w, h)

    def set_preset(self, preset: str) -> None:
        if preset == "3/4":
            self.yaw_deg, self.pitch_deg, self.distance = 38.0, 16.0, 270.0
            self.pan_offset[:] = [0.0, 20.0, 0.0]
        elif preset == "side_r":
            self.yaw_deg, self.pitch_deg, self.distance = 90.0, 8.0, 265.0
            self.pan_offset[:] = [0.0, 20.0, 0.0]
        elif preset == "side_l":
            self.yaw_deg, self.pitch_deg, self.distance = -90.0, 8.0, 265.0
            self.pan_offset[:] = [0.0, 20.0, 0.0]
        elif preset == "front":
            self.yaw_deg, self.pitch_deg, self.distance = 0.0, 10.0, 260.0
            self.pan_offset[:] = [0.0, 18.0, 0.0]
        elif preset == "back":
            self.yaw_deg, self.pitch_deg, self.distance = 180.0, 12.0, 260.0
            self.pan_offset[:] = [0.0, 18.0, 0.0]
        elif preset == "top":
            self.yaw_deg, self.pitch_deg, self.distance = 0.0, 78.0, 290.0
            self.pan_offset[:] = [0.0, 10.0, 0.0]
        elif preset == "closeup":
            self.yaw_deg, self.pitch_deg, self.distance = 58.0, 14.0, 145.0
            self.pan_offset[:] = [0.0, 15.0, 0.0]

    def orbit(self, dx: float, dy: float) -> None:
        self.yaw_deg = (self.yaw_deg - dx * 0.45) % 360.0
        self.pitch_deg = max(-85.0, min(85.0, self.pitch_deg + dy * 0.45))

    def pan(self, dx: float, dy: float) -> None:
        yr = math.radians(self.yaw_deg)
        scale = self.distance * 0.0018
        right = np.array([math.cos(yr), 0.0, -math.sin(yr)], dtype=np.float32)
        self.pan_offset -= right * (dx * scale)
        self.pan_offset[1] += dy * scale

    def zoom(self, delta: float) -> None:
        factor = 0.88 if delta > 0 else 1.14
        self.distance = max(55.0, min(1600.0, self.distance * factor))

    def _draw_mesh(self, vao, model: np.ndarray, vp: np.ndarray, color: Tuple[float, float, float, float]) -> None:
        # OpenGL expects column-major matrices; numpy is row-major so transpose on upload.
        self.mesh_prog["u_vp"].write(vp.T.astype(np.float32).tobytes())
        self.mesh_prog["u_model"].write(model.T.astype(np.float32).tobytes())
        self.mesh_prog["u_color"].value = color
        vao.render()

    def _draw_lines(self, pts_cols: List[Tuple[float, float, float, float, float, float]], vp: np.ndarray, alpha: float = 1.0, width: float = 1.0) -> None:
        if not pts_cols:
            return
        arr = np.array(pts_cols, dtype=np.float32)
        vbo = self.ctx.buffer(arr.tobytes())
        vao = self.ctx.vertex_array(self.line_prog, [(vbo, "3f 3f", "in_pos", "in_col")])
        self.line_prog["u_vp"].write(vp.T.astype(np.float32).tobytes())
        self.line_prog["u_alpha"].value = float(alpha)
        self.ctx.line_width = float(width)
        vao.render(moderngl.LINES)
        vao.release()
        vbo.release()

    @staticmethod
    def _mat_sphere(center: np.ndarray, rx: float, ry: float, rz: float, rot3: Optional[np.ndarray] = None) -> np.ndarray:
        M = np.eye(4, dtype=np.float32)
        S = np.diag([rx, ry, rz]).astype(np.float32)
        if rot3 is not None:
            # rot3 is row-vector basis from arcade_bones.cpp -> column-vector basis is rot3.T
            M[0:3, 0:3] = rot3.T @ S
        else:
            M[0:3, 0:3] = S
        M[0:3, 3] = center
        return M

    @staticmethod
    def _mat_segment(p0: np.ndarray, p1: np.ndarray, r_x: float, r_z: float) -> np.ndarray:
        d = p1 - p0
        length = float(np.linalg.norm(d))
        if length < 1e-4:
            M = np.eye(4, dtype=np.float32)
            M[0:3, 3] = p0
            return M
        y = d / length
        hint = np.array([1.0, 0.0, 0.0], dtype=np.float32) if abs(float(y[0])) < 0.85 else np.array([0.0, 0.0, 1.0], dtype=np.float32)
        z = np.cross(hint, y)
        z /= max(1e-6, float(np.linalg.norm(z)))
        x = np.cross(y, z)
        M = np.eye(4, dtype=np.float32)
        M[0:3, 0] = x * r_x
        M[0:3, 1] = y * length
        M[0:3, 2] = z * r_z
        M[0:3, 3] = p0
        return M

    def _draw_wrestler(
        self,
        pose: EvaluatedPose,
        vp: np.ndarray,
        alpha: float = 1.0,
        tint_override: Optional[Tuple[float, float, float]] = None,
        lr_tint: bool = False,
        partner_style: bool = False,
    ) -> None:
        j = pose.joints
        rm = pose.rot_mats

        def col(base: Tuple[float, float, float], side: int = 0) -> Tuple[float, float, float, float]:
            if tint_override is not None:
                return (tint_override[0], tint_override[1], tint_override[2], alpha)
            r, g, b = base
            if lr_tint and side < 0:   # Left side -> subtle cool cyan-blue
                r, g, b = r * 0.72 + 0.10, g * 0.88 + 0.08, min(1.0, b * 0.90 + 0.25)
            elif lr_tint and side > 0: # Right side -> subtle warm amber-red
                r, g, b = min(1.0, r * 0.95 + 0.22), g * 0.80 + 0.05, b * 0.65
            return (r, g, b, alpha)

        if partner_style:
            skin = (0.86, 0.65, 0.52)
            trunks = (0.72, 0.14, 0.18)   # Crimson trunks/pads so Victim stands out unmistakably!
            boots = (0.35, 0.08, 0.10)
            pads = (0.68, 0.16, 0.20)
            hair = (0.14, 0.12, 0.11)
            visor = (0.35, 0.92, 0.95)
        else:
            skin = (0.88, 0.68, 0.54)
            trunks = (0.14, 0.15, 0.19)
            boots = (0.12, 0.13, 0.16)
            pads = (0.18, 0.19, 0.23)
            hair = (0.28, 0.20, 0.14)
            visor = (0.95, 0.82, 0.25)

        # Pelvis / trunks
        self._draw_mesh(self.sph_vao, self._mat_sphere(j[1], 16.5, 11.5, 11.5, rm[1]), vp, col(trunks))
        # Waist & broad muscular chest
        self._draw_mesh(self.sph_vao, self._mat_sphere(j[2], 15.5, 12.0, 10.5, rm[2]), vp, col(skin))
        chest_mid = j[3] + rm[3][1] * 11.0
        self._draw_mesh(self.sph_vao, self._mat_sphere(chest_mid, 21.5, 15.5, 12.5, rm[3]), vp, col(skin))
        self._draw_mesh(self._mat_segment(j[1], j[2], 14.0, 10.0), vp, col(skin)) if False else None
        # Torso connector
        self._draw_mesh(self.cyl_vao, self._mat_segment(j[2], chest_mid, 14.5, 10.5), vp, col(skin))

        # Neck & Head + clear forward-facing brow/nose indicator (-Z in AKI local bone 5? Note: bone 5 +Z is forward in torso_orient!)
        self._draw_mesh(self.cyl_vao, self._mat_segment(j[4], j[5], 6.5, 6.5), vp, col(skin))
        head_c = j[5] + rm[5][1] * 8.0
        self._draw_mesh(self.sph_vao, self._mat_sphere(head_c, 9.5, 11.5, 10.5, rm[5]), vp, col(skin))
        # Hair cap (top/back of head) + gold face visor bar (front of face so head facing is unmistakable)
        face_fwd = rm[5][2]  # AKI local +Z points forward out of the wrestler's face!
        face_pos = head_c + face_fwd * 9.0 + rm[5][1] * 1.0
        self._draw_mesh(self.box_vao, self._mat_sphere(face_pos, 11.0, 3.2, 3.5, rm[5]), vp, col(visor))
        hair_pos = head_c + rm[5][1] * 5.0 - face_fwd * 2.0
        self._draw_mesh(self.sph_vao, self._mat_sphere(hair_pos, 9.8, 8.2, 9.5, rm[5]), vp, col(hair))

        # Arms (Left: 12->11->9->10; Right: 19->16->17->18)
        for side, sh, elb, wr, fg in ((-1, 12, 11, 9, 10), (1, 19, 16, 17, 18)):
            self._draw_mesh(self.sph_vao, self._mat_sphere(j[sh], 8.2, 8.2, 8.2, rm[sh]), vp, col(skin, side))
            self._draw_mesh(self.cyl_vao, self._mat_segment(j[sh], j[elb], 6.4, 6.4), vp, col(skin, side))
            self._draw_mesh(self.sph_vao, self._mat_sphere(j[elb], 6.0, 6.0, 6.0, rm[elb]), vp, col(pads, side))
            self._draw_mesh(self.cyl_vao, self._mat_segment(j[elb], j[wr], 5.4, 5.4), vp, col(skin, side))
            # Wrist tape + fist/hand
            self._draw_mesh(self.sph_vao, self._mat_sphere(j[wr], 4.8, 4.8, 4.8, rm[wr]), vp, col((0.92, 0.92, 0.94), side))
            hand_c = (j[wr] + j[fg]) * 0.5
            self._draw_mesh(self.sph_vao, self._mat_sphere(hand_c, 5.2, 6.5, 4.2, rm[wr]), vp, col(skin, side))

        # Legs (Left: 7->6->8; Right: 14->13->15)
        for side, hip, knee, ank in ((-1, 7, 6, 8), (1, 14, 13, 15)):
            self._draw_mesh(self.sph_vao, self._mat_sphere(j[hip], 9.0, 9.0, 9.0, rm[hip]), vp, col(trunks, side))
            self._draw_mesh(self.cyl_vao, self._mat_segment(j[hip], j[knee], 8.2, 8.2), vp, col(skin, side))
            self._draw_mesh(self.sph_vao, self._mat_sphere(j[knee], 7.4, 7.6, 7.4, rm[knee]), vp, col(pads, side))
            self._draw_mesh(self.cyl_vao, self._mat_segment(j[knee], j[ank], 6.5, 6.5), vp, col(skin, side))
            # Lower shin boot shaft + forward-pointing boot foot
            boot_top = j[knee] * 0.42 + j[ank] * 0.58
            self._draw_mesh(self.cyl_vao, self._mat_segment(boot_top, j[ank], 6.8, 6.8), vp, col(boots, side))
            boot_fwd = rm[ank][2]
            boot_down = -rm[ank][1]
            foot_c = j[ank] + boot_down * 6.5 + boot_fwd * 6.0
            self._draw_mesh(self.box_vao, self._mat_sphere(foot_c, 11.5, 8.5, 22.0, rm[ank]), vp, col(boots, side))

    def _draw_skeleton(self, pose: EvaluatedPose, vp: np.ndarray) -> None:
        j = pose.joints
        segs: List[Tuple[float, float, float, float, float, float]] = []
        links = [
            (1, 2), (2, 3), (3, 4), (4, 5),
            (1, 7), (7, 6), (6, 8),
            (1, 14), (14, 13), (13, 15),
            (3, 12), (12, 11), (11, 9), (9, 10),
            (3, 19), (19, 16), (16, 17), (17, 18),
        ]
        for a, b in links:
            c = (0.25, 0.95, 1.0) if a in (7, 6, 12, 11, 9) else ((1.0, 0.65, 0.25) if a in (14, 13, 19, 16, 17) else (0.95, 0.95, 0.45))
            segs.append((*j[a], *c))
            segs.append((*j[b], *c))
        self.ctx.disable(moderngl.DEPTH_TEST)
        self._draw_lines(segs, vp, alpha=0.95, width=2.5)
        for i in range(1, 20):
            c = (1.0, 0.25, 0.35, 1.0) if i == 1 else (0.95, 0.95, 0.98, 1.0)
            self._draw_mesh(self.sph_vao, self._mat_sphere(j[i], 3.2, 3.2, 3.2), vp, c)
        self.ctx.enable(moderngl.DEPTH_TEST)

    def _draw_reference_environment(self, opts: RenderOptions, vp: np.ndarray, is_w13_ref: bool = False) -> None:
        lines: List[Tuple[float, float, float, float, float, float]] = []

        if opts.show_floor_grid and opts.ref_preset not in ("hiac_roof_hole", "hiac_throw_off"):
            floor_y = -92.0 if opts.ref_preset == "hiac_attach" else 0.0
            half = 240
            step = 20
            for g in range(-half, half + 1, step):
                major = (g % 100 == 0)
                c = (0.34, 0.38, 0.46) if major else (0.20, 0.23, 0.28)
                lines.append((float(g), floor_y, float(-half), *c))
                lines.append((float(g), floor_y, float(half), *c))
                lines.append((float(-half), floor_y, float(g), *c))
                lines.append((float(half), floor_y, float(g), *c))
            # Origin XYZ axes (40u)
            lines.extend([
                (0, floor_y + 0.5, 0, 0.95, 0.25, 0.25), (45, floor_y + 0.5, 0, 0.95, 0.25, 0.25),
                (0, floor_y + 0.5, 0, 0.25, 0.95, 0.35), (0, floor_y + 45.5, 0, 0.25, 0.95, 0.35),
                (0, floor_y + 0.5, 0, 0.30, 0.55, 1.00), (0, floor_y + 0.5, 45, 0.30, 0.55, 1.00),
            ])

        if opts.show_ref_prop and opts.ref_preset == "barricade":
            # Exact No Mercy / WWE '13 ringside barricade reference: 105u tall, 30u thick along Z = 0 on Y = 0 floor.
            bar_m = np.eye(4, dtype=np.float32)
            bar_m[0, 0], bar_m[1, 1], bar_m[2, 2] = 360.0, 100.0, 26.0
            bar_m[0:3, 3] = [0.0, 50.0, 0.0]
            self._draw_mesh(self.box_vao, bar_m, vp, (0.16, 0.18, 0.23, 0.55))
            # Top padded rail cap at Y = 100..105
            cap_m = np.eye(4, dtype=np.float32)
            cap_m[0, 0], cap_m[1, 1], cap_m[2, 2] = 364.0, 6.0, 32.0
            cap_m[0:3, 3] = [0.0, 102.0, 0.0]
            self._draw_mesh(self.box_vao, cap_m, vp, (0.58, 0.64, 0.74, 0.88))
            for x in range(-180, 181, 45):
                lines.append((float(x), 0.0, -16.0, 0.55, 0.62, 0.74))
                lines.append((float(x), 105.0, -16.0, 0.55, 0.62, 0.74))
                lines.append((float(x), 0.0, 16.0, 0.55, 0.62, 0.74))
                lines.append((float(x), 105.0, 16.0, 0.55, 0.62, 0.74))
            lines.extend([
                (-180.0, 105.5, 0.0, 0.95, 0.80, 0.25), (180.0, 105.5, 0.0, 0.95, 0.80, 0.25),
            ])
        elif opts.show_ref_prop and opts.ref_preset == "hiac_wall_crash":
            # Open chain-link steel Cell wall / door wireframe at Z = 0, floor at Y = 0
            # (no solid opaque box so both Attacker at Z < 0 and Victim crashing to Z > 0 are 100% visible!).
            for x in range(-75, 76, 15):
                lines.append((float(x), 0.0, 0.0, 0.50, 0.56, 0.66))
                lines.append((float(x), 215.0, 0.0, 0.50, 0.56, 0.66))
            for y in range(0, 216, 15):
                lines.append((-75.0, float(y), 0.0, 0.50, 0.56, 0.66))
                lines.append((75.0, float(y), 0.0, 0.50, 0.56, 0.66))
            # Highlight steel door/panel frame posts & top beam in gold
            lines.extend([
                (-75.0, 0.0, 0.0, 0.95, 0.78, 0.28), (-75.0, 215.0, 0.0, 0.95, 0.78, 0.28),
                ( 75.0, 0.0, 0.0, 0.95, 0.78, 0.28), ( 75.0, 215.0, 0.0, 0.95, 0.78, 0.28),
                (-75.0, 215.0, 0.0, 0.95, 0.78, 0.28), ( 75.0, 215.0, 0.0, 0.95, 0.78, 0.28),
                (-75.0, 0.5, 0.0, 0.95, 0.78, 0.28), ( 75.0, 0.5, 0.0, 0.95, 0.78, 0.28),
            ])
        elif opts.show_ref_prop and opts.ref_preset == "hiac_roof_hole":
            # Open Cell roof wireframe at Y = +90 with a broken center roof hole + true lower ring mat!
            # Stock NM Cell ring mat sits 380u below roof (Y = -290); WWE '13 Cell ring mat sits 455u below (Y = -365).
            roof_y = 90.0
            mat_y = -365.0 if is_w13_ref else -290.0
            hx0, hx1, hz0, hz1 = -65.0, 65.0, -95.0, 35.0
            for x in range(-180, 181, 20):
                if hx0 < x < hx1:
                    lines.extend([
                        (float(x), roof_y, -180.0, 0.50, 0.58, 0.68), (float(x), roof_y, hz0, 0.50, 0.58, 0.68),
                        (float(x), roof_y, hz1, 0.50, 0.58, 0.68), (float(x), roof_y, 180.0, 0.50, 0.58, 0.68),
                    ])
                else:
                    lines.extend([(float(x), roof_y, -180.0, 0.50, 0.58, 0.68), (float(x), roof_y, 180.0, 0.50, 0.58, 0.68)])
            for z in range(-180, 181, 20):
                if hz0 < z < hz1:
                    lines.extend([
                        (-180.0, roof_y, float(z), 0.50, 0.58, 0.68), (hx0, roof_y, float(z), 0.50, 0.58, 0.68),
                        (hx1, roof_y, float(z), 0.50, 0.58, 0.68), (180.0, roof_y, float(z), 0.50, 0.58, 0.68),
                    ])
                else:
                    lines.extend([(-180.0, roof_y, float(z), 0.50, 0.58, 0.68), (180.0, roof_y, float(z), 0.50, 0.58, 0.68)])
            # Gold broken roof hole border
            lines.extend([
                (hx0, roof_y + 0.5, hz0, 0.95, 0.78, 0.25), (hx1, roof_y + 0.5, hz0, 0.95, 0.78, 0.25),
                (hx1, roof_y + 0.5, hz0, 0.95, 0.78, 0.25), (hx1, roof_y + 0.5, hz1, 0.95, 0.78, 0.25),
                (hx1, roof_y + 0.5, hz1, 0.95, 0.78, 0.25), (hx0, roof_y + 0.5, hz1, 0.95, 0.78, 0.25),
                (hx0, roof_y + 0.5, hz1, 0.95, 0.78, 0.25), (hx0, roof_y + 0.5, hz0, 0.95, 0.78, 0.25),
            ])
            # Lower ring mat grid at Y = -365
            for g in range(-180, 181, 30):
                lines.extend([
                    (float(g), mat_y, -180.0, 0.36, 0.42, 0.56), (float(g), mat_y, 180.0, 0.36, 0.42, 0.56),
                    (-180.0, mat_y, float(g), 0.36, 0.42, 0.56), (180.0, mat_y, float(g), 0.36, 0.42, 0.56),
                ])
        elif opts.show_ref_prop and opts.ref_preset == "hiac_throw_off":
            # Cell roof deck at Y = +90 (Z <= 0), gold ledge at Z = 0, vertical steel wall to outside floor!
            # Stock NM Cell floor sits 470u below roof (Y = -380); WWE '13 Cell floor sits 565u below (Y = -475).
            roof_y = 90.0
            floor_y = -475.0 if is_w13_ref else -380.0
            for x in range(-180, 181, 25):
                lines.extend([(float(x), roof_y, 0.0, 0.56, 0.64, 0.74), (float(x), roof_y, -220.0, 0.56, 0.64, 0.74)])
                lines.extend([(float(x), floor_y, 0.0, 0.42, 0.48, 0.58), (float(x), roof_y, 0.0, 0.42, 0.48, 0.58)])
            for z in range(0, -221, -25):
                lines.extend([(-180.0, roof_y, float(z), 0.50, 0.58, 0.68), (180.0, roof_y, float(z), 0.50, 0.58, 0.68)])
            for y in range(int(floor_y), int(roof_y) + 1, 40):
                lines.extend([(-180.0, float(y), 0.0, 0.42, 0.48, 0.58), (180.0, float(y), 0.0, 0.42, 0.48, 0.58)])
            # Gold roof rim edge bar at Z = 0, Y = +90
            lines.extend([(-180.0, roof_y + 0.6, 0.0, 0.95, 0.78, 0.25), (180.0, roof_y + 0.6, 0.0, 0.95, 0.78, 0.25)])
            # Outside ringside floor grid at Y = -480 (Z in [0..300])
            for g in range(-180, 181, 30):
                lines.extend([(float(g), floor_y, 0.0, 0.34, 0.38, 0.48), (float(g), floor_y, 300.0, 0.34, 0.38, 0.48)])
            for z in range(0, 301, 30):
                lines.extend([(-180.0, floor_y, float(z), 0.34, 0.38, 0.48), (180.0, floor_y, float(z), 0.34, 0.38, 0.48)])
        elif opts.show_ref_prop and opts.ref_preset in ("hiac_mount", "hiac_attach", "cage_wall"):
            # Exact HIAC chain-link wall at Z = 0; roof deck at Y = +90 (Z <= 0) for hiac_mount.
            w_min_x, w_max_x = -140, 140
            if opts.ref_preset == "hiac_mount":
                w_y0, w_y1 = -120, 90
                roof_y = 90.0
                # Solid steel top edge rail bar along (X, Y=90, Z=0)
                rail_m = np.eye(4, dtype=np.float32)
                rail_m[0, 0], rail_m[1, 1], rail_m[2, 2] = 280.0, 5.0, 6.0
                rail_m[0:3, 3] = [0.0, roof_y - 2.5, 0.0]
                self._draw_mesh(self.box_vao, rail_m, vp, (0.68, 0.72, 0.78, 0.92))
                # Translucent roof deck slab (Y=90, Z in [-180..0])
                roof_m = np.eye(4, dtype=np.float32)
                roof_m[0, 0], roof_m[1, 1], roof_m[2, 2] = 280.0, 2.0, 180.0
                roof_m[0:3, 3] = [0.0, roof_y - 1.0, -90.0]
                self._draw_mesh(self.box_vao, roof_m, vp, (0.28, 0.33, 0.40, 0.40))
                # Roof chain-link grid lines
                for x in range(w_min_x, w_max_x + 1, 20):
                    lines.append((float(x), roof_y + 0.4, 0.0, 0.58, 0.66, 0.76))
                    lines.append((float(x), roof_y + 0.4, -180.0, 0.58, 0.66, 0.76))
                for z in range(0, -181, -20):
                    c = (0.95, 0.78, 0.25) if z == -78 else (0.52, 0.60, 0.70)
                    lines.append((float(w_min_x), roof_y + 0.4, float(z), *c))
                    lines.append((float(w_max_x), roof_y + 0.4, float(z), *c))
                # Gold target stand line at Z = -45 (kRoofMountPos = 340 offset)
                lines.append((-50.0, roof_y + 0.8, -45.0, 0.95, 0.82, 0.22))
                lines.append(( 50.0, roof_y + 0.8, -45.0, 0.95, 0.82, 0.22))
            elif opts.ref_preset == "hiac_attach":
                w_y0, w_y1 = -92, 160
            else:
                w_y0, w_y1 = -110, 140

            # Vertical chain-link wall grid at Z = 0
            for x in range(w_min_x, w_max_x + 1, 20):
                lines.append((float(x), float(w_y0), 0.0, 0.52, 0.58, 0.66))
                lines.append((float(x), float(w_y1), 0.0, 0.52, 0.58, 0.66))
            for y in range(w_y0, w_y1 + 1, 20):
                lines.append((float(w_min_x), float(y), 0.0, 0.52, 0.58, 0.66))
                lines.append((float(w_max_x), float(y), 0.0, 0.52, 0.58, 0.66))

        self._draw_lines(lines, vp, alpha=0.85, width=1.2)

    def _shift_pose(self, pose: EvaluatedPose, delta: np.ndarray) -> EvaluatedPose:
        j = pose.joints + delta.reshape(1, 3)
        ys = j[1:20, 1]
        zs = j[1:20, 2]
        return EvaluatedPose(
            joints=j.astype(np.float32),
            rot_mats=pose.rot_mats,
            pelvis=(pose.pelvis + delta).astype(np.float32),
            min_y=float(ys.min()),
            max_y=float(ys.max()),
            min_z=float(zs.min()),
            max_z=float(zs.max()),
        )

    def _draw_scene_viewport(
        self,
        vx: int,
        vy: int,
        vw: int,
        vh: int,
        focus: np.ndarray,
        pose: EvaluatedPose,
        opts: RenderOptions,
        prev_pose: Optional[EvaluatedPose] = None,
        next_pose: Optional[EvaluatedPose] = None,
        trail: Optional[np.ndarray] = None,
        overlap_ref_pose: Optional[EvaluatedPose] = None,
        primary_tint: Optional[Tuple[float, float, float]] = None,
        partner_pose: Optional[EvaluatedPose] = None,
        overlap_ref_partner_pose: Optional[EvaluatedPose] = None,
        dist_override: Optional[float] = None,
        is_w13_ref: bool = False,
    ) -> None:
        self.ctx.viewport = (vx, vy, vw, vh)
        yr = math.radians(self.yaw_deg)
        pr = math.radians(self.pitch_deg)
        dist = float(dist_override) if dist_override is not None else self.distance
        eye = focus + np.array([
            dist * math.cos(pr) * math.sin(yr),
            dist * math.sin(pr),
            dist * math.cos(pr) * math.cos(yr),
        ], dtype=np.float32)

        proj = _perspective(38.0, vw / float(max(1, vh)), 4.0, 6000.0)
        view = _look_at(eye, focus, np.array([0.0, 1.0, 0.0], dtype=np.float32))
        vp = proj @ view

        self.mesh_prog["u_eye"].value = (float(eye[0]), float(eye[1]), float(eye[2]))

        # 1. Reference environment (floor grid + HIAC wall/roof)
        self._draw_reference_environment(opts, vp, is_w13_ref=is_w13_ref)

        # 2. Root motion trail
        if opts.show_root_trail and trail is not None and len(trail) >= 2:
            t_lines: List[Tuple[float, float, float, float, float, float]] = []
            n_t = len(trail)
            for i in range(n_t - 1):
                u = i / float(max(1, n_t - 1))
                c = (0.95, 0.30 + 0.60 * u, 0.90 - 0.70 * u)
                t_lines.append((*trail[i], *c))
                t_lines.append((*trail[i + 1], *c))
            self._draw_lines(t_lines, vp, alpha=0.92, width=2.5)

        # 3. Primary wrestler mannequin (+ paired Victim/Partner mannequin for 2-man animations)
        if opts.show_mannequin:
            self._draw_wrestler(pose, vp, alpha=1.0, tint_override=primary_tint, lr_tint=opts.lr_tint and primary_tint is None)
            if partner_pose is not None:
                self._draw_wrestler(partner_pose, vp, alpha=1.0, lr_tint=False, partner_style=True)

        # 4. Overlap reference wrestler (+ paired WWE '13 Victim ghost for 2-man animations!)
        if overlap_ref_pose is not None:
            shift_delta = (pose.pelvis - overlap_ref_pose.pelvis) if opts.align_pelvis else None
            ref_p = self._shift_pose(overlap_ref_pose, shift_delta) if shift_delta is not None else overlap_ref_pose
            ref_part_p = (
                self._shift_pose(overlap_ref_partner_pose, shift_delta)
                if (overlap_ref_partner_pose is not None and shift_delta is not None)
                else overlap_ref_partner_pose
            )
            if opts.show_mannequin:
                self.ctx.depth_mask = False
                self._draw_wrestler(ref_p, vp, alpha=float(opts.ref_alpha), tint_override=(0.14, 0.92, 0.86))
                if ref_part_p is not None:
                    self._draw_wrestler(ref_part_p, vp, alpha=float(opts.ref_alpha), tint_override=(0.95, 0.36, 0.82))
                self.ctx.depth_mask = True
            if opts.show_skeleton:
                self._draw_skeleton(ref_p, vp)
                if ref_part_p is not None:
                    self._draw_skeleton(ref_part_p, vp)
            if opts.show_error_lines:
                err_segs: List[Tuple[float, float, float, float, float, float]] = []
                for b_idx in (1, 3, 5, 9, 17, 6, 13, 8, 15):
                    pa = pose.joints[b_idx]
                    pb = ref_p.joints[b_idx]
                    dist = float(np.linalg.norm(pa - pb))
                    c = (1.0, 0.25, 0.25) if dist > 20.0 else ((1.0, 0.82, 0.22) if dist > 10.0 else (0.35, 1.0, 0.55))
                    err_segs.append((*pa, *c))
                    err_segs.append((*pb, *c))
                self.ctx.disable(moderngl.DEPTH_TEST)
                self._draw_lines(err_segs, vp, alpha=0.95, width=2.5)
                self.ctx.enable(moderngl.DEPTH_TEST)

        # 5. Onion-skin ghosts (translucent previous = cyan, next = amber)
        if opts.show_onion_skin and overlap_ref_pose is None:
            self.ctx.depth_mask = False
            if prev_pose is not None:
                self._draw_wrestler(prev_pose, vp, alpha=0.26, tint_override=(0.20, 0.85, 1.0))
            if next_pose is not None:
                self._draw_wrestler(next_pose, vp, alpha=0.26, tint_override=(1.0, 0.70, 0.18))
            self.ctx.depth_mask = True

        # 6. X-ray skeleton overlay
        if opts.show_skeleton:
            self._draw_skeleton(pose, vp)
            if partner_pose is not None:
                self._draw_skeleton(partner_pose, vp)

    def render(
        self,
        pose: EvaluatedPose,
        opts: RenderOptions,
        prev_pose: Optional[EvaluatedPose] = None,
        next_pose: Optional[EvaluatedPose] = None,
        trail: Optional[np.ndarray] = None,
        ref_pose: Optional[EvaluatedPose] = None,
        ref_trail: Optional[np.ndarray] = None,
        left_label: str = "",
        right_label: str = "",
        partner_pose: Optional[EvaluatedPose] = None,
        ref_partner_pose: Optional[EvaluatedPose] = None,
    ) -> Image.Image:
        self.msaa_fbo.use()
        self.ctx.viewport = (0, 0, self.width, self.height)
        self.ctx.clear(0.085, 0.095, 0.125, 1.0)

        mode = opts.compare_mode if ref_pose is not None else "single"
        primary_center = ((pose.pelvis + partner_pose.pelvis) * 0.5).astype(np.float32) if partner_pose is not None else pose.pelvis.copy()

        # Auto-pullback when a 2-man move separates vertically/horizontally (e.g. Throw Off Cell / Roof Crash)
        # so both the Thrower on the roof and the Victim plummeting to ringside stay cleanly in frame.
        sep = 0.0
        if partner_pose is not None:
            sep = max(sep, float(np.linalg.norm(pose.pelvis - partner_pose.pelvis)))
        if ref_pose is not None and ref_partner_pose is not None:
            sep = max(sep, float(np.linalg.norm(ref_pose.pelvis - ref_partner_pose.pelvis)))
        eff_dist = max(self.distance, sep * 1.65 + 160.0) if (opts.follow_pelvis and sep > 120.0) else self.distance

        if mode == "side_by_side" and ref_pose is not None:
            half_w = self.width // 2
            ref_center = ((ref_pose.pelvis + ref_partner_pose.pelvis) * 0.5).astype(np.float32) if ref_partner_pose is not None else ref_pose.pelvis.copy()
            # Shared focus point so both views align vertically/horizontally on the exact same wall/roof!
            if opts.follow_pelvis:
                base_focus = ((primary_center + ref_center) * 0.5).astype(np.float32)
            else:
                base_focus = np.zeros(3, dtype=np.float32)
            focus = base_focus + self.pan_offset
            self._draw_scene_viewport(0, 0, half_w - 1, self.height, focus, pose, opts,
                                      prev_pose=prev_pose, next_pose=next_pose, trail=trail,
                                      partner_pose=partner_pose, dist_override=eff_dist,
                                      is_w13_ref=("WWE" in left_label))
            self._draw_scene_viewport(half_w + 1, 0, self.width - half_w - 1, self.height, focus, ref_pose, opts,
                                      trail=ref_trail, partner_pose=ref_partner_pose, dist_override=eff_dist,
                                      is_w13_ref=("WWE" in right_label))
        elif mode == "overlap" and ref_pose is not None:
            base_focus = (primary_center if opts.follow_pelvis else np.zeros(3, dtype=np.float32))
            focus = base_focus + self.pan_offset
            self._draw_scene_viewport(0, 0, self.width, self.height, focus, pose, opts,
                                      trail=trail, overlap_ref_pose=ref_pose, partner_pose=partner_pose,
                                      overlap_ref_partner_pose=ref_partner_pose, dist_override=eff_dist,
                                      is_w13_ref=("WWE" in left_label))
        else:
            focus = (primary_center if opts.follow_pelvis else np.zeros(3, dtype=np.float32)) + self.pan_offset
            self._draw_scene_viewport(0, 0, self.width, self.height, focus, pose, opts,
                                      prev_pose=prev_pose, next_pose=next_pose, trail=trail,
                                      partner_pose=partner_pose, dist_override=eff_dist,
                                      is_w13_ref=("WWE" in left_label))

        self.ctx.copy_framebuffer(self.resolve_fbo, self.msaa_fbo)
        raw = self.resolve_fbo.read(components=4)
        img = Image.frombytes("RGBA", (self.width, self.height), raw).transpose(Image.Transpose.FLIP_TOP_BOTTOM).convert("RGB")

        if mode in ("side_by_side", "overlap") and (left_label or right_label):
            from PIL import ImageDraw
            dr = ImageDraw.Draw(img)
            # Sanitize non-ASCII punctuation so PIL's default bitmap font never draws tofu boxes.
            safe_left = left_label.replace("\u2014", "-").replace("\u2013", "-").replace("\u2019", "'")
            safe_right = right_label.replace("\u2014", "-").replace("\u2013", "-").replace("\u2019", "'")
            if mode == "side_by_side":
                half_w = self.width // 2
                dr.line([(half_w, 0), (half_w, self.height)], fill=(65, 78, 102), width=2)
                if safe_left:
                    dr.rectangle([8, 8, min(half_w - 8, 14 + len(safe_left) * 7), 30], fill=(14, 18, 26))
                    dr.text((14, 13), safe_left, fill=(245, 195, 75))
                if safe_right:
                    dr.rectangle([half_w + 10, 8, min(self.width - 8, half_w + 16 + len(safe_right) * 7), 30], fill=(14, 18, 26))
                    dr.text((half_w + 16, 13), safe_right, fill=(55, 235, 220))
            elif mode == "overlap":
                ghost_tag = "CYAN/MAGENTA" if ref_partner_pose is not None else "CYAN"
                banner = f"SOLID = {safe_left}   |   {ghost_tag} = {safe_right}"
                dr.rectangle([8, 8, min(self.width - 8, 18 + len(banner) * 6), 30], fill=(14, 18, 26))
                dr.text((14, 13), banner, fill=(220, 235, 245))
        return img

    def release(self) -> None:
        for obj in (
            self.msaa_fbo, self.resolve_fbo, self.color_rb, self.depth_rb, self.resolve_tex,
            self.box_vao, self.sph_vao, self.cyl_vao, self.box_vbo, self.sph_vbo, self.cyl_vbo,
            self.mesh_prog, self.line_prog, self.ctx,
        ):
            if obj is not None:
                try:
                    obj.release()
                except Exception:
                    pass
