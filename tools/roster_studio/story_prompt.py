#!/usr/bin/env python3
"""story_prompt.py -- Standalone installed-content scanner and AI Story Prompt generator.

Scans the installed Ultimate No Mercy game directory (wrestlers, attires 1-4, roster groups,
source games/packs/mods, installed arenas + Titantron cinematic capability, and supported
match modes) and builds a self-contained, copyable/exportable AI Story Authoring Prompt
derived directly from the runtime's actual JSON schema and constraints.

Python 3 standard library only.
"""
import json
import os

try:
    from . import caw_schema as S
    from . import validators as V
except ImportError:
    import caw_schema as S
    import validators as V


def _arena_has_titantron(arena_key, folder_name="", arena_json=None):
    """Estimate whether an arena has a usable Titantron screen; arenas without one fall back to Stage Callouts."""
    if isinstance(arena_json, dict) and arena_json.get("no_stage") is True:
        return False
    low = (arena_key + " " + folder_name).lower()
    if any(tok in low for tok in S.NO_TITANTRON_ARENA_TOKENS):
        return False
    return True


def _wrestler_attires(entry):
    """Return the 4 attire slots for a wrestler with human-readable labels when per_variant/per_costume names exist."""
    j = entry.get("json") if isinstance(entry.get("json"), dict) else {}
    base_name = j.get("name") if isinstance(j.get("name"), str) and j.get("name") else (entry.get("sid") or entry.get("folder") or "").replace("_", " ").upper()
    per = j.get("per_variant") if isinstance(j.get("per_variant"), list) else (
        j.get("per_costume") if isinstance(j.get("per_costume"), list) else []
    )
    attires = []
    for idx in range(4):
        label = "Attire %d" % (idx + 1)
        if idx < len(per) and isinstance(per[idx], dict):
            pn = per[idx].get("name")
            if isinstance(pn, str) and pn.strip():
                label = pn.strip()
        attires.append({"attire": idx + 1, "costume": idx, "label": label, "ref": "%s#%d" % (entry["sid"], idx + 1)})
    return base_name, attires


