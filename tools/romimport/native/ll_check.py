"""ll_check.py (worldtour, 2026-12-01): libultra's long-long helpers as the interpreters' hooks -- ri_mips.cpp add_ll_hooks
(ri_cli lltest) against mipsemu.py ll_hooks -- on cases chosen to reach every branch: signs, zero, division by zero, the
overflowing division, shifts past 31 and 63, and conversions that round (ties to even), both ways, near 2^24, 2^53, 2^63, 2^64.
Each case compares v0, v1, f0, f1 and the arguments' home words at sp (or the stop).

    python tools/romimport/native/ll_check.py --ri <ri_cli.exe> --out <scratch folder>

Exit 1 when anything differs."""
import argparse, os, subprocess, sys

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
sys.path.insert(0, os.path.join(SRC, "rig", "harness"))
import mipsemu

M = (1 << 64) - 1
VALUES = [0, 1, 2, 3, 7, 10, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0x100000000, 0x123456789ABCDEF0, 0x7FFFFFFFFFFFFFFF,
          0x8000000000000000, M, M - 1, (1 << 24) + 1, (1 << 24) + 3, (1 << 25) + 2, (1 << 25) + 6, (1 << 53) + 1, (1 << 53) + 3,
          (1 << 54) + 2, (1 << 63) + (1 << 39), (1 << 63) + (1 << 40) - 1, -1 & M, -5 & M, -((1 << 24) + 1) & M, -((1 << 53) + 3) & M,
          -(1 << 63) & M, 63, 64, 65, 0xFFFFFFFFFFFFFF80]


def cases():
    out = []
    for n in mipsemu.LL_HELPERS:
        conv = n.endswith(("_to_f", "_to_d"))
        for a in VALUES:
            for b in ([0] if conv else VALUES):
                out.append("%s %X %X" % (n, a, b))
    return out


def py(line):
    n, a, b = line.split(); a, b = int(a, 16), int(b, 16)
    E = mipsemu.Emu(b"")
    E.r[4], E.r[5], E.r[6], E.r[7], E.r[29] = a >> 32, a & 0xFFFFFFFF, b >> 32, b & 0xFFFFFFFF, 0x80100000
    try:
        mipsemu.ll_hooks({n: 0x80001000})[0x80001000](E)
        res = "%08X %08X %08X %08X %08X %08X %08X %08X" % (E.r[2], E.r[3], E.f[0], E.f[1], E.r32(0x80100000), E.r32(0x80100004),
                                                         E.r32(0x80100008), E.r32(0x8010000C))
    except mipsemu.Stop as s: res = "stop %s" % s
    return line + " -> " + res


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--ri", required=True); ap.add_argument("--out", required=True)
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    cs = cases()
    pin, pout = os.path.join(a.out, "ll_cases.txt"), os.path.join(a.out, "ll_out.txt")
    open(pin, "w", newline="\n").write("".join(c + "\n" for c in cs))
    r = subprocess.run([a.ri, "lltest", pin, pout], capture_output=True, text=True)
    if r.returncode: sys.exit("ri_cli failed: %s" % (r.stderr or r.stdout).strip()[-300:])
    made = open(pout).read().splitlines()
    ref = [py(c) for c in cs]
    diff = [i for i in range(max(len(ref), len(made))) if i >= len(ref) or i >= len(made) or ref[i] != made[i]]
    print("long-long helpers: %d cases, %d the same, %d different" % (len(ref), len(ref) - len(diff), len(diff)))
    for i in diff[:10]: print("   py ", ref[i] if i < len(ref) else "-"); print("   c++", made[i] if i < len(made) else "-")
    os.remove(pin); os.remove(pout)
    sys.exit(1 if diff else 0)


if __name__ == "__main__":
    main()
