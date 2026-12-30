# MikeOS 28.79 — DKC GBC scene candidate
Exact 28.78 base; presentation-only modifications, no guest ROM modifications or assets bundled. Original palette retained; no added gameplay gradients. User rejected the gradient experiment.

## Gameplay
- Continue only proof-backed edge materials in original map phase, including lower-boundary floor texture. Native aperture remains untouched. Unproven edges retain fallback.
- Host replay via original descriptor loader (test-only selection): 88 descriptors x 220 frames, 19,360 paired state/native comparisons exact, 818 intended output changes. 15,616 frames qualified. No claim of complete full-level traversal.
- Synthetic camera fixture verified 4,376 boundary setups with actual locally provided map graphics; 154,762,240 authored exterior and 100,823,040 native pixels exact. No game material distributed.
- Boundary CI uses synthetic metatiles, no game data.

## Menus
- Source-authenticated retail title, language, main menu, bonus and Funky Fishing menu routes. Native 160x144 framebuffer and guest state unchanged; 5,700 paired frames.
- Original title is a 160x288 streamed graphic; safe background extension is approximate, not original full-width authored art.
- Real RG DS performance and additional playthrough paths remain unverified.

## Release
Build only; normal live OTA remains 28.78 until explicitly published. Other emulator binaries, launcher, saves, data packs, boot and DTB unchanged.

Regression: 900 replay frames each of Wario Land RE v1.2, Wario Land II and Wario Land 3 matched the prior renderer and guest hashes exactly. Integrated DKC level+menu route matched all 3,600 original LCD, work RAM and battery hashes, with 1,110 intended scene changes before regional map integration. Host timings are not RG DS measurements.

## Regional maps
- All seven authentic source-plane/atlas identities (island and six regions) load via original map loader with test-only stage selector. 11,620 paired frames, 1,278 map-admitted frames, zero native LCD/WRAM/SRAM changes. Full authored horizontal width, live source camera and native markers. The lower 96 pixels use logical local terrain texture continuation, not invented gameplay or originally authored vertical map data.
- Terrain pools prepared at ROM startup, not during a scroll; cached host compositor median 0.030–0.049ms, maximum 2.74ms in regional replay. Device speed remains unverified.
- Final integrated natural replay: 3,600 frames, exact native LCD/work RAM/battery hashes, 1,562 intended scene changes. Original flat gameplay skies retained.
