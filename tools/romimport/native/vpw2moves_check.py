#!/usr/bin/env python3
"""vpw2moves_check.py (2026-12-03): ri_cli vpw2moves's output against the Python reference
(tools\\romimport\\vpw2moves.py), byte for byte: movelib_vpw2.bin, all 98 moves.json / moveset.json, report.txt.

    python vpw2moves_check.py <ri_cli vpw2moves out folder> <vpw2moves.py out folder>

Exit 1 when any file differs or is in one folder only."""
from wtmoves_check import main

if __name__ == "__main__":
    main()
