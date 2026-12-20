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

## Linked shade → compose → SDL

The original GLES fragment shader writes a shared shader-storage buffer in a
uniform two-word layout. The resident compositor bins spans into 32-pixel tiles and consumes that GPU buffer
directly, in draw order, without mapping or bulk CPU resolve of fragments.
Native dyadic shade and depth interpolation use checked fixed-point rows
where needed. Texture/color boundary cases use a bounded queue of fragment
indices for exact reference correction, not a download of the shading
buffer. An overflow or unresolved precision flag falls back rather than
presenting incorrect pixels. Scene-wide snapshots and verdict reads in the
correctness probe are diagnostics, not part of the intended GPU pipeline.

All six sampled live empty-drive frames resolved with no color repairs;
all six sampled Mario title-sequence batches matched using 207 sparse
corrections per batch (832 bytes of precision metadata). The offscreen SDL window also exercises actual
GPU shading and composition without any intermediate CPU transfer. The
running game still uses the shipped path: native color/depth/coverage
ownership across RDP/VI and guest accesses, expanded geometry and final
RG DS frontend selection must be integrated before release.

## First live native VI integration (development only)

`MICHAEL64_NATIVE_RESIDENT=1` enables the native RG DS test path on the
original 64DD screen after Start is available. It does not enable cartridge
rendering. The unchanged launcher does not set this variable. Native
RGBA5551 targets use physical, nonoverlapping color/depth ranges; buffers
are retained separately as VI alternates between them. A small ledger only
copies touched dirty words for RDRAM consumers and preserves hidden
coverage through CPU/DMA writes. A verified complete native clear can
replace stale GPU words without copying them and can seed the next GPU
draw without uploading the entire target. AArch64 register-only blocks
remain usable; memory operations fall through to the coherent interpreter
while a framebuffer is resident.

The actual Machine, VI and SDL GPU path replay to 660 million guest cycles
matched all 387 frame hashes and PCM, CPU, and native RDRAM hashes against
OTA 22. Of those, 87 fields went directly to SDL from the GPU. The native
window used 45 GPU-owned lists and about 1.17 MB of selective guest state
synchronization; none of that was used to copy a frame out for display.
These are Mesa host results, not RG DS speed results.

The same GPU resolve was also compared against real expanded Mario 64 draw
batches, including RGB, presence coverage and full precision depth. That
test does not manage the expanded frame's lifecycle. Expanded cartridge
surfaces still need a live owner across VI latching, pre/post draw state
and fallback, and both modes need a real RG DS run before claiming speed
or replacing the production renderer.

To reproduce the live VI differential without measuring the diagnostic reads:
```bash
c++ $CXXFLAGS bench_native_integration.cpp -ldl -Wl,--wrap=time -o /tmp/native-integration
export EGL_PLATFORM=surfaceless SDL_VIDEODRIVER=offscreen SDL_RENDER_DRIVER=opengles2
/tmp/native-integration /path/to/your/64dd-ipl.n64 0 1
/tmp/native-integration /path/to/your/64dd-ipl.n64 1 1
# Last argument 0 disables output digest reads for timing.
```

## Cartridge compact-plane integration

Enable `MICHAEL64_CART_RESIDENT=1` with GLES for the next guarded development
stage. Large supported progressive cartridge batches share a single resident
shade buffer across native and independent expanded color/depth/coverage
resolves. Both outputs are validated before committing anything to guest RAM
or the existing VI latch. The existing synchronous and threaded renderers
remain the fallback. Projected and interlaced layouts, aliasing targets,
precision overflow, and unsupported batches retain the reference route.

The new path still imports and reads back the two compact planes; its
`cartridgePlaneBytes` counter measures only those transfers, not command
packets or precision metadata. This removes per-fragment transfer and CPU
blend/depth resolution from accepted batches, but does not yet keep the
cartridge planes resident across VI/FullSync or enable direct cartridge
scanout. The existing no-border/black-frame policy remains in the latch.
Do not enable by default until hardware profiling and regression checks pass.

The synthetic cartridge test covers RAM, hidden bits, full-depth shadow,
both color formats, synchronous and threaded retirement, and the reset on a
previously presented sealed frame. It requires a real accepted GPU batch,
not a fallback. The scanout kernel also generates four exact 2x output
texels from one source sample rather than four shader invocations.

For qualification only, `MICHAEL64_CART_MIN_FRAGMENTS` can lower the
size gate (4096–2000000; default 250000). This permits exercising the new
path with real game lists without prematurely enabling it for small draws.
With a threshold of 4096, the local Mesa Super Mario 64 trace to 600 million
guest cycles accepted 82 dual-plane batches with zero precision fallback.
All 54 cartridge frame hashes, PCM, RAM, CPU state and guest timing matched
the OTA 22 comparison. The plane transfers were 201523200 bytes, so this
trace is a correctness result rather than evidence of a bandwidth win.

