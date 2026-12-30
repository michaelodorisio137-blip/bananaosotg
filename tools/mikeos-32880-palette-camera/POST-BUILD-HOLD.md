# Post-build source checkpoint (not built or published)
User halted firmware build at 08:40 ET 2026-12-30. Latest public OTA remains 28.79; old 28.80 CI artifact is held unpublished and predates these source-only edits.

Applied locally in this order after the original 28.80 candidate source:
1. mksc-menu.patch — main menus, intro, race pause, quick-run track and settings, podium/results still under review.
2. dkc-gba-menus.patch — menu checkpoint across three GBA games, not complete; more pause/special screens under review.
3. sma4-full-maps.patch — eight overworlds, status relocation; 22,000 local replay pairs, no guest-memory changes.

4. sma2-overworld.patch — nine world maps, replay and fade verification; local source only. Preserve build hold. No CI or publication without user direction.
5. mksc-menu-restore-integration.patch — restores MKSC dispatch hooks inadvertently reversed by SMA4 patch based on concurrent source snapshot; preserves all SMA4 additions.
6. mksc-road-increment.patch — reciprocal road projection in software/GLES; 10,000 paired actual replay frames; results scene reached, podium not yet verified.
7. sma4-map-restore-integration.patch — restore five SMA4 map status/atlas dispatch hooks removed by concurrent SMA2 patch.
Stereo source separately staged: stereo-ui.patch and stereo-defaults.patch; apply to exact UI/reset rootfs according to STEREO-ENCOMPASSING.md during an explicitly authorized build. Preserve old EQ/AirPlay tap module.
8. mksc-minimap-increment.patch — steady white player marker, complete bottom-right relocated map, SW/GLES tested; 5,759 active race frames and 4,241 unchanged non-map frames.
9. incremental-dkc-menu.patch — DKC1 fishing/extras, DKC2 bonus games, pause/options/save menu work. 10,200 additional paired frames pass. Remaining scenes in DKC-MENUS-COVERAGE.md.
10. dkc3-rooms.patch — Bazaar, Wrinkly, Funky’s Rental full source room + stable artwork extensions. 6,400 replay pairs; challenge gameplay/in-level pause still unverified.

11. mksc-rank-increment.patch — race rank moved bottom-left, live ten-tile source, source-only. 2,400 paired real frames; 2,170 intended scene differences, guest memory unchanged; 400-frame pixel check confirmed no outside-mask differences. GLES actual race capture successful.

12. sma1-title-composition.patch — actual live SMA1 title tile/OAM composition, blue sky and authored terrain, centered logo/options/copyright. Exact indexed background cache; SW host replay 1,001 paired frames, 260 changed title frames, native and guest hashes exact; 480p scanout uses the same 240p scene in source, target build and physical speed unverified.

13. sma1-title-hill.patch — exact cap/step proof and completed right slope; 1,001 paired replay frames, zero native/guest changes, 260 title frames changed only within 32px predicted right-side terrain.

14. sma2-title-composition.patch — genuine sepia 256x160 wallpaper (centered aspect-correct 3:2 cover, no stale tile data), unscaled original logo and live mode selector/copyright. 1,201 paired real replay frames; 196 title changes, both selection states and native/guest integrity verified. Host median 1.319→1.375ms; source-only, target speed not certified.

15. sma3-title-composition.patch — extends authentic 168-row pink/white gradient across 240p, reconstructs full clouds from actual offscreen OAM, native-size logo, options and copyright, title fade preserved. 1,201 paired replay frames, 189 title changes and zero native/guest differences; both input selection states verified; host median 1.555→1.745ms. No firmware build.

16. sma4-title-scenery.patch — extends original sky and diagonal ground outside the existing 240x160 title, no logo/menu/copyright changes. 1,501 paired frames, 290 eligible title frames, entire native LCD and guest state exact. At sample all 25,600 intended outside pixels changed, zero inside; host median 1.830→1.772ms.
SMA4 title scenery also rendered correctly through the original GLES 480p path in five actual title replay frames from a captured state. Physical device remains unverified.

17. sma4-title-layout.patch — stack original mode sprites and lower copyright, slightly raise original unscaled logo, using the verified scenery and brightness. 1,501 paired real replay frames, 290 title frames changed, both selection states verified; native framebuffer and guest memory unchanged.

18. sma1-menu-room.patch — live SMA1 game/file selection chamber; actual BG checkerboard, perspective walls, masonry and separated column graphics; native foreground/affine OAM redrawn, 801 paired frames, 315 output differences, zero native LCD or guest state differences. Host median 1.7302→1.764ms; firmware and hardware held.
19. sma1-room-perspective.patch — checker rays and both wall joins now converge at (160,120); aligned pillar caps/bases. 801 replay pairs native/guest exact; no firmware build.
20. sma2-game-chooser.patch — authentic repeating bricks, two complete beveled option bars with live selection gradients, matching header plaque and shadows, original live Mario/pipe and logo sprites. 1,402 paired frames, 726 scene changes, zero native LCD/guest RAM mismatches; source only.
21. sma3-game-chooser.patch — single full 320x240 colored frame with original corners, moving wallpaper and unscaled original options/affine icon selection. 1,402 paired replay frames; 716 scene changes, zero native LCD/guest RAM mismatches. No firmware build.
22. sma4-game-chooser.patch — continuous checker frame, authentic upward cloud extension, staggered brick courses and live torch, menu sprites, shoulders and both selections; 1,901 paired real frames, 676 eligible output changes; native LCD/WRAM/IWRAM exact, other scenes exact. Host active median 0.506→0.990ms. No firmware build.
23. sma2-file-menu.patch — extend genuine wood rails/side pillars to full 320x240, actual mountains/clouds/grass/dirt, preserve live tile text and remove stale scores. 1,201 paired replay frames native LCD and guest state exact; File A/B/C, Erase and Cancel visual states checked; user approved. Source only.
24. sma3-file-projection.patch — proven reciprocal affine projection with vanishing row -16, exact ocean palette beyond 256x256 island bounds, only bottom exposed rows. Actual 700-frame sample 4,209 pixel changes, none above scene row200. Source only; SW preview delivered.
Additional proof: 1,201 paired SW replay frames, 674 intended output changes, native LCD/WRAM/IWRAM exact; sampled 6 stable frames, 4,209 changed pixels exclusively bottom 40 rows. Host file-menu median 0.901→0.957ms. Actual GLES 480p five paired frames, 16,866 changed pixels exclusively bottom 80 rows; existing upper-band behavior in 480p unchanged. No firmware build or publication.
25. sma2-file-center.patch — measure actual file-body glyph bounding box and center as a group under header; 1,201 paired frames native/guest exact, 2,649 changed body pixels at sample, zero outside body; verified A/B/C and erase/cancel. Source-only.
26. sma4-file-stage.patch — SNES-inspired full theater using authenticated GBA curtain, clouds, hills, shrubs, gradient and stage floor; live file selection text, pointer and walking Koopas. 5,602 actual paired frames, 1,270 active scene changes, all inactive scene/native LCD/guest RAM exact. Full shared headers syntax checked. Host only, no firmware build.
