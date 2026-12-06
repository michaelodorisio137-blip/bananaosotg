# AzeezOS reverse-widescreen adaptation
Native panel contract: 320x240 logical or 640x480 exact 2x, fixed 4:3. These are development helpers, not a universal applied ROM fix.

Use public widescreen implementations as technical references, not ready-to-install 16:9 patches:
- NES: https://github.com/nixxou/zaxnes — per-game world and object generation.
- SNES: https://github.com/VitorVilela7/wide-snes and https://github.com/DerKoun/bsnes-hd — camera/proximity, layer-specific HUD, sprite clipping, windows.
- GBA: https://github.com/mstan/MegaManZeroRecomp and https://github.com/mstan/MinishCapRecomp — authored map streaming and guest clipping, independent HUD anchoring.
- N64: https://github.com/Zelda64Recomp/Zelda64Recomp — projection, culling, HUD, transitions.

Adapt the original guest viewport on both axes; do not transpose machine instructions or simply change aspect-ratio constants. Identify native raster, pixel aspect and scene mode separately. Do not enlarge PPU timing or sprite budgets globally. A target's extra space may expose map data not loaded in VRAM. Use the game's own map or streaming routine; reject unavailable regions instead of inventing tiles. Review vertical and horizontal spawn/activation separately, preserving intended simulation triggers. HUD anchors are element-specific; dialog and menus can stay centered. Correct windowing, parallax, backgrounds and transitions separately. Existing 240p and 480p modes and save behavior must remain intact.

First review targets: Super Mario Bros Deluxe (existing CRC-guarded patch), Super Mario World, Super Metroid, Mega Man Zero, Minish Cap, then N64 Mario/Zelda. The helper validates exact ROM SHA-256 and original bytes before producing a distinct image. No external patch code is bundled. Game-specific patches are not yet authored or validated.

Acceptance: native interior unchanged except reviewed HUD/camera fixes; no stale tiles at seams, no premature enemy activation, no missing exterior objects, no HUD deformation, no transition holes, both display modes and no frame skip. Record source revision, license, ROM revision, edits, scenes and hardware results before enabling a profile.
