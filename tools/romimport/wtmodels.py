"""wtmodels.py (worldtour, 2026-12-01): WCW vs. nWo: World Tour's wrestler models, built by World Tour's own code from the ROM --
the way revmodels.py builds Revenge's. The C++ twin is the exe importer's ri_models.cpp (wt_match_image, wt_load).

How (World Tour's code in mipsemu, on an image made from the ROM alone -- no capture, no load map):
  the image = the main segment (ROM 0x1000 -> RAM 0x80000400, up to the file data) + the draw-node pool given a scratch base
  (0x80041058 = 0x80700000, its count 0x80041860 = 0: Revenge's object-pool recipe; the pool is a heap block the boot makes);
  then per man, alone in slot 0: the model 0x8000C854(slot, code, costume, 0; three colour bytes on the stack) -- the code is
  his group << 8 | his row (1-based), as the roster records give them; the costume is clamped by the game to his list (its
  0x8000B950); the fourth argument is clamped to 0 by its 0x8000B9D0 (World Tour has no masks).
  Hooks: malloc 0x800007F4 (a bump heap), free 0x800008FC (nothing), file info 0x80004D24 / read 0x80004DDC (the unpacked
  file from the ROM), libultra's long-long helpers (mipsemu.ll_hooks: the build's arithmetic calls them); the mesh loader
  0x80005D20 and the picture loader 0x80006478 are logged (their part struct and files).

    python wtmodels.py <code> [<costume>] [--out <ram.bin>]      prints the calls"""
import os, struct, sys
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE); sys.path.insert(0, os.path.join(SRC, "rig", "harness"))
import mipsemu
from roms import Roms

MAIN_ROM, MAIN_RAM, MAIN_END = 0x1000, 0x80000400, 0x39490      # (romtable.GAMES["worldtour"]'s base: the file data)
POOL_BASE, POOL_COUNT, SCRATCH = 0x80041058, 0x80041860, 0x80700000
HEAP0 = 0x80600000
MALLOC, FREE, FILE_INFO, FILE_READ = 0x800007F4, 0x800008FC, 0x80004D24, 0x80004DDC
MESH_LOAD, PICTURE_LOAD, BUILD = 0x80005D20, 0x80006478, 0x8000C854
# libultra's long-long helpers in World Tour (ll.c, llcvt.c, in their source order)
LL = {"__ull_div": 0x800134E8, "__ll_lshift": 0x80013524, "__ll_rem": 0x80013550, "__ll_div": 0x8001358C, "__ll_mul": 0x800135E8,
      "__ll_rshift": 0x80013714, "__ll_to_d": 0x800138B4, "__ll_to_f": 0x800138CC, "__ull_to_d": 0x800138E4, "__ull_to_f": 0x80013918}
PARTS = 0x800507D0          # slot 0's part structs: + 0x28 k (k 1-22); + 0x18 its picture, + 0x1C its palette

# Virtual Pro Wrestling 64 (Japan, NVPJ): same 1997 engine, its own addresses and 56-byte costume table
VPW64_MAIN_END = 0x4AD00
VPW64_POOL_BASE, VPW64_POOL_COUNT = 0x800528C8, 0x800530D0
VPW64_INIT_HEAP0 = 0x80500000
VPW64_MALLOC, VPW64_FREE, VPW64_FILE_INFO, VPW64_FILE_READ = 0x800007F4, 0x80000904, 0x80004E44, 0x80004F24
VPW64_MESH_LOAD, VPW64_PICTURE_LOAD, VPW64_BUILD = 0x80005E90, 0x80006D64, 0x8000DF3C
VPW64_COSTUME_INIT, VPW64_COSTUME_ENTRY = 0x8002A46C, 0x8002A500
VPW64_PARTS = 0x80061FA0
VPW64_LL = {
    "__ull_rshift": 0x80013B10, "__ull_rem": 0x80013B3C, "__ull_div": 0x80013B78, "__ll_lshift": 0x80013BB4,
    "__ll_rem": 0x80013BE0, "__ll_div": 0x80013C1C, "__ll_mul": 0x80013C78, "__ll_rshift": 0x80013DA4,
    "__ll_to_d": 0x80013F44, "__ll_to_f": 0x80013F5C, "__ull_to_d": 0x80013F74, "__ull_to_f": 0x80013FA8,
}

