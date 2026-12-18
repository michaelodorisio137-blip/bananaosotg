# Michael64 RSP implementation and release gates

The emulated RSP executes the instruction stream supplied by the game. The
cartridge is not patched and no task is replaced with a title-specific shortcut.
SP memory and DMA are kept separate from the scalar/vector executor and from
the RDP, so timing and faster implementations can be tested against the same
functional behavior.

Implemented in the interpreter:
- 32-bit scalar control flow and delay slots, 12-bit IMEM PC wrapping, big-endian
  DMEM loads/stores including unaligned and wrapping addresses, COP0 SP/DPC and
  COP2 vector/control transfers, BREAK and single-step.
- Eight-lane vector math, element broadcasts, 48-bit accumulators, carry,
  compare and clip flags, integer reciprocal/reciprocal-square-root ROMs and
  paired high/low operations, vector loads/stores including packed and
  transposed transfers. Unit tests cover representative cases and edge values;
  this is not an exhaustive instruction/hardware equivalence claim.
- A guest-originated IMEM program uploads and executes; its DPC commands read
  the display list from SP DMEM on XBUS and write a golden 320×240 frame.
  SP BREAK and DP FullSync interrupt acknowledgments are tested.

Reference sources: [SGI RSP Programmer's Guide](https://ultra64.ca/files/documentation/silicon-graphics/SGI_Nintendo_64_RSP_Programmers_Guide.pdf),
[N64brew RSP core observations](https://n64brew.dev/wiki/Reality_Signal_Processor/CPU_Core),
and [hardware-facing N64 SystemTest RSP cases](https://github.com/lemmy-64/n64-systemtest/tree/main/src/tests/rsp).
The implementation is independent; system tests and the guide document the
observed wire formats, flags, and arithmetic. No ROM or commercial microcode
is included.

Still open before release: instruction-by-instruction hardware differential
runs, illegal/undocumented encodings and corner cases, simultaneous scalar/vector
issue and accurate hazards, DMA contention and interrupt ordering, and memory
profiling on the RG DS. The 2:3 clock adapter is nominal, not calibrated.
RDP execution now has variable-length triangle decoding, shaded/textured
reference rasterization, rectangle/TMEM and approximate depth, blending and
hidden coverage bits. See [the current audit](N64DOCS_AUDIT.md); exact RDP
hardware equivalence, GPU acceleration and pre-RSP viewport expansion remain
open.
Correct RSP execution alone does not make retail games boot or reach full speed.
