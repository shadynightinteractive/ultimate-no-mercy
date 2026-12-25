#!/usr/bin/env python3
"""vpw64moves_check.py (2026-12-03): ri_cli vpw64moves's output against the Python reference
(tools\\romimport\\wtmoves.py --game vpw64), byte for byte: movelib_vpw64.bin, all 99 moves.json / moveset.json, report.txt.

    python vpw64moves_check.py <ri_cli vpw64moves out folder> <wtmoves.py --game vpw64 out folder>

Exit 1 when any file differs or is in one folder only."""
import os, sys

from wtmoves_check import main

if __name__ == "__main__":
    main()