## Persistent cartridge planes and sparse coherence

The experimental cartridge path now retains six GPU state buffers (three
native, three expanded) in the same GLES context as the linked shade buffer.
A target is keyed by physical color/depth layout and format. Its exact CPU
mirror is compared to the next seed before drawing, so CPU/DMA writes,
software fallback, layout reuse and changes to hidden coverage cannot
silently reuse stale GPU state. Unchanged planes skip import. Whole clears,
consumed shadow coverage/depth resets, and independently uniform packed
fields (including native Z) are generated on the GPU. Other CPU modifications
are uploaded in 32-pixel tiles or as a full seed when that is cheaper.

The ordered compositor compares each finished tile with its input. A
bounded GPU delta queue returns only changed tiles and precision/lifecycle
metadata; independent CPU writes and the reference latch see the same
results. When the previous use of a plane was dense and the shade list
changed, the implementation can skip compaction and read the plane once.
No native/expanded result is committed until both resolve passes validate.
The exact patched shade result is cached in up to four bounded GPU buffers;
large packets use a separate scratch buffer.

This is persistent GPU storage with coherent CPU mirrors, not yet GPU-only
cartridge VI presentation. Native and expanded data still synchronize at
the end of accepted batches, but the full two-plane round trip is no longer
unconditional. The unchanged renderer remains the default.
`MICHAEL64_CART_RESIDENT=1` enables the experiment and
`MICHAEL64_CART_PERSISTENT=0` selects the previous full-plane method for
comparison. `MICHAEL64_CART_MIN_FRAGMENTS=4096` is for qualification.

The persistent test checks exact repeated frames (only 24 bytes of delta
headers and no surface upload), external native/expanded tile edits,
hidden coverage, consumed-frame reset, dense readback, uniform Z fill,
alternating shader-cache packets, both native formats, threaded and
synchronous execution, and the full-plane comparison route. Reported
`cartridgePlaneBytes` includes submitted state seeds and returned plane
data/metadata; it excludes shader packets and precision correction data.
These host Mesa checks do not establish RG DS hardware speed or zero-copy
LCD presentation.

## Deferred expanded ownership and direct cartridge scanout

Set `MICHAEL64_CART_RESIDENT=1 MICHAEL64_CART_DEFERRED=1` to exercise the
new deferred expanded plane (persistent mode only). Accepted shadow draws
read back a 16-byte lifecycle/precision status instead of a changed-tile
stream. The GPU retains RGB, coverage and full depth until a real software
dependency or layout change. A device-local transaction backup prevents a
rejected precision batch from committing partial shadow writes. Whole
progressive raw fills can also update the GPU-owned surface in place.
Native guest color/Z/hidden bits still use the exact synchronous coherence
path; this is not a fully GPU-owned RDRAM implementation.

FullSync saves an immutable packed 320x240 snapshot. Up to eight lazily
allocated snapshot slots are reference-counted across the active surface
and VI cache, independent of the mutable working state. A headless VI can
map only this packed RGB snapshot; a mandatory working read can supply the
same RGB without a second transfer when no draw intervened. With
`MICHAEL64_CART_DIRECT=1` and an SDL GLES context that can be shared, VI
instead emits a 640x480 integer-doubled GPU texture and hands it to SDL via
EGL/GL synchronization. The FPS HUD remains separate; pause/resume can
redraw the last published texture. CPU-rendered and interlaced frames
continue using the original latch. The 64DD Start gate remains unchanged.

Use the existing cartridge-resolve test for deferred metadata, immutable
snapshots, consumed-frame reset, full raw fill and CPU dependencies. The
`bench_resident_replay --display` test checks real shared-context blits,
HUD, cached VI selection and pause/resume against software pixels.
For a private cartridge/64DD regression through the real SDL display:

```bash
SDL_VIDEODRIVER=offscreen SDL_RENDER_DRIVER=opengles2 \
  EGL_PLATFORM=surfaceless ./replay --cart-display IPL NDD CART STEPS
```

That diagnostic deliberately reads display pixels for exact comparisons;
do not use its timing as a handheld performance measurement.
`cartridgeMetadataReads`, `cartridgeWorkingReads`,
`cartridgeSnapshots`, `cartridgeReadyReads`, `cartridgeCoalescedReads`,
`cartridgeGpuClears`, and `cartridgeDirectFrames` distinguish accepted
GPU draws from actual direct VI frames. `cartridgeBackupBytes` is device-local
copy traffic, not host readback. CPU fallback and native guest synchronization
still cost bandwidth; some workloads may transfer more in deferred mode, so
all new paths remain opt-in pending measurement on RG DS.

