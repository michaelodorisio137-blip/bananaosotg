# MichaelDS targeted exterior cleanup candidate

USA ROM revision 0 only: ASPE, AWAE, AZWE. The changes are in the MikeOS BananaDS renderer and output compositor, not the guest ROM. The existing 320x240 per-screen logical canvas and 2x scanout are retained; no changes to the center raster, touch mapping or save data.

- Super Princess Peach title and file-screen scene signatures: exterior BG masks exclude title/card/mascot layers. File select excludes the file-card portion of BG2 above native y=104 while retaining the lower flower field.
- Master of Disguise TV title and boot fade: the unsupported blended panels use one color derived from their composited LCD perimeter, avoiding false green and stripes. This is cosmetic surround, not newly exposed authored scene.
- Touched! boot/copyright screen: no wrap of static text. Opening city: the identified 512-wide BG0 map can read the actual mapped exterior tile entries on native-height rows; no fabricated texture or asset. Other scenes use the existing renderer.

Apply panel-cleanup.patch from the extracted corresponding DS source root (after the existing 28.56 Yoshi patch). Run test-panel-policy.cpp against bananads/gpu2d. This candidate does not publish an OTA.

Host evidence: native x86_64 build of the existing source + patch, running all three privately supplied ROMs with the headless frontend. 360-frame three-ROM boot/title review and 900-frame opening city review. Eighteen center crops across three checkpoints matched baseline exactly; all five displayed before/after comparisons likewise matched both 256x192 regions. The policy unit test passed with -Wall -Wextra -Werror. Not a full-game review, not yet an ARM64 build or RG DS physical result. No private ROMs, original assets, screenshots or save files are in this repository patch.
