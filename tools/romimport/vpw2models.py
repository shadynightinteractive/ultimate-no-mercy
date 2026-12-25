"""vpw2models.py (2026-12-03): Virtual Pro Wrestling 2 (Japan, NA2J, 98 wrestlers) models built by VPW2's own code from the ROM
alone -- zero load maps, zero captures. C++ twin: exe/WWFNoMercyRecomp/src/romimport/ri_models.cpp vpw2_select_built / vpw2_load.

How (all of it VPW2's own code in mipsemu on an image built directly from the ROM):
 1. Main segment (ROM 0x1000..0x4BF40 -> RAM 0x80000400) + Overlay 0 (ROM 0x4BF40..0x71A90 -> RAM 0x800E6AF0).
 2. MOVE_TABLES_INIT (0x800FDD2C), then *0x8003FD8C = 0x80500000, *0x8003FD90 = 0x80520000, ROSTER_BUILD (0x8000B3E4):
    leaves the initialized select/roster RAM image S (heap stops at ~0x80663E40).
 3. Per (game_id, costume 0..3):
    - PARTICIPANT (0x8000B748(gid, c, 0x807A0000)) -> 305-byte (0x131) participant struct;
    - Slot 0 setup on S: object pool *0x800559F0 = 0x80700000 (counts 0 at 0x80056360/62), PART_LIST 0x800B5CC0,
      PART_STRUCT 0x800980D0, PART_COSTUME 0x800A3FA0;
    - SLOT_LOADER (0x80014730(0, gid, c)) with scratch heap from 0x80680000 -> full model + mask overlays composited
      into RAM textures/palettes at VPW2_PARTS (0x800A0740) and descriptor at VPW2_DESC (0x800A35D0, 0x270 bytes).
"""
import os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(SRC, "rig", "harness"))
import mipsemu

MAIN_ROM, MAIN_END, MAIN_RAM = 0x1000, 0x4BF40, 0x80000400
OVL0_ROM, OVL0_END, OVL0_RAM = 0x4BF40, 0x71A90, 0x800E6AF0

MALLOC, FREE = 0x80000898, 0x80000A00
FILE_INFO, FILE_READ = 0x80003DC4, 0x80003E88
RET0_A, RET0_B = 0x8002B020, 0x8002B090

MOVE_TABLES_INIT = 0x800FDD2C
ROSTER_BUILD = 0x8000B3E4
PARTICIPANT = 0x8000B748
SLOT_LOADER = 0x80014730

ROSTER = 0x8003FAB0
PART_LIST = 0x800B5CC0
PART_STRUCT = 0x800980D0
PART_COSTUME = 0x800A3FA0
PART_SIZE = 0x131
POOL_BASE = 0x800559F0
POOL_COUNT = 0x80056360
POOL_SCRATCH = 0x80700000
INIT_HEAP0 = 0x80600000
LOAD_HEAP0 = 0x80680000

VPW2_DESC = 0x800A35D0
VPW2_DESC_SIZE = 0x270
VPW2_PARTS = 0x800A0740
SCALE0, SCALE_STRIDE = 0x800704D8, 0xC0
HAND_KINDS = 0x8004067C


def base_image(rom):
    if len(rom) < OVL0_END:
        raise SystemExit("Virtual Pro Wrestling 2 ROM is shorter than its main + overlay 0 segments")
    img = bytearray(0x800000)
    img[MAIN_RAM & 0x7FFFFF:(MAIN_RAM & 0x7FFFFF) + (MAIN_END - MAIN_ROM)] = rom[MAIN_ROM:MAIN_END]
    img[OVL0_RAM & 0x7FFFFF:(OVL0_RAM & 0x7FFFFF) + (OVL0_END - OVL0_ROM)] = rom[OVL0_ROM:OVL0_END]
    return bytes(img)


