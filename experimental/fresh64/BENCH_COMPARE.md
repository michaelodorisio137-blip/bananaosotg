# Matched Michael64 boot and startup benchmark

Use the same device, firmware, renderer mode, power mode and user-owned
unpacked IPL/cartridge files for both builds. This is an unpaced emulator
core benchmark, not an in-game FPS measurement, and does not include the
RG DS panels, vsync, or audio buffering. Use the shipping fullscreen app
to measure those separately. No files are sent or game saves changed.

Build `bench_dd_boot.cpp` from each source tree, using the same compiler
and flags. For example, from the repository root:

    g++ -std=c++17 -O3 -frounding-math -DFRESH64_RGDS \
      experimental/fresh64/bench_dd_boot.cpp -ldl -Wl,--wrap=time -o bench_dd_boot

Each build must include the split-profile benchmark support introduced by
commit `b08a1b9`. The baseline for isolating the RSP instruction change is
`47ae991`; the candidate is `0e3caed`. Both include the same profiling
support. Use real hardware mode on the RG DS:

    python3 experimental/fresh64/bench_compare.py /path/to/baseline \
      /path/to/candidate /path/to/ipl.n64 /path/to/mario.z64 --renderer hardware

The runner rejects GPU fallback in hardware or GLES mode, mismatched boot
and cartridge replay outputs, and a failed Start handoff. It discards a
warm-up pair and alternates which build runs first. The emulation percent
compares fixed guest cycles with elapsed wall time; the paired speedup uses
the median of individual baseline/candidate time ratios. Unlike presented
frames per second, 100% means emulated time advances at real time.

Interpret native RG DS readings only as RG DS results; Mesa GLES or
software results on a desktop validate the method, not handheld speed.
