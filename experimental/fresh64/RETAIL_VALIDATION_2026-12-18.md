# Michael64 retail compatibility checkpoint — 2026-12-18

This is a development checkpoint, not a game compatibility or release certificate.
All five user-supplied ZIPs passed archive integrity checks and held a big-endian
N64 cartridge. No cartridge data or IPL binary is included in this repository.
The test uses the existing bounded direct-entry diagnostic, **not** an emulated
CIC/PIF/IPL boot. The requested test set was expanded from three to five US games.

| Cartridge | Original stop (guest steps) | Updated bounded diagnostic (100,000,000 guest steps) |
|---|---|---|
| Super Mario 64 | 115,055 — unsupported COP1 transfer | Limit reached; repeated idle PC; not playable |
| GoldenEye 007 | 125,537 — unsupported CP0 register | Limit reached; repeated idle PC; not playable |
| Rogue Squadron | 15 — CACHE opcode | Limit reached after observed RSP-to-RDP submission and 6-bit command decode fix; not playable |
| Shadows of the Empire | 14 — SLTIU | Limit reached; repetitive guest execution; not playable |
| Conker's Bad Fur Day | 57,381 — unsupported CP0 register | Limit reached; repeated idle PC; not playable |

## Shared changes

- R4300 interpreter: added integer arithmetic/branch/merge/doubleword ops,
  CP0 startup register handling, nominal Count/Compare, TLB translation and refill,
  coherent-memory CACHE semantics, and a bounded normal-value COP1 subset.
  Full exception, FPU status/rounding, segmentation and cycle timing are unfinished.
- Nominal VI current/field advancement and interrupt acknowledgement. No claim of
  measured console timing, calibrated HSync leap timing or panel scanout.
- RDP six-bit opcode decoding, synchronization and color/state payloads. Draws
  beyond the existing integer-fill path remain unsupported; no skipped triangles
  count as successful rendering.
- Audited 4-Kbit Rogue Squadron and 16-Kbit Conker EEPROM board profiles.
- Controller adapter: RG DS built-in port 1 reserved; evdev snapshots feed
  Joybus/SI; independent duplicate button sources, right-stick C buttons, hotplug
  clearing, and Rumble Pak motor forwarding. Select emits a latched GS event out
  of band; an actual GameShark code evaluator is still needed.
- RDRAM aligned word read uses a byte-safe memcpy/byte-swap on little-endian
  hosts, compared with a shift-based reference using `bench_cpu.cpp`.

## Reproduction and limitations

Build: `c++ -std=c++17 -O2 -Wall -Wextra -Werror fresh64.cpp -o fresh64`.
Use `./fresh64 --trace-rom /private/path/game.z64 100000000` for each legally
obtained local dump. The diagnostic prints either a failure or the final PC and
recent history; a step-limit exit is NOT a gameplay pass. No ROMs belong in Git.

For RG DS physical-input diagnostics, use `./fresh64 --trace-rgds /private/path/game.z64 100000000 /dev/input`.
This connects the live evdev adapter, but is NOT a playable frontend.

CPU and RSP UBSan, all existing host unit tests, new startup and VI tests,
mocked Linux evdev-to-PIF packets and real kernel ioctl-shaped rumble events,
and the independent 640x480 pixel reference passed locally. GLES build requires
EGL/GLES development headers not present on this host; physical RG DS tests,
actual GPU speed, no-frameskip gameplay and real expanded scene rendering remain open.

Synthetic CPU read+ALU loop benchmark, five warm local repetitions, 20M guest
instructions each: median 72.23M instructions/s reference, 78.97M optimized
(~9.34% improvement). Same interpreter and benchmark with/without the load-path
compile switch. This is x86 host throughput, not RG DS gameplay speed.

Build both benchmark variants using:
```
c++ -std=c++17 -O2 -Wall -Wextra -Werror -DFRESH64_REFERENCE_READ bench_cpu.cpp -o bench-reference
c++ -std=c++17 -O2 -Wall -Wextra -Werror bench_cpu.cpp -o bench-fast
```

Primary next gates: genuine boot handoff, resolve repeated idle/wait loops,
complete hardware timing and textured/depth/blended RDP rendering, full game
input/save/AI testing, and real 320x240 scene coverage at exact 2x output.