def emu(img, F, heap0, f6b_ovr=None):
    E = mipsemu.Emu(img)
    H = [heap0]
    def malloc(e):
        n = (e.r[4] + 15) & ~15
        e.r[2] = H[0]
        H[0] += n
        return True
    def rd_info(e):
        fid = e.r[5] & 0xFFFF
        d = f6b_ovr if (fid == 0x6B and f6b_ovr is not None) else F(fid)
        e.w32(e.r[4] + 8, len(d) if d is not None else 0)
        e.r[2] = e.r[4]
        return True
    def rd_file(e):
        fid = e.r[5] & 0xFFFF
        d = f6b_ovr if (fid == 0x6B and f6b_ovr is not None) else F(fid)
        e.w32(e.r[4] + 8, len(d))
        e.wbytes(e.r[6], d)
        e.r[2] = e.r[4]
        return True
    def ret0(e):
        e.r[2] = 0
        return True
    E.hooks.update({
        MALLOC: malloc,
        FREE: lambda e: True,
        FILE_INFO: rd_info,
        FILE_READ: rd_file,
        RET0_A: ret0,
        RET0_B: ret0,
    })
    E.heap = H
    return E


def select_built(rom, F, f6b_ovr=None):
    """Build VPW2's initialized Select/Roster RAM image (8 MB) from the ROM alone."""
    E = emu(base_image(rom), F, INIT_HEAP0, f6b_ovr=f6b_ovr)
    E.call(MOVE_TABLES_INIT, [], max_steps=50_000_000)
    E.w32(0x8003FD8C, 0x80500000)
    E.w32(0x8003FD90, 0x80520000)
    E.call(ROSTER_BUILD, [], max_steps=300_000_000)
    return bytes(E.m)


def load(sel_img, F, gid, costume, f6b_ovr=None):
    """Run VPW2's PARTICIPANT + SLOT_LOADER for one (gid, costume) in slot 0 -> 8 MB RAM image."""
    E0 = emu(sel_img, F, LOAD_HEAP0, f6b_ovr=f6b_ovr)
    E0.wbytes(0x807A0000, bytes(PART_SIZE))
    E0.call(PARTICIPANT, [gid, costume, 0x807A0000], max_steps=20_000_000)
    part = E0.rbytes(0x807A0000, PART_SIZE)

    m = bytearray(sel_img)
    struct.pack_into(">I", m, POOL_BASE & 0x7FFFFF, POOL_SCRATCH)
    struct.pack_into(">hh", m, POOL_COUNT & 0x7FFFFF, 0, 0)
    lst = [0xFF] * 40
    lst[0] = gid
    struct.pack_into(">40H", m, PART_LIST & 0x7FFFFF, *lst)
    a = PART_STRUCT & 0x7FFFFF
    m[a:a + PART_SIZE] = part
    m[PART_COSTUME & 0x7FFFFF] = costume

    E = emu(bytes(m), F, LOAD_HEAP0, f6b_ovr=f6b_ovr)
    E.call(SLOT_LOADER, [0, gid, costume], max_steps=200_000_000)
    return bytes(E.m)


def scale_of(ram, slot=0):
    s = [struct.unpack_from(">f", ram, (SCALE0 + SCALE_STRIDE * slot + o) & 0x7FFFFF)[0] for o in (0, 0x14, 0x28)]
    if max(s) - min(s) >= 1e-6 or not (0.85 < s[0] < 1.25):
        raise SystemExit("vpw2models: non-uniform scale %s at slot %d" % (s, slot))
    return float(s[0])


def roster_gids(rom):
    """The 98 real wrestlers' game IDs (k=1..98) from VPW2's static roster table."""
    img = base_image(rom)
    r32 = lambda a: struct.unpack_from(">I", img, a & 0x7FFFFF)[0]
    r16 = lambda a: struct.unpack_from(">H", img, a & 0x7FFFFF)[0]
    return [r16(r32(ROSTER + 4 * k)) for k in range(1, 99)]