## Lazy native RDRAM ownership and persistent expanded targets

An additional guarded experiment is enabled with
`MICHAEL64_CART_RESIDENT=1 MICHAEL64_CART_DEFERRED=1 MICHAEL64_CART_NATIVE=1`.
The native compositor now returns only its precision status for accepted
progressive 320-wide lists. Up to three native packed color/Z planes retain
per-pixel CPU/GPU authority; explicit CPU, DMA, TMEM or diagnostic reads
synchronize relevant ranges, and host writes invalidate only their affected
fields. Adjacent reads share bounded, authority-preserving read-ahead.
Shared Z images transfer via a device-local masked copy rather than a
host round-trip, with ownership moved to the destination and hidden color
coverage left intact. Native whole-width raw fills, including Z clears,
are executed in place when a compatible resident allocation exists.
Separate native and shadow transaction backups preserve precision fallback.

Five expanded working slots are independently pinned by the current and
cached VI surfaces; switching progressive targets no longer requires
materializing the working RGB, depth or coverage. Full-width partial raw
rows and paired scissor edge saves/restores run on the GPU, retaining
coverage/depth rules and the immutable VI snapshot. Native-only eligible
320-wide offscreen batches can also stay resident. The shared display
option remains `MICHAEL64_CART_DIRECT=1`.

The lazy native mode currently retires draws synchronously on the guest
thread, so CPU/DMA coherence does not race the worker's RDRAM snapshot.
The original threaded renderer remains available without
`MICHAEL64_CART_NATIVE`. Non-320-wide, projected, interlaced, unsupported
shader/texture paths and true guest memory dependencies still use safe
fallbacks; this is not a full-speed hardware qualification.

The regression suite verifies exact partial CPU writes/hidden coverage,
read-ahead, two native color targets sharing Z, GPU raw Z fills, independent
native/shadow rollback buffers, GPU edge restoration and cached working
and ready surfaces. `cartridgeNativeGuestBytes` counts actual native
range readback, `cartridgeNativeMetadata` counts native precision status,
and `cartridgeNativeDepthCopies`, `cartridgeNativeGpuFills`,
`cartridgeGpuRowFills` and `cartridgeGpuEdgeRestores` count the new GPU
operations. `cartridgePlaneBytes` excludes device-local copies, shader
packet traffic and diagnostic display reads, so it must not be interpreted
as wall-clock FPS.

For feedback-heavy games, `MICHAEL64_CART_NATIVE=auto` adds a conservative
pressure guard. After 64 accepted batches, it falls back to the prior
compact native tiles (and re-enables the worker) if native guest reads
average over 256 KiB or 128 range maps per batch. This retains the expanded
GPU improvements and avoids repeatedly forcing high-frequency CPU/TMEM
feedback through lazy ownership. These are development thresholds, not
RG DS measured tuning. Use `1` to force the lazy native path during testing.

## Narrow dependency synchronization and reduced submit overhead

The resident compositor now uses the exact byte envelope of LOADBLOCK,
LOADTLUT and LOADTILE from the reference TMEM loader, rather than maximum
block/palette lengths. Unrelated texture loads no longer force pending
draws or resident readback. Strided LOADTILE still conservatively covers
the intervening bytes. Guest sampling that really depends on rendered RAM
continues to synchronize before reading.

Eligible untextured non-fill-cycle rectangles are now ordinary GPU draws
(including depth, blend and coverage). Native-only interlaced draws use
the compositor's existing per-row field selection. On an already resident
offscreen RGBA5551 color image, arbitrary clipped raw rectangles,
including alternating fill halfwords, update GPU color and hidden
coverage without native readback or per-pixel CPU rasterization.
Expanded field/offset layouts, raw shadow lifecycle and unsupported
layouts keep their existing exact paths.

The compositor uses one EGL binding across the native and expanded
transaction. Fixed-point shading planes are decoded once per draw, empty
resident seeds are not allocated, and exact untextured shade packets
avoid the sparse precision-status map. The precision correction path
still runs for uncertain texture and interpolated color results.
`MICHAEL64_CART_MIN_FRAGMENTS` may be set as low as 64 for controlled
small-list experiments; the default and 4096-fragment regression profile
are unchanged. These changes do not establish Mali GPU throughput or
remove the legacy path for unsupported attachments.

In auto native mode the map-pressure guard now also checks real CPU and
TMEM dependencies between batches. A burst of at least 512 maps averaging
over 16 per accepted list retires lazy ownership early; this prevents
small-read workloads from issuing thousands of synchronous mappings before
the 64-list window closes. Forced native mode remains unchanged for A/B.
