# 28.46 Viewport Testing collection and launch provenance

The exact published 28.45 firmware rootfs was checked, not just its update
archive. The /usr/bin/banana-ui binary exactly matches the pairing-QR corresponding
source archive. The shipped GBA system/config default still points at gpSP;
MichaelBoy's launch script redirects ZIP/7z archives to the unmodified legacy
route. Both can make an apparent emulator update have no effect. These are
verified code paths, not proof of the user's active launch path.

- New automatic Viewport Testing collection of installed GB/GBC/GBA
  ROMs, 85 title/region/revision aliases, three status labels (profile test,
  regression check and research pending). Original path, system, stats,
  favorites, battery saves and launch metadata retained. Search collection
  remapping and existing systems remain unchanged.
- Playlist launches the existing native MichaelBoy/GBA engines, no mod
  chooser or silent legacy fallback; original installed archive contains
  exactly one compatible ROM. Standard test raster 240p, isolated per-ROM QA
  preferences (ordinary game settings untouched), original battery save paths.
- Set native GBA as the template and schema default for new/unset settings.
  Saved explicitly chosen alternative emulators remain usable outside QA.
- ZIP/7z native extraction is bounded, exact single member, no extracted
  archive paths, no external downloads or game assets. GB direct/raw saves
  retain their original naming; archive paths receive stable native identity.
  Old legacy saves are never removed or overwritten.
- Tests: actual library object with synthetic file inventory, all 85 title
  aliases, source game key/emulator, status groups, play stats and search/
  favorites remap; actual local 7-Zip ZIP/7z extractor fixtures, rejection of
  wrong-system/multi/oversize archive; separate GB QA layer-profile save.
- The actual reported 28.45 rendering failure remains unverified against
  the user's specific retail revisions. No claim all game profiles are fixed.

Land2 timing correction: use hardware-latched scroll and unique matching
world tiles before the lower Window/HUD, with bounded lag and a two-frame
identity grace for color evidence. Never render unproven frames. Synthetic
tests verify 9,472 exterior pixels and 92,160 unchanged native pixels through
the full core entrypoint. Actual DX ROM playback still needs verification.