def scan_story_catalog(game_dir):
    """Scan all installed wrestlers, attires, groups, source games/mods, arenas, and match modes."""
    P = V.GamePaths(game_dir)
    r = V.Roster(game_dir)
    groups_data, _ = V.read_json(P.groups) if os.path.isfile(P.groups) else (None, None)
    if not isinstance(groups_data, dict):
        groups_data, _ = V.read_json(os.path.join(V.DATA, "roster_groups.json"))
    group_map = {}
    if isinstance(groups_data, dict):
        for g, members in groups_data.items():
            if isinstance(members, list):
                group_map[g] = [m for m in members if isinstance(m, str)]

    wrestlers = []
    seen_sids = set()
    sources_set = set()
    collections_set = set()
    promotions_set = set()

    for e in r.entries:
        if not e.get("number") or not e.get("sid"):
            continue
        sid = e["sid"]
        if sid in seen_sids:
            continue
        seen_sids.add(sid)
        j = e.get("json") if isinstance(e.get("json"), dict) else {}
        src = j.get("source") if isinstance(j.get("source"), dict) else {}
        source_game = src.get("game") if isinstance(src.get("game"), str) and src.get("game") else (
            "WWF No Mercy" if e.get("status") == "stock" else (e.get("collection") or "Custom Folder")
        )
        collection = e.get("collection") or "Main Roster"
        promotion = e.get("promotion") or "Other"
        name, attires = _wrestler_attires(e)
        w_groups = sorted(g for g, members in group_map.items() if sid in members)
        src_group = src.get("group") if isinstance(src.get("group"), str) else ""
        nick = j.get("nick") if isinstance(j.get("nick"), str) else ""
        sources_set.add(source_game)
        collections_set.add(collection)
        promotions_set.add(promotion)
        wrestlers.append({
            "sid": sid,
            "name": name,
            "short_name": j.get("short_name") if isinstance(j.get("short_name"), str) else "",
            "nick": nick,
            "source_group": src_group,
            "game_number": "0x%04X" % e["number"],
            "source_game": source_game,
            "collection": collection,
            "promotion": promotion,
            "status": e.get("status", "custom"),
            "groups": w_groups,
            "attires": attires,
        })

    # Include built-ins from _roster.json that may not have a wrestlers/ folder on disk.
    for num, sid in sorted(r.builtin_sid.items()):
        if sid in seen_sids:
            continue
        seen_sids.add(sid)
        name = sid.replace("_", " ").upper()
        w_groups = sorted(g for g, members in group_map.items() if sid in members)
        sources_set.add("WWF No Mercy")
        wrestlers.append({
            "sid": sid,
            "name": name,
            "short_name": "",
            "game_number": "0x%04X" % num,
            "source_game": "WWF No Mercy",
            "collection": "Stock Built-In",
            "promotion": "WWF",
            "status": "stock",
            "groups": w_groups,
            "attires": [{"attire": i + 1, "costume": i, "label": "Attire %d" % (i + 1), "ref": "%s#%d" % (sid, i + 1)} for i in range(4)],
        })

    wrestlers.sort(key=lambda w: (w["source_game"].lower(), w["name"].lower(), w["sid"]))

    # Scan ALL installed arenas dynamically (stock 10 + installed Revenge/WM2000 + WWE '13 + WWE '12 + Classic AKI + custom folders).
    arenas, _, _ = V.installed_arenas_catalog(game_dir, roster=r)
    arenas.sort(key=lambda a: (a["group"].lower(), a["name"].lower(), a["sid"]))

    arena_groups = sorted({a["group"] for a in arenas})
    match_modes = []
    for mt in S.STORY_MATCH_TYPES_AUTHOR:
        meta = dict(S.STORY_MATCH_META[mt])
        meta["id"] = mt
        meta["rules"] = S.STORY_MATCH_RULES.get(mt, ["normal"])
        match_modes.append(meta)

    return {
        "wrestlers": wrestlers,
        "groups": sorted(group_map.keys()),
        "group_members": group_map,
        "sources": sorted(sources_set),
        "collections": sorted(collections_set),
        "promotions": sorted(promotions_set),
        "arenas": arenas,
        "arena_groups": arena_groups,
        "match_modes": match_modes,
        "belts": sorted(S.STORY_BELTS),
        "places": S.STORY_PLACES,
        "anims": S.STORY_ANIMS,
        "locations": S.STORY_LOCATIONS,
        "runin_times": S.STORY_RUNIN_TIMES,
        "show_themes": S.STORY_SHOW_THEMES,
        "counts": {
            "wrestlers": len(wrestlers),
            "attires": len(wrestlers) * 4,
            "groups": len(group_map),
            "sources": len(sources_set),
            "arenas": len(arenas),
            "match_modes": len(match_modes),
        },
    }


def _apply_filters(catalog, filters):
    """Filter scanned catalog according to user selections. Default (empty/include_all) returns all content."""
    f = filters if isinstance(filters, dict) else {}
    include_all = f.get("include_all", True)

    wrestlers = list(catalog["wrestlers"])
    arenas = list(catalog["arenas"])
    match_modes = list(catalog["match_modes"])
    attire_filter = f.get("wrestler_attires") if isinstance(f.get("wrestler_attires"), dict) else {}

    if not include_all:
        f_sources = set(f.get("sources") or [])
        f_groups = set(f.get("groups") or [])
        f_collections = set(f.get("collections") or [])
        f_wids = set(f.get("wrestler_ids") or [])
        if f_sources or f_groups or f_collections or f_wids:
            kept = []
            for w in wrestlers:
                hit = False
                if f_wids and w["sid"] in f_wids:
                    hit = True
                if f_sources and w["source_game"] in f_sources:
                    hit = True
                if f_collections and w["collection"] in f_collections:
                    hit = True
                if f_groups and any(g in f_groups for g in w["groups"]):
                    hit = True
                if hit:
                    kept.append(w)
            wrestlers = kept

        f_agroups = set(f.get("arena_groups") or [])
        f_anames = {a.lower() for a in (f.get("arena_names") or []) if isinstance(a, str)}
        if f_agroups or f_anames:
            arenas = [a for a in arenas if (a["group"] in f_agroups) or (a["key"].lower() in f_anames) or (a["sid"].lower() in f_anames)]

        f_mtypes = set(f.get("match_types") or [])
        if f_mtypes:
            match_modes = [m for m in match_modes if m["id"] in f_mtypes]

    # Apply per-wrestler attire restrictions if explicitly provided.
    if attire_filter:
        out_w = []
        for w in wrestlers:
            allowed = attire_filter.get(w["sid"])
            if isinstance(allowed, list) and allowed:
                aset = {int(x) for x in allowed if isinstance(x, int) or (isinstance(x, str) and x.isdigit())}
                w2 = dict(w)
                w2["attires"] = [a for a in w["attires"] if a["attire"] in aset] or w["attires"]
                out_w.append(w2)
            else:
                out_w.append(w)
        wrestlers = out_w

    return wrestlers, arenas, match_modes


