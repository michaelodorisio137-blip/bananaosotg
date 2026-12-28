# MikeOS 28.59 – Wario Land 1 speed and release performance check

Build from the exact verified 28.58 firmware and corresponding source.
Wario Land 1 island: a certified stable DMG main-map state (state 2,
normal palette) can compose the authored island and native LCD directly.
Fades and other modes still follow the ordinary scanline path. The map
compositor skips tile spans wholly replaced by native LCD; water and map
data still come from the current raster's verified game state.

Gameplay: decode one validated eight-pixel tile span at a time; preserve
DMG palette, CGB attributes and unproved-span rejection. When the
dedicated frame is complete and generic discovery is inactive, composite
from the captured side pixels directly. The existing WL3 span renderer
is unchanged. No change to guest clock or game state.

Actual authorized WL1 replay: 6,500 frames; all 6,500 expanded frame
hashes and raw LCD rolling digest cdce3f8455e2c2aa match 28.58.
1,423 authenticated island frames; 407 moving frames unchanged.
Median host per-frame emulation+composition CPU 2.027→1.215ms map,
2.511→1.713ms gameplay, with no material regression in other phases
within the repeatability tolerance. Actual physical speed is unverified.
Independent synthetic WL1 span proof: 1,243,600 exact valid pixels,
87,600 rejected samples; independent map test: 1,382,400 pixels including
direct LCD and water. WL3's previous retail replay validated 4,799 exact
native and expanded frame digests before separating the unchanged WL3
span implementation from the new WL1 function.

Performance release gate: compare deterministic actual-ROM replay
traces from the *previous packaged build* and candidate.
`python3 performance-gate.py baseline.log candidate.log --require-improvement map --require-improvement gameplay`
Reject any changed frame identity, scene proof, or expanded hash;
check matched median and 95th-percentile CPU cost for every phase,
using 10% noise guard and requiring at least 10% lower median for a
targeted optimization. Re-run pinned benchmark if measurements fluctuate.
Native digest equality is checked separately by the replay harness.
For actual handheld performance, collect ≥10s of the existing
explicitly approved private speed-probe windows in one mode and run
`python3 performance-gate.py --device windows.jsonl`, requiring ≥99%
native target FPS and ≤1% late frames. Never claim full handheld speed
from host CPU measurements. CI self-tests the checker and synthetic
renderer tests. Actual ROMs, state, screenshots and game audio are not
included in this public source recipe.
