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