def generate_story_prompt(game_dir, filters=None):
    """Build the complete AI Custom Story Prompt derived from the live catalog & runtime schema."""
    cat = scan_story_catalog(game_dir)
    wrestlers, arenas, match_modes = _apply_filters(cat, filters)

    lines = []
    lines.append("# Ultimate No Mercy -- Custom Story Authoring Prompt")
    lines.append("")
    lines.append("## 1. How You Must Work With Me (Read First)")
    lines.append("You are an expert custom story author and JSON generator for **Ultimate No Mercy**.")
    lines.append("Follow this workflow strictly:")
    lines.append("1. **First**, confirm concisely that you understand the Ultimate No Mercy Custom Story JSON format, constraints, and the installed catalog below.")
    lines.append("2. **Second**, ask me what story I want to create (protagonist or open player pick, rivals, championship, tone, match types, twists, and branch ideas) and collaborate with me to plan it.")
    lines.append("3. **Only when I ask you to generate the story**, output ONE complete, valid, drop-in JSON file (no comments, no trailing commas, no `NaN`/`Infinity`, valid UTF-8) ready to drop directly into the game's `stories/` folder (e.g. `stories/my_story.json`) or import into the Custom Story Creator GUI.")
    lines.append("4. Use ONLY wrestler IDs, attire numbers, arenas, match types, rules, places, and animations listed in this prompt. Never invent fields, animations, or match types outside the schema.")
    lines.append("")
    lines.append("## 2. Story JSON Structure & Runtime Rules")
    lines.append("Top-level JSON object keys:")
    lines.append("- `title` (string): Full story title.")
    lines.append("- `menu` (string, **max 24 characters**): Short title shown in the in-game Custom Story menu.")
    lines.append("- `championship` (string): One of " + ", ".join("`%s`" % b for b in cat["belts"]) + ".")
    lines.append("- `cast` (object, optional): Named story roles mapped to a wrestler reference OR a fallback list of up to 8 wrestler references (the first one who is not the player). Built-in roles always available: `player`, `partner`, `champion`, `champion2`.")
    lines.append("- `vars` (object, optional): Story integer variables (`{\"heat\": 0, \"betrayed\": 0}`).")
    lines.append("- `start` (string, optional): Starting node key inside `nodes` (defaults to the first node).")
    lines.append("- `nodes` (object, **required**, min 1 node): Ordered map of `node_id -> node_object`.")
    lines.append("")
    lines.append("### Wrestler, Exact Variant & Individual Attire Format (STRICT — QA-22)")
    lines.append("**CRITICAL RULE:** Every selectable wrestler variant/persona has its own unique canonical string ID (`sid`) and 4 attire slots (`1` to `4`).")
    lines.append("- **USE ONLY EXACT `sid`s LISTED IN SECTION 5 BELOW.** Never invent, shorten, or guess an ID (e.g. do NOT write `\"hulk_hogan\"` if the scanned catalog lists `\"ch64_public_v2_hulk_hogan_0001\"`, `\"hulk_hogan_wt\"`, and `\"hollywood_hogan\"`).")
    lines.append("- **ALWAYS DISAMBIGUATE PERSONAS & VARIANTS:** Distinct personas/eras of the same real-life Superstar are separate `sid`s (e.g., Red-and-Yellow Hulk Hogan vs. nWo Hollywood Hogan, Ministry Undertaker vs. American Badass Undertaker). Match the exact `sid` AND attire slot (`1..4`) to the story's era/gimmick. If multiple variants match a requested Superstar without a specified era, **ask for clarification before writing the JSON**.")
    lines.append("- Reference a wrestler in `cast`, `match.slots`, `match.teams`, `match.runins`, or `scene` using ANY of:")
    lines.append("  - Exact string ID (Attire 1 default): `\"the_rock\"` or role name `\"player\"`, `\"rival\"`.")
    lines.append("  - Explicit variant + attire object (1..4): `{\"id\": \"the_rock\", \"attire\": 2}` (or 0-based `\"costume\": 1`).")
    lines.append("  - Match slot / scene cast object with explicit attire: `{\"who\": \"the_rock\", \"attire\": 2, \"control\": \"cpu\"}` (`control`: `\"player\"`, `\"p1\"`..`\"p4\"`, or `\"cpu\"`).")
    lines.append("  - Compact attire shorthand (works on IDs AND roles!): `\"the_rock#2\"` or `\"rival#4\"` (attire 1..4).")
    lines.append("  - Candidate fallback list (up to 5 in a match slot; attires preserved!): `[\"hollywood_hogan#1\", \"randy_savage#2\"]`.")
    lines.append("")
    lines.append("### Node Object (`nodes.<node_id>`)")
    lines.append("- `chapter` (string): Chapter heading on the Story Chart.")
    lines.append("- `requirement` (string, max 3 lines, 48 chars/line): Pre-match objective shown on the card (supports `{player}`, `{rival}`, `{the_rock}` — if `{...}` tokens are used, the node MUST also include non-empty `pages` or a `scene`).")
    lines.append("- `retries` (integer 0..15): Allowed retries on a `gameover` branch.")
    lines.append("- `show_opening` (boolean OR object, optional): Plays an authentic broadcast show-opening sequence with pyro & camera dive.")
    lines.append("  - Object form: `{\"when\": \"scene\"|\"match\", \"show_name\": \"RAW IS WAR\", \"subtitle\": \"WEEK 1\", \"theme\": \"raw\"|\"heat\"|\"rumble\"|\"nitro\"|\"ppv\", \"ppv\": false}`.")
    lines.append("  - `when: \"scene\"` plays before the node's pre-match 3D scene; `when: \"match\"` plays before match entrances. Never triggers on backstage matches.")
    lines.append("  - **Broadcast Theme Independence:** `show_opening.theme` and `show_opening.show_name` control broadcast music/graphics ONLY — they do **NOT** set or override the physical arena. Always set `match.arena` explicitly to the canonical arena ID you want (e.g. `\"monday_nitro\"` for WCW Monday Nitro, NOT `\"raw_is_war\"`).")
    lines.append("- `pages` (array of strings, optional): Narration pages (max 7 lines per page, 48 chars/line).")
    lines.append("- `scene` (array of steps, optional): Pre-match 3D cutscene (see Section 4).")
    lines.append("- `match` (object, **required**): Match configuration (see Section 3).")
    lines.append("- `branches` (array of branch objects): Evaluated in order; the first matching branch wins. Always include a fallback branch (omit `if`) or ensure every branch leads to a valid node, `\"end\"`, or `\"gameover\"` so the story always has a completion path.")
    lines.append("  - Branch keys: `if` (condition string), `set` (`{\"heat\": \"+1\", \"rival\": \"kane\"}`), `pages`, `scene` (post-match 3D scene), `next` (target node ID, `\"end\"`, or `\"gameover\"`).")
    lines.append("  - **Do NOT add `money` rewards** — story progression does not use monetary payouts.")
    lines.append("")
    lines.append("## 3. Supported Match Modes, >4 Wrestlers & Compatibility Rules")
    lines.append("| Match `type` | Description | Slots / Teams | Valid `rules` | Run-Ins | Backstage |")
    lines.append("|---|---|---|---|---|---|")
    for m in match_modes:
        slots_desc = "%d exact" % m["min_slots"] if m.get("fixed") else "%d-%d" % (m["min_slots"], m["max_slots"])
        if m.get("teams"):
            slots_desc += " or teams " + "/".join("v".join(str(x) for x in sh) for sh in m["teams"])
        ri = "Up to %d" % m["runins"] if m.get("runins") else "No"
        bs = "Yes" if m.get("backstage") else "Ring only"
        lines.append("| `%s` | %s | %s | %s | %s | %s |" % (
            m["id"], m["label"], slots_desc, ", ".join("`%s`" % x for x in m["rules"]), ri, bs
        ))
    lines.append("")
    lines.append("### Match Object Special Fields & Hard Constraints")
    lines.append("- **`arena` (string, required for custom venues):** Set `match.arena` to any canonical arena ID from Section 5 (stock, imported Revenge/WM2000, WWE '13, WWE '12, Classic AKI, or custom folder arena). This physical arena is used consistently across the node's broadcast opening, pre-match 3D cutscene, Titantron/stage callouts, entrances, match, and post-match 3D cutscene. Unknown arena IDs are rejected with an error.")
    lines.append("- Use EITHER `slots` OR `teams` on a match, **never both**.")
    lines.append("- **Wide Team / Survivor Series (`3v3`, `6man`, `4v4`, `8man`, `survivor_3v3`, `survivor_4v4`, `survivor_5v5`):** Prefer `teams: [[A1, A2, A3], [B1, B2, B3]]`. Optional `\"elimination\": true|false` overrides elimination rules.")
    lines.append("- **Royal Rumble / Battle Royal (`rumble`, `battle_royal`):**")
    lines.append("  - `slots`: 2 to 30 ordered entrants (remaining slots up to `entrants` auto-fill cleanly without duplicates).")
    lines.append("  - `rumble_order`: `\"fixed\"` (exact `slots` order) or `\"random\"` (shuffled).")
    lines.append("  - `player_entry`: integer `1..entrants` placing `player` at that exact entry number (e.g. `1`, `3`, `15`, or `30`).")
    lines.append("  - `entrants`: integer `4..30` total competitors; `in_ring`: integer `4..min(entrants,30)` max simultaneous wrestlers in the ring; `interval`: `5..120` seconds.")
    lines.append("- **Lumberjack (`lumberjack`):** `slots[0..1]` are the 2 ring competitors; `slots[2..]` are authored outside lumberjacks; `lumberjacks`: integer `2..28` total outside lumberjacks.")
    lines.append("- **Multi-Man Free-For-All (`multiman`):** `slots` with 5 to 32 wrestlers all active simultaneously.")
    lines.append("- **Run-Ins (`runins`):** ONLY supported on `single` (max 2: one `\"helps\": \"player\"`, one `\"helps\": \"opponents\"`) and `handicap` (max 1, must be `\"helps\": \"opponents\"`). Valid `at` times: " + ", ".join(cat["runin_times"]) + ".")
    lines.append("- **Backstage (`location`):** `\"ring\"` (default), `\"pool hall\"`, `\"parking lot\"`, or `\"boiler room\"`. Backstage locations are ONLY valid for `single`, `tag`, `triple`, `handicap`, `fourway`.")
    lines.append("- **Match Script Triggers (`script`, up to 16):** `[{\"when\": \"time 1:30\" | \"health rival < 30%\" | \"rival outside\" | \"player in a hold\" | \"finisher by player\", \"do\": \"end\"|\"runin\"|\"no dq\"|\"no countout\", ...}]`.")
    lines.append("- **Branch Conditions (`if`):** Combine `win`, `lose`, `notlose`, `win by pinfall|submission|tko|dq|countout|ladder|escape`, `lose by ...`, `choice N`, `chance N%`, `<var> ==|!=|<|<=|>|>= <int>`, `<role> is <wrestler_id>`, `<role> in <group>` with `and`, `or`, `not`, `( )`.")
    lines.append("")
    lines.append("## 4. 3D Cutscenes, Backstage, Stage & Titantron Callouts")
    lines.append("A `scene` is a list of steps. Every scene supports up to **8 visible 3D Superstars on screen at once** per `place` (and up to **32 unique Superstars** across multi-room cuts in the same scene).")
    lines.append("- Set location & cast: `{\"place\": \"ring\"|\"stage\"|\"hall\"|\"locker room\"|\"boiler room\"|\"pool hall\"|\"parking lot\", \"cast\": [{\"who\": \"player\", \"at\": 1, \"do\": \"stand\"}, ...], \"camera\": \"wide\"|\"two\"|\"close\"|\"auto\"}`")
    lines.append("- Dialogue: `{\"who\": \"player\", \"say\": \"Line 1\\nLine 2\", \"do\": \"mic\"}` (max 3 lines, 48 chars/line per bubble).")
    lines.append("- **Titantron OR Stage Callout (`tron`):** Used inside `place: \"ring\"` or `place: \"stage\"`.")
    lines.append("  - `{\"tron\": \"rival\", \"tron_mode\": \"live\", \"say\": \"You're mine!\"}` -> Live 3D backstage camera on the arena Titantron (**automatically falls back to physical Stage Callout on arenas without a Titantron!**).")
    lines.append("  - `{\"tron\": \"rival\", \"tron_mode\": \"stage\", \"say\": \"I'm right here on the stage!\"}` -> Forces a physical Stage Callout.")
    lines.append("  - `{\"tron\": \"rival\", \"tron_mode\": \"video\", \"say\": \"...\"}` -> Plays the wrestler's entrance video on the Titantron.")
    lines.append("  - `tron` can also be a list of multiple speakers: `[{\"who\": \"rival\", \"do\": \"mic\"}, {\"who\": \"partner\", \"do\": \"stand\"}]` (up to 8 combined actors on screen + tron).")
    lines.append("- Commentary (ONLY in `place: \"ring\"`): `{\"commentary\": \"jr\"|\"king\", \"say\": \"Bah gawd!\"}`.")
    lines.append("- Interactive choice: `{\"who\": \"rival\", \"ask\": \"Accept my challenge?\", \"options\": [\"You're on!\", \"Not tonight.\"], \"store\": \"accepted\"}` (2-4 single-line options, max 28 chars each).")
    lines.append("- Branching inside scene: `{\"if\": \"choice 1\", \"then\": [...], \"else\": [...]}` and variable/role updates `{\"set\": {\"heat\": \"+1\"}}`.")
    lines.append("- Animations (`do`): " + ", ".join("`%s`" % a for a in cat["anims"]) + " (`entrance`/`tag entrance` ONLY on `place: \"stage\"`).")
    lines.append("")
    lines.append("## 5. Installed Content Catalog (Scanned From This Game Installation)")
    lines.append("### Available Arenas (%d) — Use the canonical `id` in `match.arena`" % len(arenas))
    by_ag = {}
    for a in arenas:
        by_ag.setdefault(a["group"], []).append(a)
    for grp in sorted(by_ag):
        lines.append("")
        lines.append("#### %s (%d)" % (grp, len(by_ag[grp])))
        for a in by_ag[grp]:
            cap = "Titantron" if a["has_titantron"] else "No Titantron (Stage Callout fallback)"
            lines.append("- `%s` — %s (%s)" % (a["sid"], a["name"], cap))
    lines.append("")
    if cat["groups"]:
        lines.append("### Available Roster Groups (`<role> in <group>`): " + ", ".join("`%s`" % g for g in cat["groups"]))
        lines.append("")
    lines.append("### Available Wrestlers (%d) — Format: `sid` — Display Name (Variant/Faction | Attires 1-4 | Source)" % len(wrestlers))
    # Surface multi-variant Superstars (same display name or shared persona across installed packs)
    # so AI authors never accidentally pick the wrong persona/era (e.g. Hollywood Hogan vs Red-and-Yellow Hogan).
    by_norm_name = {}
    for w in wrestlers:
        nk = " ".join((w["name"] or "").upper().split())
        if nk:
            by_norm_name.setdefault(nk, []).append(w)
    multi_variants = [(k, v) for k, v in sorted(by_norm_name.items()) if len(v) > 1]
    if multi_variants:
        lines.append("")
        lines.append("#### Multi-Variant Superstars (Check Exact `sid` & Pack/Faction Before Picking!)")
        for nk, items in multi_variants[:60]:
            desc = "; ".join(
                "`%s` (%s%s)" % (
                    it["sid"],
                    it["source_game"],
                    (", " + it["source_group"]) if it.get("source_group") else "",
                )
                for it in items
            )
            lines.append("- **%s**: %s" % (nk, desc))
    by_src = {}
    for w in wrestlers:
        by_src.setdefault(w["source_game"], []).append(w)
    for src in sorted(by_src):
        lines.append("")
        lines.append("#### %s (%d)" % (src, len(by_src[src])))
        for w in by_src[src]:
            att_custom = [a for a in w["attires"] if a["label"] != "Attire %d" % a["attire"]]
            if att_custom:
                att_str = ", ".join("%d:%s" % (a["attire"], a["label"]) for a in w["attires"])
            else:
                att_nums = ",".join(str(a["attire"]) for a in w["attires"])
                att_str = "attires %s" % att_nums
            meta_bits = []
            if w.get("source_group"):
                meta_bits.append("faction: " + w["source_group"])
            if w.get("nick"):
                meta_bits.append("nick: " + w["nick"])
            meta_bits.append(att_str)
            if w["groups"]:
                meta_bits.append("groups: " + ",".join(w["groups"]))
            lines.append("- `%s` — %s (%s)" % (w["sid"], w["name"], " | ".join(meta_bits)))
    lines.append("")
    lines.append("## 6. Minimal Valid Drop-In Example JSON")
    sample_rival = wrestlers[0]["sid"] if wrestlers else "the_rock"
    sample_ally = wrestlers[1]["sid"] if len(wrestlers) > 1 else "kane"
    sample_arena = arenas[0]["key"] if arenas else "raw is war"
    example = {
        "title": "Sample Attitude Arc",
        "menu": "Sample Attitude Arc",
        "championship": "world",
        "cast": {"rival": {"id": sample_rival, "attire": 2}, "ally": sample_ally},
        "vars": {"accepted": 0},
        "start": "opener",
        "nodes": {
            "opener": {
                "chapter": "CHAPTER 1",
                "requirement": "Defeat {rival} to earn your shot!",
                "show_opening": {"when": "scene", "show_name": "RAW IS WAR", "subtitle": "CHAPTER 1", "theme": "raw", "ppv": False},
                "scene": [
                    {"place": "ring", "cast": [{"who": "player", "at": 1, "do": "stand"}], "camera": "wide"},
                    {"tron": "rival", "tron_mode": "live", "say": "You think you belong in my ring, {player}?"},
                    {"who": "player", "ask": "How do you answer {rival}?", "options": ["Come down right now!", "Save it for the bell."], "store": "accepted"}
                ],
                "match": {
                    "type": "single",
                    "arena": sample_arena,
                    "rules": "normal",
                    "slots": ["player", {"who": "rival", "attire": 2, "control": "cpu"}],
                    "runins": [{"who": "ally", "helps": "player", "at": "1:00"}]
                },
                "branches": [
                    {"if": "win", "next": "finale", "scene": [{"place": "ring", "cast": [{"who": "player", "at": 1, "do": "arms up"}]}, {"who": "player", "say": "One step closer to the gold!"}]},
                    {"next": "gameover"}
                ]
            },
            "finale": {
                "chapter": "MAIN EVENT",
                "requirement": "Survive the 6-man Royal Rumble!",
                "match": {
                    "type": "rumble",
                    "arena": sample_arena,
                    "rumble_order": "fixed",
                    "player_entry": 2,
                    "entrants": 6,
                    "in_ring": 4,
                    "slots": ["rival", "player", "ally"]
                },
                "branches": [
                    {"if": "win", "next": "end"},
                    {"next": "gameover"}
                ]
            }
        }
    }
    lines.append("```json")
    lines.append(json.dumps(example, indent=2, ensure_ascii=False))
    lines.append("```")
    lines.append("")
    lines.append("Now please acknowledge that you understand the Ultimate No Mercy Custom Story format and ask me about the story I want to build.")
    prompt_text = "\n".join(lines) + "\n"
    return {
        "prompt": prompt_text,
        "stats": {
            "wrestlers": len(wrestlers),
            "attires": sum(len(w["attires"]) for w in wrestlers),
            "arenas": len(arenas),
            "match_modes": len(match_modes),
            "chars": len(prompt_text),
            "lines": len(lines),
        },
    }
