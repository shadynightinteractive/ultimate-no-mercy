#!/usr/bin/env python3
"""wtmoves_check.py (worldtour, 2026-12-01): ri_cli wtmoves's output against the Python reference (tools\\romimport\\wtmoves.py),
byte for byte: movelib_worldtour.bin, every man's moves.json and moveset.json, report.txt.

    python wtmoves_check.py <ri_cli wtmoves out folder> <wtmoves.py out folder>

Exit 1 when any file differs or is in one folder only."""
import os, sys

def files(d):
    out = set()
    for root, _, fs in os.walk(d):
        for f in fs: out.add(os.path.relpath(os.path.join(root, f), d))
    return out

def main():
    a, b = sys.argv[1], sys.argv[2]
    fa, fb = files(a), files(b)
    bad = 0
    for p in sorted(fa | fb):
        if p not in fa or p not in fb:
            print("%-40s only in %s" % (p, "C++" if p in fa else "Python")); bad += 1; continue
        x, y = open(os.path.join(a, p), "rb").read(), open(os.path.join(b, p), "rb").read()
        if x != y:
            at = next((i for i in range(min(len(x), len(y))) if x[i] != y[i]), min(len(x), len(y)))
            print("%-40s DIFFERENT (%d / %d bytes, first at %d)" % (p, len(x), len(y), at)); bad += 1
    print("%d files: %s" % (len(fa | fb), "SAME" if not bad else "%d DIFFERENT" % bad))
    sys.exit(1 if bad else 0)

if __name__ == "__main__":
    main()
