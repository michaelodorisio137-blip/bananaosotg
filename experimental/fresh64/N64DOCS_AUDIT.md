# Michael64 hardware audit and viewport bring-up — December 18, 2026

Reference requested by Michael: [n64docs](https://n64.readthedocs.io/).
This is a developer guide in progress, not an exhaustive N64 specification.
Its CPU/interrupt/MI/boot sections and title regression list are useful; several
VI registers, PI, AI, SI, RI and COP1 sections are incomplete. Supplement with
the [SGI RDP command summary](https://hcs64.com/files/RDP_COMMANDS.pdf),
[SGI RSP programmer's guide](https://ultra64.ca/files/documentation/silicon-graphics/SGI_Nintendo_64_RSP_Programmers_Guide.pdf),
and [Nintendo RDRAM capacity guidance](https://ultra64.ca/files/documentation/online-manuals/man-v5-1/caution/caution/index12.htm).
No commercial ROM, IPL, art, or game-specific code was imported or patched.

## Section-by-section audit

| n64docs topic | Michael64 status after this work | Open compatibility gate |
|---|---|---|
| CPU GPRs, HI/LO, endian, delay slots | 64-bit GPR/HI/LO and many integer ops; big-endian shared backing; original fixtures | Every legal opcode, LL/SC, remaining traps, real CPU/cache timing, 64-bit address translation/privilege checks |
| COP0 and TLB | 32 entries, read/write/probe, Random/Wired routing, Count every two nominal steps, Compare IP7 and clear; basic refill, CP0 masks, EPC/ERET | Exact register masks/widths, XTLB and nested/error exceptions, watch registers, real cycle timing |
| Exceptions and COP1 | New CPU exception path for address errors, syscall/break, overflow and CU1-disabled COP1 plus all four FP load/store opcodes; branch delay EPC/CE tested | Full FPU exception flags, denormal/NaN and directed rounding, remaining MIPS trap/reserved/bus exceptions |
| Shared RDRAM and Expansion Pak | Always 8 MiB. CPU mapped and uncached aliases, distinct upper/lower banks, SI and PI transfer to upper bank, SP/AI upper-bank paths, RDP upper-bank render and texture memory, VI read, packed hidden bits | RDRAM device/timing register accuracy, bus arbitration and cache effects; full hidden coverage/dz hardware meaning |
| IPL/PIF/CIC | Executes user-supplied real IPL3 through a functional PIF IPL2 boundary. Fixed X105 initialized-RI memory-capacity word at 0x3f0, observed guest stores 0x318. X105 30-nibble challenge response via SI verified with original test vector | Full authentic PIF ROM/serial handshake, all CIC families and region/version state, NMI/reset |
| MI_MODE / MI version / all six IRQ sources | New mode readback and set/clear masks incl DP acknowledgement; existing MI version, SI/AI/VI/PI/SP/DP masks and IP2; timer IP7 and DD IP3 | Real RCP event order/latency and interface test-mode bus effects |
| RSP scalar/vector and DMA | Existing interpreter, SP DMEM/IMEM, unaligned access/wrap, vector arithmetic/accumulators/flags, XBUS task fixture | Whole-instruction differential and microcode compatibility, accurate vector/scalar hazards, dynarec/performance |
| RDP and DPC | 64-bit word fetch FIFO; 4–22-word packets, START/END validity, partial packet retention and FREEZE/resume; all triangle packet variants, texture rectangles/flip, fill, tile/block/TLUT loads, shading, approximate texture/combiner/depth/blend/coverage, sync | Actual fixed-point quantization, TMEM banks/swizzle/DXT/TLUT accuracy, YUV/keying/convert, mip/LOD/perspective, native compressed Z/dz, AA/coverage/blender/dither/VI framebuffer effects, exact DP timing and counters, Vulkan frontend |
| VI | Register decoding, stride/scale, nominal interrupt/field cadence, serrate parity, point RGBA5551/8888 scanout, tested 480-field assembly and complete-frame latch | Exact VI filters, leap timing, mid-field writes, origin/field synchronization on retail software, physical LCD |
| AI / PI / SI / RI | Existing nominal DMA, AI queues/rate, SI Joybus and storage, PI cartridge and DD buffers incl new sequencer RAM DMA; RI functional boot state | Accurate bus/timing/arbitration, DMA misalignment quirks, RDRAM hardware register calibration, physical audio/input |
| 64DD | Original US IPL3 reaches guest UI rendering and real ASIC commands/sector probe; original disk launcher handoff fixture reaches all five cartridge application entries | Complete IPL disk read/recognition/boot, physical-format geometry, commands/timing/RTC writes, full end-to-end boot |
| Hardware frontend | Standalone host test executable, exact logical 320x240 2x and 640x480 input latch | Game loop and physical RG DS LCD, sound output, input, real-time evaluation; no OTA |

## Explicit regressions from the linked guide

- **Namco Museum / Super Mario 64, and Ocarina of Time:** CU1 gating was
  missing. Added exception 11 with CE=1 before any COP1 or LWC1/LDC1/SWC1/SDC1
  effects, including branch-delay preservation; tests now pass. This is not a
  claim that these other games were played.
- **Ocarina of Time timer:** original Compare pending flag is cleared by write;
  new regression verifies equality on the second nominal CPU step and IP7.
- **Mario Kart 64 EEPROM:** existing tests verify PIF channel 4 identification
  and 4/16-Kbit block boundaries. No Mario Kart retail test done.
- **F-Zero X 64DD:** the guide describes a problem with absent drive status; our
  fantasy console keeps the drive fitted. Do not change the absent-bus
  response to a title-specific constant or claim F-Zero works. The authentic
  ASIC status/command/DMA implementation still needs complete drive validation.
- **Paper Mario DIVU:** added regression for a sign-extended input 0xffffffff
  dividing by 2, with quotient 0x7fffffff and remainder 1.
- **Banjo-Tooie X105 challenge:** implemented mathematical response for PIF
  control 2 using the published [X-Scale state machine](https://www.emutalk.net/threads/n64-pif-cic-nus-6105-algorithm-finally-reversed.53217/).
  Tested original all-zero challenge over SI. No game-specific bypass.
- **Banjo freeze:** the host now retains packet data across partial DPC DMA
  and defers execution under freeze; the fixture thaws explicitly. No hack to
  disable requested freezing; actual asynchronous FIFO and status timing
  remain a hardware verification gate.
- **Rogue Squadron serrate:** parity rollover and complementary-field fixture
  verified. Actual title image and retail-mode expanded output are still not
  passing acceptance.

## Expanded viewport contract

Both 2D and 3D must render the *actual* submitted primitives beyond their
original RDP scissor into a separate centered output surface. Native RAM
continues to obey original clipping, so expanding a view never overwrites
neighboring guest buffers or textures. The reference fixture covers real
texture-rect pixels and shaded triangle pixels outside scissor, tests
Expansion Pak framebuffer addresses, verifies byte-exact 2x, and verifies
that the 320x240 logical extent is not derived from a 237-line VI timing
window. Uses native 640x480 for interlaced complementary field draws.
The latch retains the last complete frame through partial renders, and does
not replace it with a frame consisting solely of a black raw fill. Black
produced by actual guest shading/texturing remains visible and diagnostically
counted; do not conceal emulation bugs by inventing content.

This can recover only primitives that survived RSP or CPU viewport clipping.
It cannot expose geometry or sprites already discarded by game software or
RSP microcode; that requires upstream projection/viewport work. The current
automatic shadow selection supports logical-size targets and narrower
centered targets that match the current VI stride. Noninterlaced native
framebuffers wider than 320 cannot be represented without reprojecting their
geometry; no stretching/cropping fallback is supplied. Complete coverage is
a strict requirement rather than invented pixels. None of the retail traces
proves genuinely expanded 2D/3D gameplay or absence of black transition frames
on the physical device.

## Reproducible validation

```sh
c++ -std=c++17 -O2 -Wall -Wextra -Werror fresh64.cpp -o fresh64
./fresh64 smoke.ppm
c++ -std=c++17 -O2 -Wall -Wextra -Werror rdp_reference_test.cpp -o rdp_reference_test
./rdp_reference_test
python3 make_launcher_ndd.py Michael64_Launcher.ndd
./fresh64 --test-dd-handoff private_ipl.n64 Michael64_Launcher.ndd private_game.z64 500000000
./fresh64 --trace-dd private_ipl.n64 Michael64_Launcher.ndd private_game.z64 1000000000
```

The first two commands are original fixtures. The handoff command isolates
the NDD guest launcher by injecting its original payload, not by running the
actual IPL disk load. Only the --trace-dd command runs authentic disk IPL3
and IPL application. Instruction-limit exits are not gameplay passes. Counts
below are measured host diagnostic execution, not RG DS frames per second.
No ROMs, IPLs or rendered commercial imagery are delivered in Git.

### Final source retest: 500 million guest steps per cartridge

All five passed guest IPL3 and reached cartridge application with the DD
still attached and osMemSize equal to 8,388,608 bytes. All five reached the
requested 500M diagnostic instruction limit with no host exception;
**none passed gameplay acceptance**.

| Game | IPL3 application entry step | RDP triangles | Rectangles | Texture loads | Complete accepted candidates |
|---|---:|---:|---:|---:|---:|
| Super Mario 64 | 5,876,370 | 66,968 | 340 | 328 | 80 |
| GoldenEye 007 | 5,905,064 | 888 | 19,809 | 20,067 | 0 |
| Star Wars: Rogue Squadron | 5,875,863 | 0 | 197 | 70 | 0 |
| Star Wars: Shadows of the Empire | 6,049,357 | 0 | 53,035 | 1,240 | 0 |
| Conker's Bad Fur Day | 7,326,527 | 0 | 0 | 0 | 0 |

Mario's last 640x480 candidate had 56,584 nonblack pixels; no scene accuracy
or interactive gameplay was established. Shadows produced 85 complete raw
black clears which were correctly held rather than published; no valid game
scene was shown. GoldenEye and Rogue issue rendering but not a complete
accepted expanded surface in this run. Conker still waits at its application
despite reporting exactly 8 MiB and completing IPL3; no retail RDP primitives.
The authentic IPL at 500M steps rendered 109,006 triangles and 10,333
rectangles, made 9,957 texture loads, completed 132 DP full-syncs and
produced 128 accepted complete 640x480 candidates. Its last candidate had
307,200 nonblack pixels. It issued real drive commands and reached the LBA
12 probe but did not load/enter the NDD launcher. The preceding build before
the final clear-only policy also reached 1B authentic IPL guest steps (197,501
triangles, 25,599 rects, 25,659 loads, 291 syncs, 287 complete candidates),
still in IPL application, not disk boot.

Host regression: original 76,800-pixel frame was byte-identical to the
previous checkpoint; all original controller, transfer pak, saves, RTC,
Linux input, VI, AI, SP and RSP tests passed, plus the independent reference
renderer, actual DPC FIFO/VI-selected viewport, Expansion Pak, exception,
X105 challenge and DD sector/sequence-RAM DMA tests. UBSan is included in CI.
Local EGL/GLES headers and physical RG DS device were unavailable; GPU
fill backend CI remains a separate verification. No OTA or full-speed claim.

### Subsequent presentation-mode regression check (2026-12-18)

A new original fixture reproduced "Stale 240p surface accepted after 480i
mode switch" on the preceding source. Shadow allocation and presentation
now identify the entire source layout (address, stride, height, pixel size
and progressive/interlaced logical canvas). Reusing a framebuffer address
in another mode invalidates incompatible coverage and depth; unsupported
layouts cannot keep writing into a stale shadow. The latest committed LCD
image remains latched until a compatible complete candidate arrives.
Distinct targets with the same DP FullSync serial can be presented;
repeated delivery of the same target is suppressed.

The original failing fixture now passes, including the 16/32-bit switch,
holding the preceding committed image and rejecting an invalidated surface.
The complete local host suite and the updated CPU/renderer UBSan builds
passed. The original smoke image was byte-identical (SHA-256
62ad56bfecb6517a9c824ba0aaa792639743defa73c5ace2074d704c5db8e135).

All five 500M isolated cartridge traces and the authentic 500M IPL trace
were repeated on the fixed source: all reached their diagnostic step
limits and reproduced exactly the preceding table's rendering counts,
application entry steps, accepted candidates and nonblack totals. Shadows
again held 85 clear-only candidates; the authentic IPL again accepted 128
candidates and stopped before NDD boot. No retail title is gameplay-verified.
This fixes mode-identity handling, not the outstanding projection, RDP/RSP,
DD boot, or real-device speed limitations.
