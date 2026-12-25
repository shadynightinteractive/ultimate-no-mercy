"""CLI/GUI entrypoint: python -m mod_importer [--game-dir ...] [--auto|--select|--check-new]."""
from .importer import main

if __name__ == "__main__":
    raise SystemExit(main())
