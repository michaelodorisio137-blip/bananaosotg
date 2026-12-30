# MikeOS 28.78 Wario Land RE retail composition candidate
Exact published 28.77 base; only GameMan frontend and version change in firmware.
Source addresses and material roles verified against the user's exact local RE 1.2 cartridge. No ROM, ROM art bytes, audio, BIOS, passwords or saves are included in this source patch. The source reads tiles/palette from local emulated guest memory. Added purely presentation-only art policies, not replacement game logic.
- Coast: suppress decorative hidden cloud repeat only with visible live cloud-line and uniform sky witness. Use actual source sky, preserve original rock, water and terrain. White cloud highlight recolor only authenticated source material; guard original LCD equality and object scanline exclusion. Rice Beach original gradient retained.
- Wooden room: verify visible ceiling and boards, use the real 4-block wood pattern with alternating row phase; shaded side-board pattern beyond a certified room boundary. The coin room with exact original door 6E22 was replayed.
- Forest: complete the clipped 32px canopy with own material and mirrored leaf contour, only on exact forest tileset, matching canopy/leaf row proof and blank exterior cells.
- Cave/lava: replace only uniform blank exterior with the authenticated upper ceiling color, preserving original rock and gradients.
- Submaps: seven independently confirmed native maps use exact source water, forest, lava, ice or skyline patterns and full-width original title ribbon; actual 2,240 paired initialization, steady-state and exit frames verified.
- Cap: actual opening ROM tile art with warm yellow body and preserved outline; base hard-hat form only; retain all original power-up hats.
- Treasure: native screen state and wallpaper periodicity proof; exact native UI on full-frame authentic motif.
No claim of full-game retail coverage; still requires physical testing. Host 8,600-frame A/B replay, 43 course entries, prior to final shade-only adjustment: original native LCD/WRAM/SRAM/admission hashes unchanged; 1,469 composition changes. 5,727 active qualified frames each. Host median 3.142 to 2.920 ms, p99 11.008 to 8.194 ms, outliers remain. Source pack retains the prior updater/data packs unchanged. No publication until requested.

Base-only cap regression: 1,920 paired actual retail gameplay frames across six starting power states; 72 base-form scene changes, 8,515 intended cap pixels. Every non-base frame has identical scene output with cap enabled or disabled; raw LCD, guest RAM, SRAM, and admission hashes match in all pairs.
