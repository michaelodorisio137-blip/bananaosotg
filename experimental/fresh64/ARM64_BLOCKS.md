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
