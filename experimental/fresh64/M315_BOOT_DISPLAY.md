# Michael64 3.0.15 development: authentic boot, display and Joybus

December 18, 2026. This is a development source checkpoint, NOT an OTA or a
gameplay compatibility certificate. The published installation remains 3.0.14.1.

## Implemented and verified
- Disk media: correct system-area byte 0x05 from unformatted type 6 (0x06)
  to formatted type 6 (0x16). The original region-free US IPL now executes
  its own disk-loading code, reads the M64B disk, and reaches the original
  launcher payload in guest RDRAM; the virtual slot reset starts the selected
  genuine cartridge IPL3. No injection of the launcher. The 64DD remains attached
  and 8 MiB remains available. Functional PIF IPL2/CIC bootstrap, not original PIF ROM.
  Disk layout reference: https://github.com/LuigiBlood/64dd/wiki/Formatting-Process
  Original launcher generator creates exactly 64931840 bytes, SHA-256
  6710e0711b29eba264816cea7a309f1f28561b904b56f933303ff074a14c74e4.
- RDP: preserve coverage across multiple FullSync lists until a complete snapshot
  is consumed by VI, rather than erasing coverage at each FullSync. Render
  oversized progressive 4:3 sources directly to 320x240 with a centered uniform
  coordinate transform for 2D rectangles and 3D triangles, independently of
  ordinary native RDRAM writes and scissor. Exact 2x output remains; interlaced
  fields use the separate 480-line path. Original 440x330 fixture verifies
  direct projected triangles and textured rectangles and unchanged native scissor.
  This is software reference rasterization, not a complete GPU RDP nor a solution
  to geometry that was already clipped before the RDP.
- Black transition policy: never accept a fully black completed candidate.
  Hold previous nonblack image on raw clears and authored black fades, including
  the end of the IPL. This deliberately affects intentional black fades under
  the no-black-frame requirement. A held frame is NOT continued gameplay.
- Joybus: separate SI write channel configuration from SI read execution; repeated
  reads now refresh inputs, correctly update unplug/replug status and do not abort
  on malformed buffers. The trailing length byte followed by the 0xfe terminator
  in actual Controller Pak requests is handled. All four ports and cartridge
  channel remain bounded. Added isolated fixtures for the observed request and
  repeated reads, as well as existing device/evdev tests.

## Reproducible host test
With the user's private 64DD IPL and cartridge files (not checked into the repo):
```sh
python3 make_launcher_ndd.py launcher.ndd
c++ -std=c++17 -O2 -frounding-math -Wall -Wextra -Werror -DFRESH64_RGDS fresh64.cpp -ldl -o fresh64
./fresh64 --trace-dd-pad /private/ipl.n64 launcher.ndd /private/cartridge.z64 1000000000
```
The new --trace-dd-pad diagnostic connects a virtual pad with a Controller Pak
on port 1, then generates identical periodic Start/A test pulses after cartridge
entry on every ROM. This is not physical controller input or proof of playability.
All five reached the one-billion-instruction limit with no host exception.
All reached original IPL application at 3739870, NDD launcher at 181328212,
cartridge IPL3 at 181328216. IPL presented 24 nonblack frames with two black
frames withheld. Table counts are accepted LCD candidates, not FPS.

| Cartridge | Cartridge application entry (step) | Accepted cartridge candidates | Status |
| --- | ---: | ---: | --- |
| Super Mario 64 | 187204582 | 156 | content and gameplay not verified |
| GoldenEye 007 | 187233276 | 267 | no former PIF abort; projected 440-wide mode; content not verified |
| Star Wars: Shadows of the Empire | 187377569 | 204 | content and gameplay not verified |
| Star Wars: Rogue Squadron | 187204075 | 0 | no former PIF abort; first cartridge image still absent |
| Conker's Bad Fur Day | 188654739 | 0 | first cartridge image still absent |

Host tests: all 17 standalone fixture executables, integrated CPU/RSP/RDP/
SI/AI/PI/VI/black transitions, and SDL2 dummy video/audio test pass. Integrated
golden frame is byte-identical (SHA-256
62ad56bfecb6517a9c824ba0aaa792639743defa73c5ace2074d704c5db8e135).
No private ROM, IPL, game imagery, or binary disk is committed.

## Release gate remains closed
Two cartridges still have no accepted game frame; three generate candidates but
their visual correctness, controls during gameplay, and full-speed RG DS performance
have not been established. Remaining RDP/RSP/CPU hardware behavior and timing,
GPU rendering, actual pre-clipped 2D/3D coverage, physical controller/rumble,
full DD hardware, actual Wave Race regression (ROM not among the five inputs),
and physical display/audio performance remain unverified. Do not call a held
IPL image seamless gameplay, and do not publish a 3.0.15 OTA on this evidence.