def match_image(rom):
    m = bytearray(0x800000)
    m[MAIN_RAM & 0x7FFFFF:(MAIN_RAM & 0x7FFFFF) + MAIN_END - MAIN_ROM] = rom[MAIN_ROM:MAIN_END]
    struct.pack_into(">I", m, POOL_BASE & 0x7FFFFF, SCRATCH); struct.pack_into(">h", m, POOL_COUNT & 0x7FFFFF, 0)
    return bytes(m)

def vpw64_match_image(rom):
    """VPW64 RAM image: main segment + scratch pool + COSTUME_INIT run once (populates *0x80048D80 with 99 x 4 x 56B)"""
    m = bytearray(0x800000)
    m[MAIN_RAM & 0x7FFFFF:(MAIN_RAM & 0x7FFFFF) + VPW64_MAIN_END - MAIN_ROM] = rom[MAIN_ROM:VPW64_MAIN_END]
    struct.pack_into(">I", m, VPW64_POOL_BASE & 0x7FFFFF, SCRATCH)
    struct.pack_into(">h", m, VPW64_POOL_COUNT & 0x7FFFFF, 0)
    E = mipsemu.Emu(bytes(m))
    H = [VPW64_INIT_HEAP0]
    def malloc(x): n = (x.r[4] + 15) & ~15; x.r[2] = H[0]; H[0] += n; return True
    E.hooks.update(mipsemu.ll_hooks(VPW64_LL))
    E.hooks.update({VPW64_MALLOC: malloc, VPW64_FREE: lambda x: True})
    E.call(VPW64_COSTUME_INIT, [], max_steps=10_000_000)
    return bytes(E.m[:0x800000])

def vpw64_entry(img, code, costume):
    """COSTUME_ENTRY(code, costume) -> (attire, mask, (col0, col1, col2)) from the 56-byte costume struct"""
    E = mipsemu.Emu(img)
    E.hooks.update(mipsemu.ll_hooks(VPW64_LL))
    ea = E.call(VPW64_COSTUME_ENTRY, [code, costume]) & 0x7FFFFF
    ent = img[ea:ea + 56]
    return ent[0x33], ent[0x32], (ent[0x34], ent[0x35], ent[0x36])

def vpw64_load(img, F, code, costume, override=None):
    """one VPW64 wrestler in slot 0 -> (RAM after the build, loader calls)"""
    attire, mask, colours = override if override is not None else vpw64_entry(img, code, costume)
    E = mipsemu.Emu(img)
    H = [HEAP0]
    def malloc(x): n = (x.r[4] + 15) & ~15; x.r[2] = H[0]; H[0] += n; return True
    def info(x):
        a = x.r[4]; x.w32(a, 0); x.w32(a + 4, 0); x.w32(a + 8, len(F(x.r[5] & 0xFFFF))); x.w32(a + 12, 0); x.r[2] = a; return True
    def read(x): x.wbytes(x.r[6], F(x.r[5] & 0xFFFF)); x.r[2] = x.r[6]; return True
    calls = []
    def mesh(x): calls.append(("mesh", x.r[4], x.r[5] & 0xFFFF)); return False
    def picture(x): calls.append(("picture", x.r[4], x.r[5] & 0xFFFF, x.r[6] & 0xFFFF)); return False
    E.hooks.update(mipsemu.ll_hooks(VPW64_LL))
    E.hooks.update({VPW64_MALLOC: malloc, VPW64_FREE: lambda x: True, VPW64_FILE_INFO: info, VPW64_FILE_READ: read,
                    VPW64_MESH_LOAD: mesh, VPW64_PICTURE_LOAD: picture})
    s8 = lambda b: (b - 256 if b >= 128 else b) & 0xFFFFFFFF
    E.call(VPW64_BUILD, [0, code, attire, mask], stack_args=[s8(c) for c in colours], max_steps=30_000_000)
    return bytes(E.m[:0x800000]), calls