def tex_size(hdr):
    w, h = hdr[0] + 1, hdr[1] + 1
    return 8 + w * h * (8 if hdr[2] == 1 else 4) // 8


def pal_size(hdr):
    return 512 if hdr[2] == 1 else max(0x20, 2 * struct.unpack_from(">H", hdr, 2)[0])


def capture(ram, slot=0):
    """Read VPW2's 0x270 descriptor and every loaded part's RAM texture/palette (parts 1..20, 21, 22..24)."""
    def rb(a, n):
        at = a & 0x7FFFFF
        return bytes(ram[at:at + n])
    desc = rb(VPW2_DESC + slot * VPW2_DESC_SIZE, VPW2_DESC_SIZE)
    order = [(k, 8 * k) for k in range(1, 21)] + [(21, 0xA8)] + [(22 + i, 0xB0 + 8 * i) for i in range(3)]
    parts = []
    for k, at in order:
        m, t, p = struct.unpack_from(">HHH", desc, at)
        if not m:
            continue
        ps = VPW2_PARTS + slot * 0x514 + k * 0x34
        ta = struct.unpack_from(">I", ram, (ps + 0x20) & 0x7FFFFF)[0]
        pa = struct.unpack_from(">I", ram, (ps + 0x24) & 0x7FFFFF)[0]
        tex = pal = None
        if t and ta:
            h = rb(ta, 8)
            tex = rb(ta, tex_size(h))
            if pa:
                pal = rb(pa, pal_size(tex))
        parts.append(dict(k=k, at=at, mesh=m, tex_id=t, pal_id=p, tex=tex, pal=pal))
    return desc, parts


SKEL_WM_ATTACH, SKEL_WM_PLACE, SKEL_WM_HANDS, SKEL_WM_FLAGS, SKEL_MAGIC_AT = 0x25A, 0x260, 0x262, 0x264, 0x268
SKEL_MAGIC_WM = 0x574D324B
# Part 21 (second head piece, e.g. Tiger Mask ears / Great Sasuke & Dragon Kid & Kendo Kashin mask crests) rides on BONE(5)
# (head) via the first free attachment slot: nibble 0 = 1 -> BONE(5), top nibble 0xF (-1 * 2 = -2.0f z-bias).
P21_ATTACH_CODE = 0xF001


def nm_descriptor(vd):
    """VPW2's 0x270 descriptor -> No Mercy's SKEL_WM 0x270 descriptor, returning (desc_bytes, p21_att_slot_or_None)."""
    nm = bytearray(0x270)
    for k in range(1, 21):
        nm[8 * k:8 * k + 8] = vd[8 * k:8 * k + 8]
    for i in range(3):
        nm[0xC8 + 8 * i:0xC8 + 8 * i + 8] = vd[0xB0 + 8 * i:0xB0 + 8 * i + 8]
    nm[SKEL_WM_ATTACH:SKEL_WM_ATTACH + 6] = vd[0x25E:0x264]
    nm[SKEL_WM_PLACE:SKEL_WM_PLACE + 2] = vd[0x26A:0x26C]
    fl = struct.unpack_from(">I", vd, 0x248)[0] & 0x00FFFFFF
    struct.pack_into(">I", nm, SKEL_WM_FLAGS, fl)
    p21_slot = None
    if struct.unpack_from(">H", vd, 0xA8)[0]:
        for i in range(3):
            if not struct.unpack_from(">H", nm, 0xC8 + 8 * i)[0]:
                nm[0xC8 + 8 * i:0xC8 + 8 * i + 8] = vd[0xA8:0xB0]
                struct.pack_into(">H", nm, SKEL_WM_ATTACH + 2 * i, P21_ATTACH_CODE)
                p21_slot = i
                break
        if p21_slot is None:
            raise SystemExit("vpw2models: part 21 set with all 3 attachment slots occupied")
    struct.pack_into(">I", nm, SKEL_MAGIC_AT, SKEL_MAGIC_WM)
    return bytes(nm), p21_slot

