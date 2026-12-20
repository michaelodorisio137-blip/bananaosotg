# Michael64 experimental ARM64 CPU blocks

The RG DS CPU is ARM64. The first recompiler emits native AArch64 for
straight-line, nontrapping GPR instructions in these families:
nontrapping add/subtract, bitwise operations, immediate shifts and LUI.
Each block has 4–24 guest instructions and recognizes no titles. Control
flow, memory, RSP and peripherals stay on the existing interpreter.

Run only inside the existing scheduler's quiet window, within a single
direct-mapped RDRAM page, never across an interrupt or device event or
while a graphics write overlaps the instruction bytes. Recheck the exact
guest bytes before reusing a block, including after CPU writes and DMA.
Allocate code writable, then switch to read/execute before jumping.
The cache is bounded and allocation failure stays on the interpreter.

Development opt-in on ARM64 Linux: `MICHAEL64_CPU=arm64-blocks`.
The default is unchanged. CPU-log counters report the number of guest
instructions that actually ran through compiled blocks.

`test_arm64_blocks.cpp` checks 2,048 randomized blocks against the
existing interpreter. The host-generated A64 bytes were also run under
Unicorn. The ARM64 CI job builds and runs the actual cache and scheduler
path under QEMU. That is correctness evidence, not a handheld speed
measurement. Measure the compiled-instruction share during real games
before expanding opcode coverage or changing the default.

## Second development pass (pre-OTA 19, unreleased)

The recompiler also handles ordinary BEQ/BNE/BLEZ/BGTZ and J, exiting
before the delay slot. It can execute byte/halfword/word loads and stores
to direct cached/uncached RDRAM if runtime address and alignment checks
pass. A store ends the block so code after a possible self-modification
is not reused. MMIO, other virtual addresses, faults, pending GPU work,
and LL/SC reservations use the ordinary guest memory path.

Use `MICHAEL64_PROFILE=1` in addition to the optional dynarec selection.
The log shows actual nominal emulation percentage, display/swap, audio
queue and wait, pacing, OpenGL and resolve, and RSP work batched while
the CPU is idle. Remaining guest work includes the CPU, individually
clocked RSP work, software rasterization, and device service. The RSP
batch measurement is a subset, not a complete RSP total. Profiling adds
clock reads; compare against the non-profile build for absolute speed.
Test the same scene and frame settings on the physical RG DS before
claiming a speed gain. The viewport, 64DD boot, and default interpreter
selection are intentionally unchanged.


## Original 64DD intro (development)

Quiet CPU scheduling and ARM64 blocks can now run in the original 64DD
application after it has observed an empty drive. This is the same executable,
frames, disk state, and Start gate, not an accelerated or cut-down animation.
Cold firmware bootstrap and mounted-media handoff stay on the existing
single-step path; nothing skips those transitions. Michael64's standalone
64DD Library also gets the ARM64 default. No other emulator is affected.

## Device-event batching (development)

The audio interface still fetches PCM on exactly the same 64-cycle boundaries
or explicit MMIO reads. For every queued word, the scheduler calculates the
first boundary that can fetch it instead of checking all earlier boundaries.
Idle CPU dispatch and reusable ARM64 blocks may now extend to that point,
the next VI or Compare event, or the next controller poll. SP register
writes, interrupts and DMA still retain their existing boundaries.
`FRESH64_REFERENCE_AI_POLL` retains the old periodic polling path for A/B.

A local Super Mario 64 run through 2.1 billion guest cycles produced the
same 499 accepted frames, 480,373 nonzero stereo pairs, input counters and
video/audio/RDRAM/register fingerprints. On one host CPU comparison,
wall time was 24.286 s before and 20.838 s after (14.2% less). The dedicated
NTSC/PAL/MPAL test preserved exact PCM emission cycles and AI interrupts
across rate changes, MMIO reads, and enable/disable. These are development
measurements, not a physical RG DS speed result.

## Native loop links

Nontrapping integer delay slots can now be emitted with ordinary branches.
The branch comparison still occurs before its delay slot. A hot back-edge
to the current all-register block links back inside native code, using
the scheduler's guest-cycle budget. Other branch targets, MMIO, branch
delay slots with side effects, and mixed register/memory loops continue
through the normal dispatcher. Executable cache contents are checked
against current guest bytes before a block can start.

Set `MICHAEL64_DISABLE_CHAIN=1` for a control run with the earlier JIT.
Synthetic checks test taken and untaken paths, short event budgets,
guest clock progression, and a rewritten delay slot. Coverage and
throughput on the physical RG DS must be measured separately.

## Additional CPU and RSP coverage

The native block emitter can retire JAL, signed BLTZ/BGEZ and the
reference core's coherent CACHE no-op. JAL's link becomes visible before
the separately dispatched delay slot; likely/linking REGIMM variants and
faulting operations remain interpreted. New assertions cover taken and
untaken paths and reading the JAL link in its delay slot.

Non-wrapping RSP DMEM halfword/word stores use byte-swapped native
stores. Aligned eight- and sixteen-byte vector transfers use NEON
lane-byte reversal on ARM64; wrapped, partial, and unusual vector
encodings keep existing reference semantics. The ARM64 RSP corpus is
included in the CI job. Timing and device-event scheduling are unchanged.
