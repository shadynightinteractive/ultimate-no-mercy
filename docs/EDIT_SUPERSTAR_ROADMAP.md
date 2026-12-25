# Edit a Superstar — Future Roadmap (Imported AKI Wrestlers)

## Current Scope (Native No Mercy Skeleton Wrestlers)
Wrestlers built on No Mercy's native layered skeleton (`desc[0x268] != "WM2K"`) — **all 64 stock No Mercy wrestlers**, **all built-in No Mercy Plus V3 wrestlers**, and **all Created Wrestlers (`wrestlers/caw/` & folder CAWs)** — support full Edit a Superstar access (Profile, Entrance, Moves, Fighting Style, Parameters, Allies, and all 4 Attires with all stock + ROM-imported `caw_parts`), persisted cleanly to `wrestler.override.json` (never clobbered by re-imports).

## Possible Future Route: Editing Imported AKI Wrestlers (Revenge, WM2000, VPW2, VPW64, World Tour)
Imported wrestlers from WCW/nWo Revenge, WWF WrestleMania 2000, Virtual Pro Wrestling 2, Virtual Pro Wrestling 64, and WCW vs. nWo: World Tour currently render via pre-baked `"WM2K"` / `SKEL_WM_REV` models (`model/model.json` + `model/files/*.bin`) for 100% visual authenticity (preserving unique 3D hair, VPW2 mask horns/crests, coats, and game-specific proportions).

Because `tex_wm()` does not run No Mercy's layered CI4 clothing stamper (`0x0E0..0x253`), hides split torso bones `22..24`, and Revenge/VPW64/World Tour place the face on bone 5 instead of bone 20, layering No Mercy parts *directly onto* an intact `"WM2K"` model is not practical.

### Recommended Future Design: "Hybrid Per-Attire" Mode
If we decide to unlock full editing for all 300+ imported AKI wrestlers later:
1. **Widen Edit Superstar's Select Grid (`select_boxes`):** Move `nm::addr::select_boxes` (currently fixed 12 × 22 = 264 bytes at `0x80150508`) to a wider host-backed buffer (up to 128 pages) and hook dynamic staging (`seat_take_native` / `glayout_run_native`) so every wrestler page is browsable in Edit Superstar.
2. **Preserve Original AKI Models on Untouched Attires:** Replace the fragile 34/38 fuzzy-match in `parts_model_folder_host` / `parts_model_ovr_host` with an explicit per-costume flag (`"use_model": false` in `wrestler.override.json` when the player edits a specific attire slot).
3. **Pre-Populate Edited Attires on No Mercy's Layered Skeleton:** When switching an imported AKI wrestler's attire slot to editable No Mercy mode, auto-seed that attire's `looks` + `caw_parts` with:
   - Closest No Mercy body type and skin tone, and
   - That wrestler's **already-extracted `caw_parts`** from `ri_caw_rom_parts.cpp` (their exact Face, Upper Body, Ring Attire, Boots, Kneepads, Elbow pads, and Wristbands).
   That way the wrestler immediately looks like themselves when opened in Edit Appearance, while unlocking 100% of stock No Mercy parts and all imported mix-and-match CAW parts — and their other 3 attire slots remain their untouched original AKI 3D models.
4. **Moveset Persistence with `moves.json`:** When a wrestler with a `moves.json` has their moves edited in Edit Superstar, emit/update an override moveset (clearing or patching `folder_list[seat]` / `stock_list[sk]`) so edits take effect immediately in matches instead of being overwritten by `moves.json`.
5. **7-Bit Photo Marker Preservation:** Preserve the `0xF0 0x46 <seat> <c> ... 0x80` folder marker in `rec + 0x31` on save so `gea_pack_looks` never truncates 8-bit folder photo indices (`142..255`).
