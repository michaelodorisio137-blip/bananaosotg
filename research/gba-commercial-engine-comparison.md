# GBA commercial 3D binary comparison — 2026-12-05
20 retail ROMs examined locally (18 new plus 2 CRIS). No ROM contents or instruction bytes stored here.
## Verified shared fixed-point mathematical routine: Need for Speed
260-byte ARM function, 65/65 words identical in each of these five retail revisions. Disassembly shows multiplication of two 3x3 matrices with three dot products per iteration and arithmetic shift by 14 before storing 32-bit output. Entry r0 and r1 are matrix inputs, r2 output; verify actual caller role live before classifying as a renderer hook. The function is not the triangle rasterizer.
| Game | CRC32 | Header | ROM address |
|---|---|---|---|
| Underground | 828020E9 | BNSE | 080765FC |
| Underground 2 | 9A0C5090 | BNFE | 0814D268 |
| Most Wanted | EA15A16E | BNWE | 08157690 |
| Carbon: Own the City | F4C0D140 | BN7E | 081695B8 |
| Porsche Unleashed | 99078AF4 | AZFE | 080C83E0 |
Routine SHA256 prefix (260 bytes): cb522f33258c49f5.
Additional shared arithmetic candidates, not yet classified as rasterizer:
| Underground | Underground 2 | Most Wanted | Carbon | Porsche Unleashed |
|---|---|---|---|---|
| 08073B0C | 0814A88C | 08154AA0 | 081669F8 | 080C58DC |
| 08074C9C | 0814BB00 | 08155C2C | 08167B54 | 080C6A70 |
| 080763C8 | 0814D034 | 0815745C | 08169384 | 080C81AC |
## Other supplied revisions
| Group | Title | CRC32 | Header |
|---|---|---|---|
| Blue Roses research | Smashing Drive | 2390ACA6 | BSVE |
| Blue Roses research | Drome Racers | AD356FB9 | AOEE |
| Blue Roses research | Wing Commander: Prophecy | 62D9E3D0 | AW9E |
| VD-dev research | V-Rally 3 | D3AE3D37 | AVRE |
| VD-dev research | Stuntman | 0D58BA07 | AUXE |
| VD-dev research | Driv3r | 6C66CFBE | B3RE |
| Tony Hawk research | Pro Skater 2 | 812DC57A | ATHE |
| Tony Hawk research | Pro Skater 3 | F669A368 | AT3E |
| Tony Hawk research | Pro Skater 4 | 8CB0AA77 | AT6E |
| Tony Hawk research | Underground | 1F5149BC | BTOE |
| Tony Hawk research | Underground 2 | BF864083 | B2TE |
| Tony Hawk research | American Sk8land | 7B089F4A | BH9E |
| Visual Impact research | Downhill Jam | 37B0B53D | BXSE |
| CRIS | Top Gear Rally | 4DD90762 | BTGE |
| CRIS | Monster Truck Madness | DD872538 | BMTE |
## Screening method and limitations
Scan aligned ARM stack-save prologues and Thumb PUSH patterns, comparing 96/64-byte windows, normalizing branch and PC-relative literal offsets. Remove signatures present across unrelated proposed groups; require unique occurrence per ROM, diversity of instructions, ARM condition-pattern filter, and Thumb return/pop pattern in the window. This is heuristic and may include data, duplicate/overlapping windows and libraries; it is not a count of proven unique functions. No-match is not disproof of a shared renderer. No gameplay traces run.
- NFS: all ten title pairs retain 34–67 candidate windows; 25 ARM candidate addresses occur in all five, including the verified matrix routine above.
- Tony Hawk: Underground/Underground 2 retain 488 candidate windows (216 exact), American Sk8land/Underground 41 (41 exact), American Sk8land/Underground 2 37 (37 exact). Pro Skater 2 shares far fewer under this screen. A disassembled shared ARM routine in later games expands 4-bit indexed data to bytes, not evidence of polygon rasterization. Downhill Jam excluded from the skate-family comparison, since library overlap alone is insufficient.
- Blue Roses: Smashing Drive/Wing Commander retain six exact Thumb windows; no surviving matches against Drome Racers in this conservative screen. Renderer linkage unverified.
- VD-dev: Stuntman/V-Rally 3 retain five ARM candidate windows; Driv3r/Stuntman nine; Driv3r/V-Rally 3 zero. A shared Stuntman/V-Rally routine inspected appears to handle input/state, not geometry. Do not label it a polygon hook.
- CRIS: earlier verified vertex/project/matrix/triangle routines remain the most advanced adapter investigation. See t2mgba-cris-abi.md.
Next step: identify NFS caller graph and raster span loops; use live capture to establish coordinate and texture ABI. No commercial 3D adapter enabled, no runtime changes in this report.
