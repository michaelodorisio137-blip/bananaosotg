# MikeOS private renderer probe (development only)

This component observes the real guest renderer. It does not change a game, unlock its viewport, or infer unseen polygons.

- Source root: exact published v3.0.28.28 GBA corresponding-source tar SHA256 `45f0d80d5f170cf85ff7dc53247043f079ea39194644bd892e89c3cf41383864`.
- Runtime: normal t2mgba. No alternate emulator, no new core or save access.
- Opt-in only: empty root-owned regular file 0600 `/run/banana/gba-render-probe.enable` with mtime <= 5 seconds, refreshed by authenticated RG DS assistance. No symlink. If gone/stale, stop within sixty emulated frames and remove report. The session controller rejects stale epoch/PID even if process dies before cleanup.
- Report: atomic root-only `/run/banana/gba-render-probe.json`, fixed numeric schema. 24 overlay events, 64 VRAM store sites, bounded digest/event/store samples; 2 of 120 emulated frames for framebuffer writes. No instructions, game RAM contents, register payloads, ROM/BIOS/saves, user paths or assets in report.
- Real CPU HLE BIOS LZ77 decompress hook sees ROM->IWRAM address+length and hashes destination once, branch-entry hook confirms code actually entered the unchanged destination (SHA256 parity), scalar/STM VRAM work and DMA setup aggregates capture likely writer locations; BG2 mode and four matrix components provide presentation context. No writes or modifications to guest.
- Some titles use real BIOS or custom decompress routines. Those may not expose source/destination LZ events; sampled PC and VRAM writes still provide leads. An overlay restored before assistance starts may require a scene reload. The digest/renderer role is not proof of complete game adapter.

## Cross-revision identification
`smbjr_overlay_probe.py` is a private local analysis utility for ALU* ROMs. It examines immutable GBA cartridge address literals across wait-state mirrors, validates LZ77 streams with size/operation bounds, derives normalized ARM control-flow/immediate counts, and verifies local runtime evidence by exact ROM checksum+full overlay hash+canonical destination+PC entry. It does not return raw ROM bytes or disassembly. Runtime evidence identifies an executed overlay even absent static pointers. A data-only or malformed stream is rejected as a static code candidate. Actual renderer role remains unverified by design. All retail patches stay disabled.

Public metadata:
- [MAME GBA software list](https://github.com/mamedev/mame/blob/master/hash/gba.xml): USA ALUE 4MiB, CRC32 0A8031F0, SHA1 0d994a58b7acdfe9357e5405acebe232128b80fe. Europe ALUP 8MiB, CRC32 D75DA09D, SHA1 9c87fcf42a27644ae5bec273ac3afc3f672b4f94.
- [Public GPL recomp RAM overlay map](https://github.com/gusdslara/supermonkeyballjr-recomp/blob/main/tools/recomp/ramcode.txt) has three USA anchors, not EU anchors. No commercial ROM or generated code is distributed.

Tests: 144 original synthetic revision/region/relocation/code-change static and live-metadata cases; actual GBA ARM/HLE LZ77 overlays execute and write VRAM in three independent synthetic arrangements, matching hash and trace; ARM64 host CI 51779851625. ALUJ and ALUX are fictional fixture suffixes, not claimed commercial releases. Actual retail USA and European owned dumps/scene transitions are required for an all-revision supported renderer implementation. Board-target build and publication gates remain separate.
