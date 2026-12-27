# Scene renderer engine registry — test priorities
Metadata is a hint for discovery, never sufficient evidence to change a frame.
Use ROM identity, map pointer provenance, layer geometry, current camera,
native tile comparisons and original palettes. Keep native pixels intact.
No external ROMs, extracted graphics, audio or other game assets are bundled.

| Family | References | Priority / validation |
|---|---|---|
| Vicarious Visions early GBA chunked worlds | [Ray1Map supported games](https://github.com/BinarySerializer/Ray1Map), [developer interview](https://www.timeextension.com/features/interview-i-never-thought-id-get-to-collaborate-with-nintendo-vicarious-visions-co-founder-talks-activision-tony-hawk-and-mastering-the-gba) | Crash Huge Adventure verified first jungle level, independent runtime decoder. Crash 2, Powerpuff Girls, Frogger Advance, early SpongeBob: candidate formats only. |
| Vicarious Visions later map/actor engine | [Crash Nitro Kart research](https://github.com/RayCarrot/CrashNitroKart-GBA-Decomp/blob/main/README.MD) | Distinct low-level engine, similar map formats; Finding Nemo, Shrek, other entries are candidates. Separate Tony Hawk renderer; do not equate isometric 3D and side-scrolling renderer. |
| GBA studio format inventory | [gba-rom formats](https://docs.rs/gba-rom/latest/gba_rom/formats/index.html) | Candidate format taxonomy including Dimps stage maps and sprite banks, Orbital isometric tiles, Torus textures. Format availability is not a verified emulator adapter. |
| Super Mario Advance 1 (SMB2) | Original GBA engine, independent level-object reconstruction | Priority; actual user ROM missing. |
| Super Mario Advance 2 (SMW) | [SMA2 disassembly](https://github.com/atasro2/sma2), [level conversion research](https://github.com/0quendo-777/Transplant-2) | Priority: foreground object decoding and sprites, background layers, GBA-specific palettes. Actual user ROM missing. |
| Super Mario Advance 3 (Yoshi's Island) | [Advynia level editor](https://github.com/KarisaAdvynia/Advynia), [SMA3 disassembly](https://github.com/KarisaAdvynia/sma3-disasm) | Priority: 16×16 tiles, all four layers, room transitions, background gradient. Actual user ROM missing. |
| Super Mario Advance 4 (SMB3) | [SMA4 disassembly](https://github.com/KarisaAdvynia/sma4-disasm), [SMA4 editor](https://github.com/GB-Link/sma4editor) | Priority: world/level object and sprite data, e-reader vs ROM scenes. Actual user ROM missing. |
| Sonic Advance 1/2/3 (Dimps) | [gba-rom format inventory](https://docs.rs/gba-rom/latest/gba_rom/formats/index.html) | Priority: independently derive large stage metatiles, foreground/back layers and camera. No proprietary assets or third-party decomp code copied. Actual user ROMs missing. |
| Super Mario Land / Land 2 / Land 2 DX | prior MikeOS Land scene runtime and palette inference | Priority, DX especially. Original Land2 candidate is synthetic-tested, actual user ROMs missing. |
| Metroid II | independently qualify current room/tilemap/door transition from authorized ROM | Priority, actual user ROM missing. |
| Wario Land 1–4 | [WL4 editor](https://github.com/wario-land/WL4Editor), [WL4 reverse-engineering notes](https://github.com/wario-land/Toge-Docs), [map16 research](https://github.com/Goldensunboy/WL4Edit) | WLII verified previously. WL1/3/4 remain retail-test priorities; WL4 format uses room-specific 16×16 block and tile/palette data. |
| Metroid II room renderer | [Metroid II disassembly](https://github.com/metroidret/M2RoS), [LAMP editor](https://github.com/LAMP-Platform/LAMP) | Original room banks, tile/metatile definitions, door scripts, enemy tables. No external game assets used. |
