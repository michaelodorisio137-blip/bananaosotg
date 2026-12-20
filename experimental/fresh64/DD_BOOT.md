# Michael64 virtual disk-first boot and presentation contract

## Architecture
One standalone machine with a permanently attached virtual 64DD. The selected
cartridge is electrically hidden from the emulated PI until the original
Michael64 loader requests insertion. This is a fantasy-console boot policy;
it is not a claim that hot-plugging a cartridge into real N64 hardware is safe.
The 64DD IPL is externally supplied, never bundled. A functional PIF IPL2
handoff copies the genuine IPL3 into SP DMEM, establishes the CIC-family seed
and initialized-memory state, then runs the guest code. It is not a PIF ROM
interpreter or complete CIC authentication. Cartridge IPL3 runs in the same
fashion after the virtual slot switch, without detaching the drive.

Generate the independent experimental US retail type-6 logical disk:
```sh
python3 make_launcher_ndd.py Michael64_Launcher.ndd
c++ -std=c++17 -O2 -Wall -Wextra -Werror fresh64.cpp -o fresh64
./fresh64 --trace-dd /path/to/ipl.n64 Michael64_Launcher.ndd /path/to/game.z64 100000000
```
The file is 64,931,840 bytes, SHA-256
6710e0711b29eba264816cea7a309f1f28561b904b56f933303ff074a14c74e4.
The read-only disk uses the formatted type-6 system byte 0x16, a synthetic defect map, redundant system data, a
custom M64B disk identifier, and original guest MIPS code. A Michael64-only
doorbell requests the reset/handoff; not a physical 64DD compatible loader.
Only type-6 logical US NDD is implemented. The drive's geometry, timing,
reserved block errors and command set are partial; disk writes and RTC writes
are not implemented. No host-side bypass is used by --trace-dd.

## Latest result
The authentic IPL now reads the original launcher NDD and reaches the cartridge
application in all five supplied retail ROMs. See [current boot/display/input
checkpoint](M315_BOOT_DISPLAY.md) for bounded retail traces and outstanding gates.

## December 18 initial host results (historical checkpoint)
A user-supplied US region-free IPL executes its original IPL3, passes its
guest checksum and reaches original IPL application at step 3,739,870.
At step 96,685,673 the application stops on unsupported RDP command 12
(0x0c). Actual IPL-mediated disk loading and arrival at the launcher are NOT
verified. This is not a complete seamless boot.

The separate --test-dd-handoff diagnostic loads the original NDD payload into
RDRAM solely to isolate the NDD-to-cartridge stage. It executes the guest
doorbell in 4 steps. All five actual cartridges run their IPL3 and reach
their own application entry with the drive still attached:
| Cartridge | Entry step | CIC variant |
|---|---:|---|
| Super Mario 64 | 5,876,370 | X102 |
| GoldenEye 007 | 5,905,064 | X102 |
| Star Wars: Rogue Squadron | 5,875,863 | X102 |
| Star Wars: Shadows of the Empire | 6,049,357 | X102 |
| Conker's Bad Fur Day | 7,326,527 | X105 |

All were bounded by 30M instructions; none demonstrated playable gameplay.
The separate handoff diagnostic must never be presented as authentic complete
IPL-to-disk boot or retail compatibility. No RG DS timings / physical display
output verified. Prior framebuffer regression remains byte-identical.

## Hard output requirements
- 320x240 logical progressive canvas, exact 2x to 640x480 LCD. For 480i
  software preserve 480 lines at the assembled 640x480 presentation surface.
- Reveal genuinely rendered 3D and 2D outside original game viewport to fill
  unused space; centered composition, 2D and 3D together. No black borders,
  zoom, crop, aspect stretch, edge duplication, or invented graphics.
- This requires expansion at the geometry/viewport and 2D drawing stages,
  before irreversible clipping. Original software may never submit data
  outside its intended region: universal coverage has to be validated, not
  inferred from VI registers or a ROM name. At this initial checkpoint the reference RDP had only fill/scissor support.
  The subsequent [hardware audit](N64DOCS_AUDIT.md) covers native triangle
  and textured rectangle expansion while retaining the unresolved pre-RDP clipping limits.
- The presentation latch accepts complete real 320x240 or 640x480 scenes;
  rejects incomplete/undersized surfaces, keeps last completed frame through
  reset/resolution changes, and does not manufacture an initial black frame.
  The machine now holds the last completed nonblack frame on a fully black
  guest frame, including intentionally authored black, as required by the user.
  Interlaced fields are assembled by the expanded renderer. Retaining an IPL
  frame is not proof of motion or gameplay. Physical RG DS remains unverified.
