# MikeOS 28.42 — handheld scene improvements

Build baseline: normal public 28.41, exact ARM64 firmware and corresponding-source archives from its successful CI run. No boot, input, save-format or unrelated emulator changes.

Default behavior: Scene Layout enables on fresh or pre-toggle GB/GBC layer profiles and GBA preferences with no auto_scene entry. Existing explicit per-game values (including Off) are preserved. Existing layer toggles work as before.

Reconstruction: unpack gameman-hidden-start corresponding source archive (already patched SameBoy + native-gb). For GBA unpack mikeos-gba-overlay-recovery corresponding source archive, reconstruct mGBA using recipe scripts through patch-wide-scene.py, then apply 28.42 patches in workflow order. See included build workflow for exact host and ARM64 test commands.

No retail ROMs, saves, screenshots, or BIOS files are included in this recipe. Runtime rendering uses only loaded game data. Native physical handheld speed and compatibility with untested games must be checked separately.

Coverage:
- GB/GBC: restore edge object pixels in decoded split-raster world repairs, using scanline-proven OAM and exact color/priority, and reject HUD relocation when source rows or world-phase evidence conflict. Actual DKC (3600 frames) recovered 11,106 genuine exterior sprite pixels across 211 frames; DKL III (3200 frames) 28 pixels across 3 frames. No protected native pixel changes. Other entirely unactivated objects are not reconstructed.
- GBA: bounded direct text tilemap discovery from EWRAM or IWRAM, four BGs where regular text is available, 4/8bpp and mode 0/1, conservative anchored HUD suppression outside native screen, motion-proven additional OAM including vertical/diagonal and affine records. DKC known adapter obeys toggle. 5 geometry oracles each compare 76,800 pixels; native DKC hashes match for 5600 frames.
- Performance: row-scoped cache, full ownership/age validation; 7,040,000 GB cache comparisons and 7,680,000 GBA pixel sampler comparisons. Isolated speed changes preserve 10,000 GB and 5,600 GBA retail frame hashes. Actual RG DS FPS unverified.
