# DSPro — clean dual-console development core

Upstream NooDS (GPL-3.0-or-later), pinned to 4cb1439c330248b26cdf5f8dbcfa4e5ac53dcda0. No BananaDS or mGBA patches inherited. Existing production emulators, save paths and menus remain unchanged.

## Initial implementation
- Native Cortex-A55 AArch64 executable; one NooDS ARM7/ARM9 interpreter and shared 2D engine.
- Exact NEON RGB5/RGB6 conversion and integer duplication in shared GBA/DS scanout; scalar portable reference and exhaustive comparison.
- Headless benchmark with no frameskip; real guest frame counts and framebuffer hash. 240p/480p arguments currently select upstream 1x/2x **stock raster**, not expanded output.
- Synthetic ARM loop ROMs for DS and GBA startup smoke tests; not commercial games.
- Independent CI builds; no automatic installation or OTA replacement of production emulators.

## Required next integration (not implemented)
- A shared guarded ARMv4T/v5TE execution backend; interpreter remains correctness reference. Raw AArch32 execution only after verified host support and a sandbox with guest memory, timing, instruction/privilege and exception handling. Compare against AArch64 translation.
- Real centered 320x240/640x480 scene generation: DS original 256x192 at (32,24), GBA 240x160 at (40,40) in logical native canvas. Widen scene geometry, text, affine, bitmap and sprite sampling without touching guest timing or capture. Keep raw tile evidence and screen state per scanline; no framebuffer stretching, reflection, color masking or invented border fills.
- Native Mali rendering for DS polygon edges and GBA/DS affine layers, NEON fallback, no unnecessary GPU readbacks. Verify geometry and frame pacing on RK3568.
- Preserve AzeezOS frontend/quick menu, dual KMS display and touch mapping, controls, saves and cheats with ROM identity overrides, per-game settings, BIOS folder, rumble and Slot-2, WFC, audio, reset, fast-forward, state management, battery indicators and existing menu themes. DSPro state format must be isolated from incompatible upstream states; import raw cartridge saves only with explicit compatibility checks. Maintain mGBA and BananaDS as selectable fallback until validated.
- Target native guest speed in both modes without frameskip (DS ~60 FPS, GBA ~59.73 FPS). Gate deployment on real hardware performance, frame hashes, audio, input, timing and compatibility.