- Pass only after validating actual expanded gameplay frames with all edges,
  all five retail test images, multiple video modes, no transient cleared
  output, stable timing, no frameskip and RG DS performance. Wave Race's
  transient black-frame case is an additional required regression (not run).

## Repeatable fixtures
```sh
c++ -std=c++17 -O2 -Wall -Wextra -Werror dd_asic_test.cpp -o dd_asic_test
./dd_asic_test Michael64_Launcher.ndd
c++ -std=c++17 -O2 -Wall -Wextra -Werror presentation_latch_test.cpp -o presentation_latch_test
./presentation_latch_test
```
These test only media layout, a drive command/sector-DMA path, exact integer
presentation, and acceptance/retention rules. They are included in host CI.

The later RDP/Expansion Pak work and actual IPL retest are documented in
[N64DOCS_AUDIT.md](N64DOCS_AUDIT.md). Authentic IPL-mediated launcher load now passes; full game rendering and
physical display verification remain separate acceptance gates.

## Empty-drive startup / Start handoff

The authentic IPL runs continuously, not a prerecorded boot movie. Empty-drive
IPL scheduling can overlap the CPU and RSP in quiet windows while still
issuing every SP instruction at its original phase. SP control writes and
BREAK exit the window before they execute. On AArch64, guarded store loops can
continue across stores to other RDRAM pages; a write to the translated code
page (including an uncached alias) retires that single store and redispatches.
Existing device, graphics-ownership, alignment and LL/SC checks still apply.

The boot renderer's adaptive native-ownership retreat is now limited to the
IPL session. The selected title regains its configured native path after
Start, unless an actual renderer failure has disabled it. No change to the
fresh-Start gate or frame retention. An optional
`MICHAEL64_DD_THREADED=1` allows a threaded GPU intro A/B test before restoring
the game policy. It is not the default: host measurements do not demonstrate
a substantial or repeatable win and the threaded path transfers more bytes.

A fixed-RTC cold-boot replay on x86-64 with Mesa llvmpipe reported 519924295
guest cycles (5.546 seconds at nominal clock), 298 completed LCD frames,
71207750 RSP instructions, and matching baseline digests
(image e64e320a0976f0d5, PCM cb634c072ef1c12b, RAM 75c8f0e1b27ff937,
CPU cc9faf403a58483). Paired runs with the optional threaded intro were
13.85 and 12.85 seconds versus 13.82 and 13.52 for the unchanged native-auto
baseline. These are host tests, not RG DS hardware timing. Full-speed boot is
not established. Host fixtures cover concurrent SP DMA/BREAK and exact native
ownership restoration; ARM64 CI covers store chains and same-page writes.

For a supplied IPL and optionally a supplied cartridge:
```sh
c++ -O2 -std=c++17 -frounding-math -DFRESH64_RGDS bench_dd_boot.cpp -ldl -Wl,--wrap=time -o boot-check
MICHAEL64_CART_RESIDENT=1 MICHAEL64_CART_DEFERRED=1 MICHAEL64_CART_NATIVE=auto ./boot-check IPL [CARTRIDGE]
```
The optional cartridge checks denied early resets, the retained completed IPL
frame at handoff, and a completed new title frame. No ROM or IPL media is
packaged by this test.

Verified selected-cartridge handoff (native-auto default, Mesa llvmpipe).
All five local cartridge tests reproduce the cold-boot digest above, reject a
premature Start/reset, retain the last IPL image on reset, and produce a
new completed frame. First new frame after reset, in guest cycles:

| Title | Cycles |
|---|---:|
| Super Mario 64 | 252092434 |
| GoldenEye | 357752969 |
| Shadows of the Empire | 222318460 |
| Rogue Squadron | 830481321 |
| Conker's Bad Fur Day | 2215825635 |

These are first-frame checks, not proof of full gameplay compatibility or
physical performance. Rogue Squadron and Conker exceed the initial
600-million-cycle test limit; the updated 4.4-billion-cycle limit covers
their normal longer startup sequences. The single native-auto Super Mario
64 run was 14.396 seconds to ready on the host, not a hardware speed result.

## Event-window and field-upload acceleration

