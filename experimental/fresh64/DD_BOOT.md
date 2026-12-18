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
720d21886e859cdbedcbba596b77a7c78fcce8250ed5f9156879c71e02a5b6a2.
The read-only disk uses a synthetic defect map, redundant system data, a
custom M64B disk identifier, and original guest MIPS code. A Michael64-only
doorbell requests the reset/handoff; not a physical 64DD compatible loader.
Only type-6 logical US NDD is implemented. The drive's geometry, timing,
reserved block errors and command set are partial; disk writes and RTC writes
are not implemented. No host-side bypass is used by --trace-dd.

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
  Intentional guest-authored black remains valid. It does not reconstruct
  interlaced fields, infer scene validity, or promise motion while waiting.
  It is a tested presentation primitive, not yet integrated with physical
  RG DS LCD scanout or the real 64DD-to-cartridge path.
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
[N64DOCS_AUDIT.md](N64DOCS_AUDIT.md). Full IPL-mediated launcher load remains
a separate acceptance gate.
