"""gen_menus_e.py (menus phase 1, 2026-11-29): writes the menus_e_* scenarios -- every row of the menu system's pages, each
press that confirms a row (A, R, L, Start), Regular and Arcade; the 0.87.0 repro presses among them (now expected fixed).
Run it from this folder: python gen_menus_e.py. The drivers are the mod's (logic.c qa_m7_walk / qa_m7_key / qa_m7_row,
qa_sv_menu, qa_reg 16384); the checks read the menu system's own words (exe native_menus.cpp: mn_tables, mn_state, mn_drawn,
mn_wrong, nat_menus) and what the MATCH page gave (mt_conf: set-up bits | screen << 16 | Survivor Series asked << 24 |
Lumberjack << 25 | the cursor's row << 28; m7_walk bit 24: the page still up 2 s after the press)."""
import json

KEYS = ['A', 'R', 'L', 'Start']
SCREEN_AFTER = {'A': '== 6', 'R': '== 6', 'L': 'in (12, 21)', 'Start': '!= 7'}
SHOT = "($c.mode -eq 0 -and $c.screen -in 2,6,7,21) -or ($c.mode -eq -2 -and $c.match_frames -ne 65535)"
WRESTLERS = ["STEVE AUSTIN", "THE ROCK", "TRIPLE H", "UNDERTAKER"]


def common(arcade, reached=0x77):
    return [
        {"name": "menus: the stock menu tables as the ROM has them, every time they were compared (kinds, row lists, picture labels, Multi Play's and MATCH's definitions, their page table entries)",
         "when": "any", "check": "(mn_tables >> 31) == 1 and (mn_tables & 0xFFFF) == 0"},
        {"name": "menus: no row drawn on a page it is not on (ours on a page of ours; a label of ours on a stock page)",
         "when": "end", "check": "mn_wrong == 0"},
        {"name": "menus: the menu system's data and the mod's block there" + ("" if arcade else ", Multi Play's rows of ours built"),
         "when": "any", "check": "((mn_state >> 25) & 3) == 3" + ("" if arcade else " and ((mn_state >> 27) & 1) == 1")},
        {"name": "menus: picture rows of ours drawn by the native drawer", "when": "any", "check": "mn_drawn > 0"},
        {"name": "menus: the overrides reached (build rows, init page, match type, confirm, cursor, draw row)",
         "when": "any", "check": "(nat_menus & 0x%X) == 0x%X and nat_calls > 0" % (reached, reached)},
    ]


def scenario(name, about, options, expect, arcade, seconds=300, reached=0x77):
    s = {"about": about, "match": "arcade", "wrestlers": WRESTLERS, "matches": 0, "seconds": seconds, "speed": 6, "shots": 6.0,
         "options": options, "shot_when": SHOT, "expect": common(arcade, reached) + expect}
    with open(name + '.json', 'w', newline='\n', encoding='utf8') as f:
        json.dump(s, f, indent=2)
        f.write('\n')


def typed(bits, flag_bit, row, key, mode_name):
    return [{"name": "%s on the row (%d) confirmed it as %s: set-up bits 0x%X, the %s asked for, the next screen %s" % (key, row, mode_name, bits, mode_name, SCREEN_AFTER[key]),
             "when": "any", "check": "(mt_conf & 0xFFFF) == 0x%X and ((mt_conf >> %d) & 1) == 1 and ((mt_conf >> 28) & 0xF) == %d and ((mt_conf >> 16) & 0xFF) %s" % (bits, flag_bit, row, SCREEN_AFTER[key])}]


