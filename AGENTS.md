# AzeezOS recovery — 2026-11-28

Separate recovery workspace based on main; main is a candidate, NOT a hardware-verified stable baseline. Preserve azeezos-2.0 and all existing OTA releases. Do not publish until validated.

## Non-negotiable requirements
- Authentic original Nintendo DS plain pixel menu font, including compact sharp filenames. Do not substitute an unrelated font.
- User-selectable original DS firmware theme colors and dark mode. Persist selection.
- Preserve approved interface layout, artwork, audio, controls, storage, and previously working emulator modifications.
- Actual emulator-side viewport expansion, never stretching, edge duplication, or cropping as a substitute.
- Native viewport stays centered with original geometry and pixel mapping. DS: 256x192 at (32,24) within 320x240, exact 2x output to 640x480. Exterior must render additional game content. Correct touch mapping and consistent 2D/3D geometry.
- Full-speed gameplay and audio. Threaded video remains enabled where supported; explicit exceptions only.
- No unrelated feature development during recovery.
- Record each source commit, artifact hash, game/core/settings, device performance and visual evidence. Preserve failed experiments and working checkpoints. Compilation is not hardware validation.

## Open defects and evidence
- DS: off-center 3D, distortion, unstable polygons, exterior seams/stretching. User recordings IMG_9833.mp4, IMG_9838.mp4, IMG_9839.mp4 (Nov 28).
- GBA: slow; expanded viewport reported working Nov 22, later exterior rotation distortion. Identify exact previously working artifact.
- DS, GBA, N64, PS1 reported slow Nov 28; SNES previously slow; Saturn crashes; threaded video repeatedly disables itself.
- NES and TG16 exterior rendering previously reported comparatively good; recover those implementations.
- DS authentic pixel font and selectable original colors/dark mode: repeated requests Nov 21, 23, 28; implementation and hardware verification outstanding.

## Recovery
1. Inventory existing releases and device-confirmed results; determine last working baseline per core.
2. Measure native rendering speed and isolate launcher/config regressions.
3. Restore actual centered viewport expansion one core at a time. Reject stretch substitutes.
4. Recover and verify the authentic DS font and theme color selection.
5. Publish only after relevant device validation; preserve rollback package.

## Status
Recovery branch created from main; baseline not yet validated. This record does not fix firmware or assert completion.