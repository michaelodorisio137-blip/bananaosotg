# Michael64 performance check

December 18, 2026 · Independent development core · RG DS OTA 3.0.15 on hold

## Same guest work on both builds

Each cartridge booted through the disk IPL and launcher with 8 MiB of RDRAM. The runs used the [scripted controller test](M315_CARTRIDGE_IO.md). The baseline was commit d6823bb4 with the same output fingerprint instrumentation added. Both builds used GCC C++17 with `-O3 -frounding-math -DFRESH64_RGDS` on the same x86-64 Linux host. Each time is user CPU seconds from one run. CPU scheduling and concurrent tests introduce variation. These are host workload measurements. The physical handheld has not been timed.

| Cartridge | Guest steps | Baseline CPU s | Updated CPU s | CPU time saved | Game frames |
| --- | ---: | ---: | ---: | ---: | ---: |
| Super Mario 64 | 3.2 billion | 70.22 | 56.43 | 19.6% | 850 |
| GoldenEye 007 | 3.2 billion | 139.63 | 98.07 | 29.8% | 904 |
| Shadows of the Empire | 3.2 billion | 215.44 | 172.02 | 20.2% | 1,487 |
| Rogue Squadron | 3.2 billion | 50.82 | 43.34 | 14.7% | 445 |
| Conker’s Bad Fur Day | 4.4 billion | 74.51 | 59.66 | 19.9% | 561 |

The two builds matched across all four fingerprints and all counters in each window. The diagnostic folds the guest step and the RGB bytes of each accepted 640×480 frame, every emitted stereo pair, final RDRAM, and the final register values listed in `checkDdPad`. The fingerprints detect regressions against this baseline. Both versions can share an emulation error.

| Cartridge | Video and timing | PCM | RDRAM | Registers |
| --- | --- | --- | --- | --- |
| Super Mario 64 | `d755e98d3e0299b7` | `857c697479cdaaa9` | `1dff78d12f58bb8` | `23f0d926fc554ed1` |
| GoldenEye 007 | `5e46a429c6d2687e` | `ede6c7eaca5f8b74` | `9d572e9b739a1973` | `66aa4819f5807dcd` |
| Shadows of the Empire | `c92dc3e851a95ea5` | `5dd608757df7cefe` | `2b29e85abcfb38c5` | `ea281deecd090ff` |
| Rogue Squadron | `ca6464a734fc79c5` | `1fbe4c3002fd136c` | `72b80e587aa279dd` | `d10eff8cd93401f6` |
| Conker’s Bad Fur Day | `faa3e06ae95438ff` | `b0412d4c2eb20c56` | `abff40a12be65973` | `4a3dc03438a98ac2` |

## Changes under test

- The CPU caches successful translations by 4 KiB page and ASID. It rechecks write permissions and drops mappings on TLB writes and reset. Direct instruction fetch always reads current RAM.
- With the SP halted and no DMA pending, the scheduler can avoid repeated polling up to the next VI, Compare, audio or input event. MMIO and COP0 cancel this shortcut. The single-step path remains available for comparison.
- RSP vector multiply dispatch now selects an operation once per vector. Add and subtract use dedicated loops. Idle dispatch reuses the IMEM word examined before the RSP step.
- RDP commands decode interpolation planes once. Filter taps share address calculations, and fully covered interior pixels avoid repeated edge work. Edge pixels retain the original eight coverage samples.
- The frontend can upload 320×240 RGB directly, draw at 2× with nearest sampling, and overlay the FPS display separately. 480-line frames stay at native size. The full CPU image remains available when nearest scaling is unavailable. The renderer still rasterizes game geometry in software.

## Verification and limits

The display smoke test reads back all 307,200 pixels with and without the HUD across 240p, 480-line and 240p transitions. The SDL dummy backend, offscreen Mesa with the accelerated SDL renderer and the full-resolution fallback passed. The integrated fixture, reference build and undefined-behavior sanitizer build produced the same image SHA-256, `62ad56bfecb6517a9c824ba0aaa792639743defa73c5ace2074d704c5db8e135`.

An offscreen standalone Conker run reached 4.1 billion steps and 551 LCD presentations including the IPL. A demanding portion still ran at about 7–8 displayed FPS. Keep the release gate closed pending sustained gameplay speed, visual compatibility, physical controls and RG DS display and audio testing.

## OTA 18 baseline and RSP experiment (Dec 19)

The same Super Mario 64 controller trace through 2.1 billion guest steps on
OTA 18's source accepted 499 frames. CPU and Mesa llvmpipe matched video,
audio, RDRAM, and CPU fingerprints. On this x86-64 run, the CPU path took
25.03 s; the software OpenGL path took 27.15 s. The latter issued 1,102
compute batches, uploading 383,135,580 bytes and reading back 568,327,772.
It spent 5.18 s in dispatch/upload/readback and 3.27 s applying those
results. This identifies transfer/resolve work, not a measured Mali cost.

A separate experiment bypasses generic memory dispatch for the aligned RSP
IMEM fetch and coalesces the three-phase RSP clock while the CPU is in a
verified idle loop. It never executes MTC0/BREAK early or caches guest IMEM.
The paired CPU run went from 24.39 s to 23.62 s (3.2% less wall time), with
the same exact output fingerprints and event counters. This is a single
host comparison, not an RG DS speed result. No change was made to game
timing, frame skipping, viewport expansion or recent 64DD features. The
current half-speed target is 46.875 million nominal emulated CPU cycles per
second. The existing pause-menu GL and Resolve measurements can identify
the board-side cost on the same scene.