# ---- Regular: the Survivor Series page (Multi Play > Survivor Series): Tag Match, Teams, Team 1, Team 2 --------------------
for row in range(4):
    for k, key in enumerate(KEYS):
        opt = {"game_mode": "Regular", "settings_version": 5, "qa_modes": 1, "qa_reg": 13, "qa_sv_menu": 1, "qa_sv_size": 5,
               "qa_m7_walk": 1, "qa_m7_key": k, "qa_m7_row": row}
        exp = [{"name": "the walk: DOWN from Tag Match landed on Teams, Teams 5 on 5 by RIGHT, the press made on row %d" % row,
                "when": "any", "check": "((m7_walk >> 4) & 0xF) == 1 and ((m7_walk >> 8) & 0xF) == %d and ((mn_state >> 8) & 0xF) >= 5" % row}]
        if row == 0:
            exp += typed(0x2, 24, 0, key, 'Survivor Series')
            if key == 'A':
                exp.append({"name": "the Survivor Series that followed started", "when": "any", "check": "mode == -2 and match_frames != 0xFFFF and match_frames > 30"})
        else:
            exp.append({"name": "%s on a setting row (%d) confirmed nothing: the page still up 2 s later" % (key, row), "when": "any", "check": "((m7_walk >> 24) & 1) == 1"})
            if key in ('A', 'Start'):
                chk = {1: "((mn_state >> 8) & 0xF) == 6", 2: "((mn_state >> 12) & 1) == 1", 3: "((mn_state >> 13) & 1) == 1"}[row]
                exp.append({"name": "%s gave the setting its next value (%s)" % (key, {1: 'Teams 6 on 6', 2: 'Team 1 Select', 3: 'Team 2 Select'}[row]), "when": "any", "check": chk})
            exp += [{"name": "then A on Tag Match: the Survivor Series (0x2, asked for, row 0)", "when": "any",
                     "check": "(mt_conf & 0xFFFF) == 0x2 and ((mt_conf >> 24) & 1) == 1 and ((mt_conf >> 28) & 0xF) == 0"}]
        scenario('menus_e_reg_sv_r%d_%s' % (row, key.lower()),
                 "menus phase 1 (e), 2026-11-29: Regular, the Survivor Series MATCH page (the menu system's) worked by presses (qa_m7_walk), %s on row %d. 0.87.0 played a Ladder match from a settings row's L / R (svladder); now a setting row has nothing to confirm and Tag Match is the Survivor Series from every press." % (key, row),
                 opt, exp, False)

# ---- Regular: the Lumberjack Match page: Single, Tag (tornado), Triple Threat, LUMBERJACKS, PICKED -----------------------------
LJ_TYPES = {0: (0x1, 'one on one'), 1: (0x2, 'tornado tag'), 2: (0x4, 'triple threat')}
for row in range(5):
    for k, key in enumerate(KEYS):
        opt = {"game_mode": "Regular", "settings_version": 5, "qa_modes": 1, "qa_reg": 16397, "qa_m7_walk": 1, "qa_m7_key": k, "qa_m7_row": row}
        exp = [{"name": "the press made on row %d" % row, "when": "any", "check": "((m7_walk >> 8) & 0xF) == %d" % row}]
        if row in LJ_TYPES:
            bits, what = LJ_TYPES[row]
            exp += typed(bits, 25, row, key, 'Lumberjack match (%s)' % what)
            if key == 'A' and row == 0:   # (the drivers play a one-on-one through the select; a tag or triple threat's PLAYER row isn't theirs)
                exp.append({"name": "the Lumberjack match that followed started", "when": "any", "check": "mode == -2 and match_frames != 0xFFFF and match_frames > 30"})
        else:
            exp.append({"name": "%s on a setting row (%d) confirmed nothing: the page still up 2 s later" % (key, row), "when": "any", "check": "((m7_walk >> 24) & 1) == 1"})
            if key in ('A', 'Start'):
                chk = {3: "((mn_state >> 16) & 0x3F) == 13", 4: "((mn_state >> 22) & 1) == 1"}[row]
                exp.append({"name": "%s gave the setting its next value (%s)" % (key, {3: 'Lumberjacks 13', 4: 'Picked Select'}[row]), "when": "any", "check": chk})
            exp += [{"name": "then A on Single Match: the Lumberjack match (0x1, asked for, row 0)", "when": "any",
                     "check": "(mt_conf & 0xFFFF) == 0x1 and ((mt_conf >> 25) & 1) == 1 and ((mt_conf >> 28) & 0xF) == 0"}]
        scenario('menus_e_reg_lj_r%d_%s' % (row, key.lower()),
                 "menus phase 1 (e), 2026-11-29: Regular, the Lumberjack MATCH page (the menu system's) worked by presses (qa_m7_walk), %s on row %d." % (key, row),
                 opt, exp, False)

