# Michael64 resident GPU compositor
Development branch based on the released MikeOS 3.0.22, not the boot-only or
deferred-map experiments. The normal firmware renderer is unchanged.

Implemented:
- Persistent GLES color, depth and hidden coverage; ordered per-pixel
  blending and depth test match the current software reference model.
- Direct flat spans with coverage evaluated in GLES. Pre-shaded fragments
  are also accepted for differential testing of real display lists.
- GLES scanout writes a shared RGBA8 texture. The SDL display context blits
  it directly, including exact 2x and vertical orientation. Producer and
  consumer exchange GPU fences, not pixel data. Explicit guest range reads
  are separate; the tests read the final display for verification only.

Local Mesa tests passed for RGBA5551, RGBA8888, native framebuffer depth and
hidden coverage, direct spans with staggered edges, ordered overlapping
blends, and 640x480 GPU-to-GPU transfer. The actual SDL OpenGLES window
passed the same direct handoff off-screen. Six native batches from the
original 64DD idle animation and six from the early Mario 64 cartridge
title sequence matched native color, depth, and hidden coverage. The
real-game probe *feeds corrected fragments from the old renderer*; this
is not a performance comparison, a zero-readback core, or a shipped path.

Before enabling for games:
- Chain the existing shade stage into this compositor without downloading
  intermediates. Match precision and boundary cases, with a tested fallback.
- Track residency across framebuffer address/format switches, texture-from-
  framebuffer, CPU/RSP/DMA accesses, and emulator resets. Copy only affected
  guest ranges and preserve original ordering. Keep expanded and native
  surfaces distinct, and preserve VI readiness/interlace/coverage rules.
- Hand the shared texture to the normal SDL/KMS presenter while maintaining
  overlays, menus, and fallback. Measure Mario's interactive head and the
  live 64DD menu on the RG DS. Zero display readback and verified speed are
  separate release gates.

```bash
CXXFLAGS="-std=c++17 -O2 -Wall -Wextra -Werror -frounding-math -DFRESH64_RGDS"
c++ $CXXFLAGS rdp_resident_test.cpp -ldl -o /tmp/resident-test
c++ $CXXFLAGS bench_resident_replay.cpp -ldl -Wl,--wrap=time -o /tmp/resident-replay
EGL_PLATFORM=surfaceless /tmp/resident-test
EGL_PLATFORM=surfaceless SDL_VIDEODRIVER=offscreen SDL_RENDER_DRIVER=opengles2 /tmp/resident-replay --display
EGL_PLATFORM=surfaceless /tmp/resident-replay /path/to/your/64dd-ipl.n64
EGL_PLATFORM=surfaceless /tmp/resident-replay /path/to/your/64dd-ipl.n64 /path/to/your/mario.z64 30
```
