# Super Mario Advance 1–4 SNES palette startup profiles

## Integration
Copy `sma-snes-colors.h` and `sma-snes-color-data.h` alongside the GBA frontend `t2mgba.c` and apply `sma-colors.patch`. The only call site is immediately after the ROM file has been loaded, before reset, scene-cache initialization or guest work. Default is on; set `MIKEOS_SNES_COLORS=0` (or `off`) on launch for the original unpatched game's colors. This is a launch/restart setting. It does not strip third-party patches from externally modified files.

Each enabled profile requires matching size, title code, revision, CRC32 and full SHA1 before applying. The BPS output is same size, verified by core CRC, full MD5, and unchanged cartridge header. The input ROM file and save file are not modified. An already-restored target is recognized by CRC and full MD5. Unknown revisions, region variants and hacks are left unchanged: the same filename is not proof of compatibility. Three extra SMA1 author alternate-color variants are recognized, not replaced. No frame path, pixel filter, capture, or audio processing is introduced.

## Profiles
| Game | Exact clean CRC | Restored CRC | Source |
|---|---:|---:|---|
| SMA1 USA/Europe | 1E4C6D6A | 21F4B076 | Mister Man v1.2 |
| SMA2 USA/Australia | 5206880A | 18301D3B | Asaki v0.91 |
| SMA2 Europe | FCFEF343 | DF232C46 | Asaki v0.91 |
| SMA3 USA | 40A48276 | 954C2CFE | ShadowOne333 v2.0 |
| SMA3 Europe | 639E9D3B | 7323E988 | ShadowOne333 and mangaman3000 v2.0 |
| SMA4 USA/Australia Rev1 | 88DAB27F | F898E0C9 | Vague Rant; existing native GBP palette, two-byte NOP |

SMA1 v1.2 does not match the uploaded SMA1 (7B03323B). All attempted BPS targets from that unknown input failed the documented target checksum: no auto-patch for that user file. SMA2 USA and EU menu omissions noted by Asaki are not claimed fixed. European SMA2/3 and pristine SMA1/2/3 are exact-profile implementation candidates; without the original user-provided dumps they have not had end-to-end replay here. SMA4 other regions, revisions and Virtual Console dumps are not verified; no speculative patch or global filter is included.

## Authorship/provenance
Only graphics/palette author patches, never combined voice, music or instrument restorations.
* Mister Man SMA1 v1.2 author listing: https://romhackplaza.org/romhacks/super-mario-advance-snes-color-restoration-game-boy-advance/
  - Exact author variant archive linked by RetroAchievements: https://retroachievements.org/game/505/hashes
  - https://github.com/RetroAchievements/RAPatches/blob/main/GBA/Fix/505-SuperMarioAdvance-ColorRestoration.zip
  - Source blob 993ece170bcf6703b51d8b84ea3c4da01d515d30.
* Asaki SMA2 v0.91 graphics-only restoration:
  - https://retrohackers.net/hack-details.php?id=470
  - USA author IPS mirrored with original readme: https://github.com/mstan/SuperMarioAdvance2Recomp/blob/main/restoration/color/smwcr091u.ips (blob c3a24d7909c851aa5663da6440ef487a9903017d)
  - EU archive listed by RetroAchievements: https://retroachievements.org/game/4969/hashes
  - https://github.com/RetroAchievements/RAPatches/blob/main/GBA/Hacks/Super%20Mario%20Advance%202/4969-SMA2SMW-ColorRestoration.zip (blob ec00b32dcea1e180e24f4843c19f21670d485fc9)
  - USA restoration converted solely into size-preserving BPS commands (the mGBA IPS implementation otherwise pads to 16 MiB). Literal records match all 5,980 bytes already in the exact uploaded restored ROM, across 70 ranges.
* ShadowOne333 SMA3 v2.0 (European patch credit mangaman3000):
  - https://romhackplaza.org/index.php/romhacks/super-mario-advance-3-yoshis-island-colour-restoration-game-boy-advance
  - https://retroachievements.org/game/5234/hashes
  - https://github.com/RetroAchievements/RAPatches/blob/main/GBA/Cosmetic/5234-SMA3-ColorRestoration.zip (blob abcb7f2b7f1ffd2517f2781978e3d5c2486e5d72).
* Vague Rant SMA4 native GBP palette documented as one NOP instruction: https://github.com/mgba-emu/mgba/issues/520
  - Restored file SHA1 published in https://github.com/mgba-emu/mgba/issues/526
  - Verified original physical cartridge hashes: https://gbhwdb.gekkio.fi/cartridges/AGB-AX4E-1/beckybecky125-1.html
  - Using only the supplied patched ROM and published original hash, identify the changed instruction (offset A90AC, 02 D1→C0 46) by inverse CRC32 delta and prove reversing those two bytes reproduces CRC32 88DAB27F, SHA1 532f3307021637474b6dd37da059ca360f612337 and SHA256 53ec98fc672d94e3962ba854805ce5005e07e10a4c7ed4e7dbec7a2ca7846562. No audio, graphics or map data copied. This is the original ROM's own native palette path. The reported old mGBA SIO hang was repaired upstream; in this baseline actual gameplay entry succeeded.

Author patch bytes are credited data and not relicensed by this code. No ROM, BIOS, soundtrack or save file in the deliverables. Retain author notices if distributing these separable graphic deltas; no separate license grant is claimed.

## Host validation (actual user-provided ROMs only)
* Uploaded SMA1 7B03323B: unknown modified variant; left byte-identical, 1,850 real emulation frames.
* Uploaded SMA2 18301D3B / SHA1 c3b959bc6e0837846f433dcb84010f1de3f28780: already Asaki v0.91 USA, MD5 2fb77ed3dbb0a17745aab8c180e9fe82. All 70 IPS records (5,980 bytes) exact. 1,850 real frames.
* Uploaded SMA3 954C2CFE / MD5 6cacd13da2006f351fe14a421c9757ef: already ShadowOne333 v2.0 USA. 1,850 real frames.
* Uploaded SMA4 F898E0C9 / SHA1 1091017b32ae99d466b4ca4434fe3291c2a136d3: already native GBP palette. Compared this input with the exact clean in-memory/temporary user-derived release and startup reapplication. 2,550/2,550 paired native display, expanded scene framebuffer, EWRAM and IWRAM hashes equal. Original/OG setting remained exact clean CRC, showed 2,090 native frame differences, and reached the same moving World 1-1 gameplay. The temporary clean test copy was removed, no new ROM output. One-time patch startup about 77ms on this host with other jobs running; no per-frame code. Actual RG DS FPS is not certified.
* Test harness `verify.c` calls identical startup function, actual mGBA core, software expanded rendering, user-authorized battery test saves, and drains guest audio silently. `route-sma4.txt` reaches actual World 1-1 using input, not an injected guest map. `SMA4-original-versus-SNES.png` is actual expanded gameplay framebuffer comparison, nearest 2×; existing scene/HUD imperfections outside color scope remain visible.

The source-only changes are ready for integration but not built into an OTA by this work.
