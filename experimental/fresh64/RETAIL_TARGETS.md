# Initial Michael64 retail test matrix

These are acceptance targets, not boot results. Document revisions separately
and keep requirements in shared hardware models rather than title-specific
workarounds. Use a local lawful cartridge dump, never copy ROM data into the
repository. The diagnostic `--trace-rom FILE STEPS` direct-loads only the
first 1 MiB from ROM offset 0x1000 and logs the last 32 PC/opcode pairs on an
unsupported operation. Its approximate low-memory handoff is not IPL emulation.

| Initial board | Verified common hardware | Game-specific coverage to verify |
| --- | --- | --- |
| Super Mario 64, NSME rev 0, CIC 6102 | 8 MiB ROM, 512-byte EEPROM. Header entry 0x80246000. | Signed ADDI/BSS startup, exception/cache/TLB initialization, directly mapped PIF boot control, PI loader, SI/EEPROM, Fast3D SP/DP job, VI LAN1, first audible AI buffer. The software draws an 8-pixel border on top and bottom; changing VI active width does not remove it. Verify title/castle and a course, save reload, and both 2D and 3D edge rendering. |
| Star Wars: Shadows of the Empire, NSWE rev 0–2, CIC 6102 | 12 MiB mask ROM, 512-byte BU9850 EEPROM. Original/rev 1 split ROM board; rev 2 single ROM on documented board. | Verify PI transfers across the original 8 MiB chip boundary, early text/cinematics and Hoth gameplay, depth/texture/blend and display-list behavior, native video changes and audio DMA. Exact microcode, surface geometry and mode transitions require a trace, not a guessed profile. |
| GoldenEye 007, NGEE rev 0, CIC 6102 | 512-byte BU9850 EEPROM on the documented US board. | The reconstructed frame manager changes VI stride and scale, selects 16-/32-bit modes, and has a separate PAL path. The RSP task builder uploads game graphics microcode. Trace title/Dam, split-screen, changing VI modes, RSP graphics and audio tasks, depth/transparency, input and save reload. Do not hardcode one resolution. |

Board evidence: [MAME cartridge/PCB catalog](https://github.com/mamedev/mame/blob/master/hash/n64.xml).
Program behavior: [SM64 startup](https://github.com/n64decomp/sm64/blob/master/asm/entry.s),
[SM64 mode and thread initialization](https://github.com/n64decomp/sm64/blob/master/src/game/main.c),
[GoldenEye frame manager](https://github.com/n64decomp/007/blob/master/src/fr.c),
[GoldenEye RSP job construction](https://github.com/n64decomp/007/blob/master/src/game/rsp.c).
These are references for expected behavior, not source imported into Michael64.

## What passes and what doesn't

Host fixtures cover basic CPU and RSP execution, SP-to-RDP display lists, PI ROM/SRAM DMA, FlashRAM ID,
SI and PI interrupts, native VI register parsing and 16-/32-bit nearest-point
field scanout, AI PCM and independent VADPCM decoder tests, Joybus and raw saves.
The SDL/ALSA or direct handheld playback adapter, calibrated scheduler, real
CIC/PIF/IPL flow, complete CPU and exception/TLB behavior, hardware-verified RSP timing and game microcode coverage,
RDP texturing/depth/blending, full VI/display effects and game audio tasks
remain separate work.

## Hard RG DS release gates

- All games get a centered 320×240 logical canvas filled with real scene
  pixels across the frame, including sprites and 3D. No stretch, zoom, crop,
  fabricated borders or per-game fixed stretch profile.
- Exact nearest 2× maps every logical pixel to a 2×2 RGB block at 640×480.
  The software reference tests all 307,200 destination pixels. It does
  not generate missing scene content or verify physical panel scanout.
- Measure 100% original emulation speed without frameskip, at sustained
  hardware clocks, with viewport expansion active. Use each console mode's
  timing; game frame rate is not necessarily the VI update rate.
- These three retail tests start the coverage matrix; they cannot stand in for
  the full cartridge library, title-specific video modes, or 64DD.
