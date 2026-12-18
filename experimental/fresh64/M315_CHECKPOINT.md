# Michael64 development toward MikeOS 3.0.15 — 2026-12-18

Historical checkpoint: see [subsequent boot, display and Joybus verification](M315_BOOT_DISPLAY.md).
This is a source checkpoint, not a completed OTA or retail compatibility certificate.
The published 3.0.14.1 system remains the installation baseline. Original IPL/ROM data
remain local and are not included in the commit.

## Changes and regressions
- CPU: implement DADD/DSUB/DADDI overflow, register and immediate traps, LDL/LDR,
  SDL/SDR, LL/SC and LLD/SCD, reservation cancellation on CPU writes and exception
  entry, guest reserved-instruction exceptions, unwritten TLB handling, and clearing
  stale Cause.CE bits. LL/SC uses a coherent reservation granule with byte snapshot;
  DMA writes of identical values and hardware coherence timing are not modelled.
- COP1: explicit host rounding environment and FCSR sticky/cause/enable handling for
  normal arithmetic and conversions. Unsupported subnormal and NaN operations
  trap in the guest; this is not full VR4300 exceptional-value equivalence.
  Compile with -frounding-math. Original integer, COP1 and exception fixtures pass.
- DD: retail corrupt sectors report C1 errors with a readable sector instead of
  inventing a missing sector/address-mark error. Buffer reset clears sector error;
  sector start honours the requested within-block position. New complete block,
  C2/gap IRQ and corrupt-sector fixtures pass. Based on documented drive behavior:
  https://github.com/LuigiBlood/64dd/wiki/Disk-Access-Process and
  https://github.com/LuigiBlood/64dd/wiki/System-Area. Authentic IPL advances from
  the LBA 12 probe to LBA 0, but still aborts before NDD load. No IPL bypass.
- RDP: independent point, four-point bilinear, three-point triangular reference
  sampling. Default follows guest sample mode (approximate; tile shifts, fraction
  quantization, hardware box filtering and all combiner states are not complete).
  L3 cycles point, bilinear and three-point, without placing a bit on Joybus.
  Precompute scanline coverage edges and fast-path aligned byte/nibble TMEM loads.
  Reference/optimized golden pixel and checksum comparisons pass.
- RSP: fast unaligned-safe SP word/halfword reads with portable wrapping fallback.
  Scalar, vector, accumulator, DMA and endian fixtures pass with and without the
  optimization. Full RSP microcode/hazard equivalence and ARM64 dynarec remain open.
- AI/frontend: clock-rational linear PCM interpolation to 44,100 Hz; prebuffer
  before playback and pace by queued audio instead of dropping queued batches.
  Synthetic long-run stereo sample count/rate-change and headless SDL2 test pass.
  Physical DAC/audio underruns and speed have not been measured.
- GS: optional per-ROM-header-title configuration file gs-button.txt in the existing
  experimental save directory; accepts only explicit 88/89 button-triggered byte/
  halfword writes, bounds-checks all addresses, rejects malformed whole files, and
  never executes codes automatically. Select presses on the built-in/p1 are latched
  without changing Joybus bits. Existing four-port adapter preserved; hardware
  controllers, rumble, Transfer Pak persistence, mouse/VRU and timing remain open.

## Local benchmark
150 original shaded-triangle draws, three runs per variant, x86 host:
reference 0.505893, 0.497402, 0.583266 s; optimized 0.384097, 0.440504,
0.452009 s. Median time reduction 12.93%, same combined expanded/native-memory
checksum 8157347242887343477. Not an RG DS FPS number or a full GPU benchmark.
No new GPU pipeline, CPU dynarec or full hardware timing is claimed.

## Gate for 3.0.15
All five 500M-step traces still reach application entry through the isolated
handoff. The authentic IPL reaches LBA 0 but not the loaded NDD. None of the
five is gameplay-verified. The full local fixtures and original frame SHA-256
62ad56bfecb6517a9c824ba0aaa792639743defa73c5ace2074d704c5db8e135 pass.
Wave Race was not supplied in the five private cartridge inputs. Physical RG DS
is unavailable to this build environment. Actual expanded 2D/3D coverage on all
games, no unintended black frames/borders, non-interlaced wider framebuffers,
pre-clipping projection, GPU RDP, all chips and peripherals, authentic disk
handoff for all five, real-time emulation and Wave Race are release blockers.
No OTA 3.0.15 is published by this checkpoint.
