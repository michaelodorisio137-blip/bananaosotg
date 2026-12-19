# Michael64 OpenGL ES 3.1

December 18, 2026 · Independent development branch · RG DS OTA 3.0.15 on hold

## Run the standalone build

Build from `experimental/fresh64` with the same C++17 compiler used for the
handheld. The runtime loads SDL2, EGL and GLES through the Linux dynamic loader.
The renderer uses a private ES context and restores the presentation context
before SDL submits the next frame. No extra headers or link dependencies are
required for the handheld build.

```sh
c++ -O3 -std=c++17 -Wall -Wextra -Werror -frounding-math -DFRESH64_RGDS fresh64.cpp -ldl -o michael64
./michael64 --rgds-dd "$ROM" "$IPL" "$NDD" "$SAVES"
```

| MICHAEL64_RENDERER | Behavior |
| --- | --- |
| `auto` (default) | Use compute on a compatible hardware driver. Batches below 4,096 candidate samples run on the CPU. Recognized software GL drivers use the CPU renderer. |
| `gles` | Attempt ES 3.1 even on software GL. Submit small batches too. Use for comparisons. |
| `software` | Skip EGL setup for the RDP. Keep the window, audio and presentation path unchanged. |

The log identifies the GL renderer, dispatch count, triangle and texture
rectangle counts, candidate pixels, precision checks and CPU replay count.
A zero dispatch count or a fallback message means that opening a window alone
does not establish GPU rendering. A missing driver, shader error or failed
buffer transfer triggers CPU fallback. The strict smoke test below requires
an actual compute dispatch.

## How the hybrid pipeline works

- The RDP shares its scanline setup between CPU and compute, including native scissor bounds, the expanded surface, projected sample centers and eight staggered coverage samples. Each group works on up to 32 adjacent samples.
- A batch stores primitive state and reuses texture memory and palette snapshots across draws until the next load. Two reusable shader storage buffers grow with demand. One dispatch and one output mapping serve a batch.
- The shader calculates coverage, shade, perspective coordinates, depth, TMEM and palette lookups, point, three-point and bilinear filters, and the existing one-cycle or two-cycle combiner. It marks possible rounding boundaries, including the diagonal that selects the third texture tap. The CPU re-evaluates sensitive values in double precision.
- The CPU commits fragments in command order. The existing depth test, blender, hidden coverage bits, guest writes and independent expanded framebuffer remain authoritative. FullSync, actual attachment changes, the terminal edge-mask scissor transition, overlapping texture or guest reads and writes, DMA and VI transitions drain pending work as needed. Changing ordinary scissor state does not require a readback: every queued draw retains its own clip, and the pending memory range includes all earlier draws. A failed transfer replays the uncommitted draws before continuing in software.
- Clear operations and unsupported compute cases use the CPU renderer. All existing limitations of the reference RDP remain, including approximate depth storage and some blend equations. Readback and CPU resolve still cost time. No fully GPU-resident framebuffer or sustained RG DS speed has been established.

## Reproduce the tests

```sh
c++ -O2 -std=c++17 -Wall -Wextra -Werror -frounding-math rdp_compute_test.cpp -ldl -o rdp-compute-test
export EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1
./rdp-compute-test
SDL_VIDEODRIVER=offscreen SDL_RENDER_DRIVER=opengles2 SDL_AUDIODRIVER=dummy \
  MICHAEL64_RENDERER=gles ./michael64 --rgds-smoke
MICHAEL64_RENDERER=software ./michael64 --check-dd-pad "$IPL" "$NDD" "$ROM" "$STEPS"
MICHAEL64_RENDERER=gles ./michael64 --check-dd-pad "$IPL" "$NDD" "$ROM" "$STEPS"
```

The surfaceless and software driver settings above apply to a Linux test host.
Leave them unset on the handheld. Compare both the four fingerprints and the
step, frame, controller and audio counters. Only the user's local copies of
the IPL, launcher and cartridges were used. The standalone regression program
uses synthetic inputs and requires no media.

## December 18 verification

All five scripted controller runs matched the [CPU fingerprints](M315_PERFORMANCE.md)
for every accepted frame and its guest step, audio, final RDRAM and registers.
All reported counters agreed. That covers 4,247 game frames across 3.2 billion
steps per cartridge, with 4.4 billion for Conker. The compute path processed
1,772,718 triangles and 503,254 texture rectangles in 21,131 dispatches
including the IPL and launcher. No batch failed over to software. The hybrid
resolver rechecked 5,516,022 color values and 104,711,402 depth values among
710,223,587 candidate samples.

| Cartridge | Game frames | Triangles | Texture rectangles | Dispatches | Prior CPU wall s | Forced GL wall s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Super Mario 64 | 850 | 298,149 | 1,534 | 1,487 | 56.57 | 67.33 |
| GoldenEye 007 | 904 | 540,467 | 61,169 | 9,620 | 98.53 | 104.70 |
| Shadows of the Empire | 1,487 | 597,465 | 325,186 | 3,868 | 172.55 | 174.44 |
| Rogue Squadron | 445 | 116,370 | 70,008 | 1,942 | 43.65 | 48.45 |
| Conker’s Bad Fur Day | 561 | 220,267 | 45,357 | 4,214 | 60.19 | 69.62 |

Forced GLES ran slower in these x86-64 host samples. Mesa llvmpipe executed the
shader on CPU threads. These are individual wall times from concurrent test
runs with varying host load. They establish no physical GPU speedup. Auto mode
bypasses llvmpipe. The next performance measurement is a matched handheld
run of the two renderer settings, including sustained LCD FPS and audio.

The synthetic compute suite passed with undefined-behavior sanitization, including
the filter diagonal, texture reloads, native and projected draws, hidden bits,
depth and a framebuffer read dependency. The strict SDL test dispatched a
shaded triangle and checked the 640×480 result. Driver fallback reproduced
the short Rogue Squadron CPU fingerprints with a forced ES 3.0 limit and with
auto mode on llvmpipe. The cartridge checks establish regression agreement
within those windows. Gameplay completion and physical controls are unverified.


## Framebuffer batch continuity (post-OTA 20)

Reasserting the same color or depth attachment is not a reason to map the
GPU output back to the CPU. Ordinary scissor changes likewise keep the
pass open; the original clip and field mode go with each draw. Guest
reads, actual attachment changes, and the terminal edge-mask capture
retain their previous ordering. This is not a GPU-resident color/depth
buffer; the final readback and ordered CPU resolve still happen.

The strict Mesa ES compute regression sends twelve draws with repeated
attachments and changing clip through one dispatch and readback, against
the reference color, depth, hidden coverage and viewport. It also checks
that widened clips remain guest-memory hazards and that real attachment
changes and the edge-mask transition still flush.

In the first 2.1-billion-step Super Mario 64 replay, host GLES dispatches
fell from 1,102 to 1,077. All 499 frame fingerprints, audio, guest RAM and
CPU state matched OTA 20. These are host results, not handheld FPS.

In the same-length GoldenEye 007 replay, dispatches fell from 5,654 to
2,596 (54% fewer synchronization points). Output bytes did not decrease;
the same 433,681,644 result bytes crossed in larger batches. All 602
frame fingerprints, audio, guest RAM and CPU state matched OTA 20.

The same-length Shadows of the Empire replay remained at 2,081 batches,
with unchanged transfer volume. All 795 frames, audio, guest RAM and CPU
fingerprints matched. The batching improvement is workload-dependent.
