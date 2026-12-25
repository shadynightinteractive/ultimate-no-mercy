#!/usr/bin/env python3
"""menus_pixels.py (menus phase 1, 2026-11-29): the game's own match-selection pages compared pixel for pixel, before and
after a page of the menu system's was up (docs/MENUS.md 3.3).

    python qa/menus_pixels.py <run folder> [<run folder> ...]

Each run is a qa.ps1 run with frame-by-frame shots of the menu screens only (-DrawShots, the scenario's env
WCW_QA_DRAW_EVERY 0.0333, WCW_QA_SHOT_FRAMES 1, WCW_QA_SHOT_SCREENS "7,2": shots\\<game seconds>s.bmp). Each shot is put
with the state row of its picture (state.csv "swaps" = game seconds x 30): its screen, and the menu system's page then
(mn_state bits 2-3: 0 a stock page, else a page of ours) and cursor. The shots are cut into visits (a run of shots on one
screen and page); the visits of a stock page (screen 7 with no page of ours up; Multi Play, screen 2) after the first visit
of a page of ours are "after", those before it "before" (in any of the runs given: a run that never shows a page of ours
is all "before"). The menus move by themselves (the cursor row's pulsing frame, the labels' wobble), so a picture of the
same page is the same only at the same step of those: each "after" shot is compared with every "before" shot of the same
screen and cursor row, and the fewest pixels different is kept. A page that is the same after has a shot of the same step
before (the before visits are long enough to show every step), so its least is 0.
Prints, per screen and cursor row: the after shots, how many found a before shot with 0 pixels different, and the worst
least difference. Exit 0 when every after shot found one; 1 otherwise; 2 when there was nothing to compare.
"""
import csv, os, sys


def bmp_pixels(path):
    """(width, height, [one bytes object a line, RGB]) of a shot: the BMP the game kept, or the PNG qa.ps1's report made of it."""
    from PIL import Image
    im = Image.open(path).convert('RGB')
    w, h = im.size
    b = im.tobytes()
    return w, h, [b[y * w * 3:(y + 1) * w * 3] for y in range(h)]


def differing(a, b):
    if a[0] != b[0] or a[1] != b[1]:
        return a[0] * a[1]
    n = 0
    for la, lb in zip(a[2], b[2]):
        if la == lb:
            continue
        for i in range(0, len(la), 3):
            if la[i:i + 3] != lb[i:i + 3]:
                n += 1
    return n


def shots_of(run):
    rows = []
    with open(os.path.join(run, 'state.csv'), newline='') as f:
        r = csv.reader(f)
        head = next(r)
        col = {k: i for i, k in enumerate(head)}
        for v in r:
            try:
                st = v[col['mn_state']]
                rows.append((int(v[col['swaps']]), int(v[col['mode']]), int(v[col['screen']]), int(st, 16) if st.startswith('0x') else int(st)))
            except (ValueError, IndexError, KeyError):
                continue
    rows.sort()
    out = []
    folder = os.path.join(run, 'shots')
    for name in sorted(os.listdir(folder)) if os.path.isdir(folder) else []:
        if not (name.endswith('s.bmp') or name.endswith('s.png')) or '_' in name:
            continue
        try:
            swaps = round(float(name[:-5]) * 30)
        except ValueError:
            continue
        st = None
        for row in rows:   # (the newest row at or before the picture)
            if row[0] <= swaps:
                st = row
            else:
                break
        if st and st[1] == 0:
            out.append((swaps, st[2], (st[3] >> 2) & 3, (st[3] >> 28) & 0xF, os.path.join(folder, name)))
    return out


def main(runs):
    before, after = {}, {}
    for run in runs:
        seen_ours = False
        for swaps, screen, page, cursor, path in shots_of(run):
            if screen == 7 and page:
                seen_ours = True
                continue
            # (the MATCH page settled on a row: its state row says screen 7 with a cursor -- a frame of the page coming or going,
            #  its state row still the screen before, or no cursor yet, is not the page)
            if screen != 7 or cursor == 0xF:
                continue
            key = (screen, cursor)
            (after if seen_ours else before).setdefault(key, []).append(path)
    if not after:
        print('nothing to compare: no stock page shown after a page of ours')
        return 2
    bad = 0
    cache = {}
    def px(p):
        if p not in cache:
            cache[p] = bmp_pixels(p)
        return cache[p]
    for key in sorted(after):
        screen, cursor = key
        refs = before.get(key, [])
        exact, worst = 0, 0
        ref_hashes = {hash(b''.join(px(q)[2])) for q in refs}
        for p in after[key]:
            # (the same picture: found by its hash; otherwise the fewest pixels different from any before shot)
            least = 0 if hash(b''.join(px(p)[2])) in ref_hashes else min((differing(px(p), px(q)) for q in refs), default=None)
            if least == 0:
                exact += 1
            worst = max(worst, least if least is not None else 10 ** 9)
        what = 'the MATCH page (screen 7), cursor row %d' % cursor
        print('%s: %d shots after a page of ours, %d before; %d of them the same as a before shot pixel for pixel; the worst least difference %s pixels'
              % (what, len(after[key]), len(refs), exact, worst if refs else 'n/a (no before shot)'))
        if exact != len(after[key]):
            bad += 1
    print('RESULT: %s' % ('PASS' if not bad else 'FAIL'))
    return 0 if not bad else 1


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