A fixed-RTC host profile of the unoptimized empty-drive IPL found
429737364 CPU interpreter calls and 626093593 graphics synchronization calls.
The portable boot runner now retires short, bounded groups of live MIPS
opcodes. Direct aligned RDRAM operations are permitted only outside the
conservative GPU ownership envelope; questionable addresses, COP0, FP,
exceptions and the remainder of the instruction set use the original path.
All guest instruction counts and device deadlines are maintained. The
envelope is refreshed after each real graphics hazard; it is not a stale
framebuffer cache. Halted RSP periods coalesce only the clock-phase arithmetic,
not the CPU instructions. Single-step SP halt is now also honored by idle
dispatch.

On AArch64, native CPU blocks may run alongside a bounded independent
straight-line RSP prefix. The SP has private memory; CPU blocks can only
access registers and guarded RDRAM. A COP0 access, BREAK, branch successor,
single-step or DMA hazard ends the safe prefix. An exact phase/retires
calculation issues the RSP instructions in the original order. This is not
a replacement microcode or guest boot shortcut.

The IPL display latch retains the centered 640x240 field (including any
one-line vertical origin offset). Where an exact nearest texture is
available, SDL uploads 460800 RGB bytes rather than 921600 per IPL frame.
The 640x480 reference image is reconstructed only on demand or if the
field texture cannot be allocated. Both the even and odd placement
fixtures compare exact displayed pixels on software and GLES SDL renderers.

Paired software-OpenGL host timings before the final field change:
baseline 17.123 and 13.490 seconds, optimized 10.057 and 9.561 seconds.
The final field path also reproduced all 298 images, native PCM and CPU/RAM
digests through the authentic Start gate. A separate O3 run measured
12.459 seconds to ready (420793057 portable quiet-window cycles) and
produced a new Super Mario 64 frame at precisely +252092434 cycles.
The spread is host timing variability, not an ARM64 handheld benchmark.
Full speed is not established; the target remains 5.546 seconds.

The final field and event-window implementation (9eafdb2) passed the full
host/AArch64/GLES workflow (93 PASS log entries, including QEMU native
CPU/RSP overlap) and reproduced the first-frame cycle counts for all five
cartridges in the previous table. A paired O3 diagnostic run measured
10.733 seconds with llvmpipe GLES vs 9.773 seconds with software raster
reference; this confirms that the remaining host runtime is not solely GPU
transfer latency. The GLES path remains the configured default.

For the next ARM64 CPU trace improvement, empty-drive IPL blocks can have
up to 31 instructions instead of 24 and continue through untaken forward
conditional branches with register-only delay slots. Taken branches return
the correct target and precise retired prefix even when the trace already
completed earlier loop iterations. This permits the frequent forward-exit,
back-edge IPL loop shape to remain native. Cartridge block limits and
conservative store, live-code, graphics and device guards remain unchanged.

### CPU versus RSP diagnostic (not an OTA)
Set both `MICHAEL64_PROFILE=1` and `MICHAEL64_PROFILE_SPLIT=1` in an
instrumented local RG DS build. The pause screen shows per-presented-frame
CPU/device remainder and estimated RSP time. Existing total guest, display,
GPU and audio fields are unchanged in the launch log. New split fields are
interval totals in host milliseconds and use -1 when insufficient samples
were collected. CPU/device remainder is not a pure CPU instruction timer:
it includes scheduler, DMA, and renderer preparation not measured elsewhere.
Synchronous DPC writes are never charged to sampled RSP execution.
Idle-window RSP bursts are fully timed; the other RSP paths time one
randomly chosen instruction per 128, subtracting calibrated timer overhead.

Build and run `bench_dd_boot.cpp` with `-DFRESH64_RGDS -ldl -Wl,--wrap=time`.
Run with `MICHAEL64_PROFILE_TITLE=1`, a private user-supplied IPL and cartridge,
then toggle `MICHAEL64_PROFILE_SPLIT=1` for a paired run. Compare the boot and
cartridge window video/PCM/RAM digests and authentic Start handoff cycle.
Host results are not a measurement of handheld/full-speed performance.

The paired host replay kept all 298 authentic IPL frames and the first 57
cartridge frames after Start identical, including PCM, memory and the Start
handoff's cycle count, on both the RDP software reference and Mesa GLES.
With profiling enabled, the software-reference run attributed about 16% of
IPL host wall time and 41% of the fixed post-Start window to the RSP;
Mesa GLES attributed about 13% and 41%. Both were on x86, not Mali or ARM64
dynarec. The result guides profiling, not a claim of hardware speed.
