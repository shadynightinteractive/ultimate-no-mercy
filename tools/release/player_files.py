#!/usr/bin/env python3
"""player_files.py (packstamp 2026-11-27): the paths in the game's folder that are the PLAYER'S -- never in a release package.

(2026-11-27) The requirement: a new release can be unzipped over an install without touching the player's
customizations or settings. A player updates by unzipping the new release over the old folder, replacing every file the
zip has: a file the player may change must therefore not be in the zip. The game's own defaults of the ones a player edits
(select_pages.json, data\\aliases.json, data\\builtin_roster.json, the shipped stories) ship in defaults\\ at the same paths
instead, and the game makes the editable copy from them (exe src/main/arcade_defaults.cpp).

  python tools/release/player_files.py <package folder>     lists every package file at a player's path; exit 1 if any

tools/release/make_package.ps1 runs it on every package (with or without the audit), and release_audit.py --package refuses
such a file too (rule 'player file').
"""
import os, re, sys

# a path in the game's folder, '/' between folders: '*' stays inside one folder, '**' takes any number of them
PLAYER = [
    ('select_pages.json', "the Superstar Select's pages (the game makes it from defaults/select_pages.json)"),
    ('menus/**', "the menu system's pages (menus/menus.json: made from defaults/menus/menus.json)"),
    ('data/**', 'the roster editor\'s rule data (data/aliases.json, data/builtin_roster.json: made from defaults/data)'),
    ('stories/**', 'the stories (the shipped ones made from defaults/stories; the player adds his own)'),
    ('*.json', "the port's settings (graphics.json, controls.json, controls_n64.json, general.json, sound.json, mods.json ...)"),
    ('controller_map.txt', 'the controller set-up'),
    ('mod_config/**', "the mod's settings (F2)"),
    ('saves/**', 'the saves'),
    ('content/**', "the packs made from the player's ROMs, and the game's records of them"),
    ('commentary/**', "the commentary pack made from the player's disc"),
    ('roms/**', "the player's ROMs"),
    ('wrestlers/**', "the player's wrestler folders (families.json, rivals.json among them)"),
    ('arenas/**', "the player's arena folders"),
    ('texturepacks/**', "the player's texture packs"),
]
# ... except these, the game's own (the folders' READMEs and the templates to copy, which the game never reads)
GAME_OWNED = ['wrestlers/README.txt', 'wrestlers/_example/**', 'arenas/README.txt', 'arenas/_example/**',
              'texturepacks/README.txt', 'roms/README.txt', 'stories/README.md']


def _rx(pat):
    out = ''
    i = 0
    while i < len(pat):
        if pat.startswith('**', i): out += '.*'; i += 2
        elif pat[i] == '*': out += '[^/]*'; i += 1
        else: out += re.escape(pat[i]); i += 1
    return re.compile(out + r'\Z', re.IGNORECASE)


_PLAYER = [(_rx(p), why) for p, why in PLAYER]
_OWNED = [_rx(p) for p in GAME_OWNED]


def player_file(path):
    """why the package path (relative, '/' or '\\') is a player's file, or None"""
    p = path.replace('\\', '/').lstrip('/')
    if any(r.match(p) for r in _OWNED): return None
    for r, why in _PLAYER:
        if r.match(p): return why
    return None


def main():
    if len(sys.argv) != 2 or not os.path.isdir(sys.argv[1]):
        raise SystemExit('usage: player_files.py <package folder>')
    root = os.path.abspath(sys.argv[1])
    bad = []
    for dp, dn, fn in os.walk(root):
        for n in fn:
            rel = os.path.relpath(os.path.join(dp, n), root).replace(os.sep, '/')
            why = player_file(rel)
            if why: bad.append('%s: %s' % (rel, why))
    for b in bad: print('PLAYER FILE  ' + b)
    print('player files: %d in the package%s' % (len(bad), '' if not bad else ' -- an unzip over a player\'s folder would write over them'))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