# ---- Arcade: Versus's MATCH page -- the game's rows, then Ladder Match (5), Lumberjack Match (6), Survivor Series (7) -------
for k, key in enumerate(KEYS):
    base = {"game_mode": "Arcade", "free_play": True, "attract_demos": False, "qa_versus": 20, "qa_m7_key": k}
    scenario('menus_e_arc_sv_%s' % key.lower(),
             "menus phase 1 (e), 2026-11-29: Arcade, Versus's MATCH page, %s on the Survivor Series row (row 7). 0.87.0 played Custom Story's label's meaning (0x108) from R (svladder); now every press confirms the Survivor Series (F2's settings), as the game's tag match." % key,
             dict(base, qa_sv_menu=2, qa_sv_p1=1),
             [{"name": "DOWN from Lumberjack Match landed on Survivor Series (row 7)", "when": "any", "check": "((rr_kept_out >> 12) & 0xF) == 7"}] + typed(0x2, 24, 7, key, 'Survivor Series'), True)
    scenario('menus_e_arc_lj_%s' % key.lower(),
             "menus phase 1 (e), 2026-11-29: Arcade, Versus's MATCH page, %s on the Lumberjack Match row (row 6): F2's type (one on one by default)." % key,
             dict(base, qa_reg=16384), typed(0x1, 25, 6, key, 'Lumberjack match (one on one)'), True)
    if key in ('A', 'Start'):
        exp = [{"name": "%s on Ladder Match (row 5) opened Ladder Match's own MATCH page; A on its first row: a Ladder single (0x41), nothing of ours asked for" % key,
                "when": "any", "check": "(mt_conf & 0xFFFF) == 0x41 and ((mt_conf >> 24) & 3) == 0 and ((mt_conf >> 16) & 0xFF) == 6"},
               {"name": "the Ladder match that followed started", "when": "any", "check": "mode == -2 and match_frames != 0xFFFF and match_frames > 30"}]
    else:
        exp = [{"name": "%s on Ladder Match (row 5), a row that opens a page, confirmed nothing: the MATCH page never left" % key,
                "when": "end", "check": "mt_conf == 0 and mode == 0 and screen == 7"}]
    scenario('menus_e_arc_ladder_%s' % key.lower(),
             "menus phase 1 (e), 2026-11-29: Arcade, Versus's MATCH page, %s on the Ladder Match row (row 5, qa_m7_row 3)." % key,
             dict(base, qa_m7_row=3), exp, True, seconds=300 if key in ('A', 'Start') else 200,
             reached=0x77 if key in ('A', 'Start') else 0x75)   # (L / R there: nothing confirmed, so no match type asked)

# ---- the game's own pages, unchanged: a stock tag match (Regular, Exhibition > Tag Match), Arcade's Single Match ------------
scenario('menus_e_reg_stock_tag', "menus phase 1 (e), 2026-11-29: Regular, the game's Exhibition MATCH page, A on Tag Match (row 1): the game's tag match, nothing of ours asked for.",
         {"game_mode": "Regular", "settings_version": 5, "qa_modes": 1, "qa_reg": 13, "qa_m7_row": 1},
         [{"name": "A on Tag Match: the game's tag match (0x2), nothing of ours asked for, PLAYER next", "when": "any",
           "check": "(mt_conf & 0xFFFF) == 0x2 and ((mt_conf >> 24) & 3) == 0 and ((mt_conf >> 16) & 0xFF) == 6"},
          {"name": "the Superstar Select took four picks (a tag match's)", "when": "any", "check": "mode == 0 and screen in (26, 27)"}], False)