def load(img, F, code, costume, colours=(0, 0, 0)):
    """one man in slot 0 -> (RAM after the build, the loaders' calls: ("mesh", part, file) / ("picture", part, file, file))"""
    E = mipsemu.Emu(img)
    H = [HEAP0]
    def malloc(x): n = (x.r[4] + 15) & ~15; x.r[2] = H[0]; H[0] += n; return True
    def info(x):
        a = x.r[4]; x.w32(a, 0); x.w32(a + 4, 0); x.w32(a + 8, len(F(x.r[5] & 0xFFFF))); x.w32(a + 12, 0); x.r[2] = a; return True
    def read(x): x.wbytes(x.r[6], F(x.r[5] & 0xFFFF)); x.r[2] = x.r[6]; return True
    calls = []
    def mesh(x): calls.append(("mesh", x.r[4], x.r[5] & 0xFFFF)); return False
    def picture(x): calls.append(("picture", x.r[4], x.r[5] & 0xFFFF, x.r[6] & 0xFFFF)); return False
    E.hooks.update(mipsemu.ll_hooks(LL))
    E.hooks.update({MALLOC: malloc, FREE: lambda x: True, FILE_INFO: info, FILE_READ: read, MESH_LOAD: mesh, PICTURE_LOAD: picture})
    s8 = lambda b: b & 0xFFFFFFFF
    E.call(BUILD, [0, code, costume, 0], stack_args=[s8(c) for c in colours], max_steps=30_000_000)
    return bytes(E.m[:0x800000]), calls

def tex_size(h):
    """a picture's bytes by its 8-byte header (wmport.tex_size)"""
    return 8 + (h[0] + 1) * (h[1] + 1) * (8 if h[2] == 1 else 4) // 8

def pal_size(h):
    """its palette's bytes (wmport.pal_size)"""
    return 512 if h[2] == 1 else max(0x20, 2 * struct.unpack_from(">H", h, 2)[0])

def capture(ram, calls, parts=PARTS):
    """the man in slot 0 after a build: {k: (mesh file, picture, palette)} for every part k his build loaded a mesh into (1-22),
    k in order; the picture and palette as his part struct holds them (+ 0x18, + 0x1C: what the game draws), None for none.
    World Tour's / VPW64's own parts: 1-19 the body (Revenge's 1-19), 20 a head piece some costumes have (riding the head, 5),
    21 / 22 the soles (riding the feet, 8 / 15). The build loads each part once; the mesh calls outside slot 0's part structs are
    the drop shadow's (flat quad under each bone) and aren't his."""
    r32 = lambda a: struct.unpack_from(">I", ram, a & 0x7FFFFF)[0]
    def rb(a, n): a &= 0x7FFFFF; return bytes(ram[a:a + n])
    mesh = {}
    for c in calls:
        if c[0] != "mesh": continue
        o = c[1] - parts
        if 0 <= o < 23 * 0x28 and o % 0x28 == 0 and o: mesh[o // 0x28] = c[2]
    out = {}
    for k in sorted(mesh):
        ps = parts + 0x28 * k
        ta, pa = r32(ps + 0x18), r32(ps + 0x1C)
        tex = rb(ta, tex_size(rb(ta, 8))) if ta else None
        pal = rb(pa, pal_size(tex[:8])) if tex and pa else None
        out[k] = (mesh[k], tex, pal)
    return out

def vpw64_capture(ram, calls):
    return capture(ram, calls, parts=VPW64_PARTS)

def capture_text(got):
    """the twin's form of a capture: one line a part -- k, mesh, SHA-1 of the picture, of the palette (- for none)"""
    import hashlib
    h = lambda b: hashlib.sha1(b).hexdigest() if b is not None else "-"
    return "".join("%d %X %s %s\n" % (k, m, h(t), h(p)) for k, (m, t, p) in got.items())

def calls_text(calls):
    """the twin's form of the calls: one line each"""
    return "".join(" ".join([c[0]] + ["%X" % v for v in c[1:]]) + "\n" for c in calls)

if __name__ == "__main__":
    R = Roms(); rom = R.rom("worldtour")
    if rom is None: sys.exit("World Tour's ROM isn't there")
    code = int(sys.argv[1], 0); costume = int(sys.argv[2], 0) if len(sys.argv) > 2 and not sys.argv[2].startswith("--") else 0
    ram, calls = load(match_image(rom), R.files("worldtour"), code, costume)
    sys.stdout.write(calls_text(calls))
    if "--out" in sys.argv: open(sys.argv[sys.argv.index("--out") + 1], "wb").write(ram)
