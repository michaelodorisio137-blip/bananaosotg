# Michael64 cartridge I/O checkpoint

December 18, 2026 · Development branch · OTA 3.0.15 remains on hold

The five US cartridges now produce changing LCD images through the disk IPL
and original launcher. The [earlier one-billion-step run](M315_BOOT_DISPLAY.md)
ended before Rogue Squadron and Conker drew their first accepted images.
Conker also needed a fix to the display surface before those images could
reach the LCD.

## Repeat the host check

Run in this directory with private media. The disk generator writes an original
launcher. No IPL, cartridge, disk binary, or game image belongs in the repository.

```sh
python3 make_launcher_ndd.py launcher.ndd
c++ -std=c++17 -O3 -Wall -Wextra -Werror -frounding-math -DFRESH64_RGDS fresh64.cpp -ldl -o fresh64
./fresh64 --check-dd-pad /private/ipl.n64 launcher.ndd /private/game.z64 3200000000
```

Use 4400000000 for Conker. Each run starts at disk IPL3 with the functional
PIF bootstrap, 8 MiB of RDRAM, a connected first controller with Controller Pak
and the same Start/A sequence as the short trace. The check excludes IPL output.
Exit 3 means the window lacked one or more signals or ended with six nominal
seconds of unchanged output. An intentional static screen can also trigger that
warning. Exit 0 only verifies the observed I/O in this window.

## Host measurements

| Cartridge | First game image at step | Game frames | Changes | Reads with buttons down | Nonzero stereo sample pairs |
| --- | ---: | ---: | ---: | ---: | ---: |
| Super Mario 64 | 433,420,650 | 850 | 737 | 113 | 783,006 |
| GoldenEye 007 | 539,081,170 | 904 | 524 | 239 | 596,742 |
| Shadows of the Empire | 403,646,705 | 1,487 | 1,424 | 298 | 529,174 |
| Rogue Squadron | 1,011,809,537 | 445 | 362 | 120 | 292,344 |
| Conker's Bad Fur Day | 2,397,151,731 | 561 | 398 | 89 | 195,641 |

Frames count accepted presentations. Changes count consecutive RGB images
that differ, excluding the first. Multiple controller reads can refer to the
same press. Sample counts precede the SDL resampler. These numbers alone
cannot establish responsiveness, audio quality, game completion or speed.

## Regressions addressed

- A full-scissor flat background can initialize the independent centered
  display for a smaller viewport. Native RDRAM clipping is unchanged.
  Short interlaced render targets use the VI vertical increment.
- Memory-only blender passes preserve previously drawn glyphs. The renderer
  handles alpha coverage, swapped TMEM rows, split RGBA32 banks, indexed
  sub-16-bit tiles and byte render targets. Fog, blending and depth still
  have approximations.
- Conker previously stalled during the opening sequence. Its game thread
  took a floating-point exception during a multiply with flush mode enabled.
  The VR4300 result path now respects FS and directed rounding. A longer
  probe continued changing images through 5.6 billion steps.
- Batching self-branches with NOP delay slots leaves device events, RSP
  control transfers and interrupts on the normal execution path. At one
  billion steps the Mario and Conker diagnostic summaries matched the
  earlier CPU, VI, RSP and display counters. In these two traces the CPU
  batched 774,228,276 and 882,700,942 idle steps respectively.
- Contiguous uniform RGBA5551 clears can write whole rows. Scalar and fast
  tests compare every pixel, hidden coverage bits, field state, clear
  classification, depth reset and framebuffer guards. Define
  FRESH64_REFERENCE_RDP to run the scalar version.

## Release status

The software renderer remains too slow in heavy scenes on the test host.
Some scenes still have incorrect colors, clipping or uncovered scenery.
A flat background cannot recover geometry culled before RDP submission.
The host runs used scripted controls. Physical RG DS speed, both screens,
speakers, hotplug, rumble, storage persistence during play and full-game
stability need device verification. The ARM64 QEMU fixture exercises the
synthetic program. No OTA release or feed change is part of this checkpoint.