# (the drivers' PLAYER row for a tag match is two players' -- the select then waits for player 2, so the match itself is not
#  played here; the set-up bits are the game's tag match's, from the game's own row)
scenario('menus_e_arc_stock_single', "menus phase 1 (e), 2026-11-29: Arcade, Versus's MATCH page, A on the game's Single Match (row 0).",
         {"game_mode": "Arcade", "free_play": True, "attract_demos": False, "qa_versus": 20},
         [{"name": "A on Single Match: the game's single (0x1), nothing of ours asked for", "when": "any",
           "check": "(mt_conf & 0xFFFF) == 0x1 and ((mt_conf >> 24) & 3) == 0 and ((mt_conf >> 28) & 0xF) == 0"},
          {"name": "the match started", "when": "any", "check": "mode == -2 and match_frames != 0xFFFF and match_frames > 30"}], True)

# ---- Survivor Series team sizes set on the page by presses, then A on Tag Match: the match has that many a side ------------
for size in (2, 5, 8):
    scenario('menus_e_reg_sv_size%d' % size,
             "menus phase 1 (e), 2026-11-29: Regular, the Survivor Series page: Teams set to %d on %d by RIGHT / LEFT presses (qa_m7_walk), then A on Tag Match; the match is %d on %d." % (size, size, size, size),
             {"game_mode": "Regular", "settings_version": 5, "qa_modes": 1, "qa_reg": 13, "qa_sv_menu": 1, "qa_sv_size": size,
              "qa_m7_walk": 1, "qa_m7_key": 0, "qa_m7_row": 0},
             [{"name": "Teams %d on %d on the page" % (size, size), "when": "any", "check": "mode == 0 and screen == 7 and ((mn_state >> 8) & 0xF) == %d" % size},
              {"name": "A on Tag Match: the Survivor Series (0x2, asked for)", "when": "any", "check": "(mt_conf & 0xFFFF) == 0x2 and ((mt_conf >> 24) & 1) == 1"},
              {"name": "the match: %d a side" % size, "when": "any", "check": "mode == -2 and match_frames != 0xFFFF and match_frames > 30 and (lj_a >> 24) == %d" % size}],
             False, seconds=420)

# ---- the game's own MATCH page pixel for pixel before and after a page of ours (qa/menus_pixels.py on the two runs) -------
PX_ENV = {"WCW_QA_DRAW_EVERY": "0.0333", "WCW_QA_SHOT_FRAMES": "1", "WCW_QA_SHOT_SCREENS": "7"}
for name, about, opt, exp in [
        ('menus_e_px_before', "the game's Exhibition MATCH page with no page of ours shown before it (Regular, Multi Play > Exhibition), frame by frame",
         {"game_mode": "Regular", "settings_version": 5, "qa_modes": 1, "qa_reg": 13},
         [{"name": "the Exhibition MATCH page up, a stock page", "when": "any", "check": "mode == 0 and screen == 7 and ((mn_state >> 2) & 3) == 0"}]),
        ('menus_e_px_after', "the Lumberjack MATCH page walked, then the game's Exhibition MATCH page (lumberjack_menu_walk's route: B to Multi Play, A on Exhibition), frame by frame",
         {"game_mode": "Regular", "settings_version": 5, "qa_modes": 1, "qa_reg": 16397, "qa_lj_menu": 16},
         [{"name": "the Lumberjack MATCH page up (a page of ours)", "when": "any", "check": "mode == 0 and screen == 7 and ((mn_state >> 2) & 3) == 2"},
          {"name": "the Exhibition MATCH page up after it, a stock page", "when": "any", "check": "mode == 0 and screen == 7 and ((mn_state >> 2) & 3) == 0 and (mn_state & 3) == 0 and mn_drawn > 0"}])]:
    s = {"about": "menus phase 1 (e), 2026-11-29: " + about + " (qa/menus_pixels.py compares the two runs' shots; run with -DrawShots -Lockstep).",
         "match": "arcade", "wrestlers": WRESTLERS, "matches": 0, "seconds": 400 if name.endswith("after") else 220, "speed": 2, "shots": 6.0, "options": opt,
         "env": PX_ENV, "expect": common(False) + exp}
    with open(name + '.json', 'w', newline='\n', encoding='utf8') as f:
        json.dump(s, f, indent=2)
        f.write('\n')
print('written')
