# Michael64 fresh core
Independent C++17 implementation. No ROM, IPL, BIOS, or code from the existing
emulator is included. This branch does not build or publish an OTA.

```sh
c++ -std=c++17 -O2 -Wall -Wextra -Werror -frounding-math fresh64.cpp -o fresh64
./fresh64 smoke.ppm
```

Original synthetic cartridge and RSP programs exercise big-endian guest
execution, device DMA, interrupt handling and all 76,800 pixels of an RDP
fill/scissor frame. Additional original fixtures verify shaded/textured native
RDP primitives, extended scissor rasterization, 8 MiB RDRAM, COP1 exceptions,
X105 PIF challenge and exact presentation. The standalone host diagnostic
runs original retail IPL3 code, not a real-time game frontend. See the
[current documentation audit and five-cartridge retest](N64DOCS_AUDIT.md)
for actual evidence, limitations and the next compatibility gates.
See the [RG DS handheld test and menu](M316_HANDHELD.md) for physical
gameplay reports and host regression measurements.

## OpenGL ES 3.1 game renderer

The standalone handheld build has a [batched compute renderer](M315_OPENGL.md).
It runs on the cartridge path through `--rgds-dd` and the scripted
`--check-dd-pad` diagnostic. The handheld frontend defaults to `hardware`.
The diagnostic defaults to `auto`. Both reject software GL implementations.
Use `MICHAEL64_RENDERER=gles` for host shader tests or `software` for the CPU
reference. The handheld build resolves EGL and GLES at runtime.

## Legacy OpenGL ES 3 fill test

The optional GLES backend executes the same guest RDP fill/scissor commands as
the CPU reference. It uses an EGL pbuffer and offscreen RGBA8 framebuffer.
No Vulkan code is used. A single readback per pending batch reconciles exact
guest framebuffer bytes with RDRAM, preserving bytes outside the draw mask.

```sh
c++ -std=c++17 -O2 -Wall -Wextra -Werror -DFRESH64_GLES fresh64.cpp -lEGL -lGLESv2 -o fresh64-gles
EGL_PLATFORM=surfaceless ./fresh64-gles --gles gles.ppm
cmp smoke.ppm gles.ppm
```

CI runs this with Mesa llvmpipe and checks the full frame, both fill halfwords,
and untouched pixels. The separate `-DFRESH64_GLES` fixture only tests fills.
Use the handheld build above to exercise the compute renderer.

## Joybus and game storage

The original guest fixture runs four-port input polling through queued SI DMA.
A second fixture tests MI masking and pending interrupts, guest CP0 exception
entry and ERET, and correct replay across a branch delay slot. The current
instruction-based SI delay is a functional approximation, not calibrated
against real N64 timing.

- Controller Pak supports checksummed 32-byte reads/writes and persistent
  per-port images. A missing image starts blank; formatting is not emulated
  by the filesystem layer. Rumble Pak supports software motor state.
- EEPROM 4 Kbit and 16 Kbit read/write and persistence are covered. Device
  selection is explicit; EEPROM busy/write timing is not implemented.
- Transfer Pak covers power, window banking, and ROM-only/MBC1/non-RTC MBC3/
  non-rumble MBC5 cartridge access. There is a RAM import/export API, but
  the launcher does not yet persist a GB cart's RAM separately.
- Mouse covers standard relative motion and buttons. VRU covers captured
  initialization and dictionary/result transfers, without pretending to
  recognize speech. Microphone/recognizer integration remains open.
- Cartridge RTC covers control/calendar, BCD, write protection and stop/resume.
  It does not implement battery-backed persistence or the separate 64DD RTC.
- The optional Linux evdev adapter supplies four controller slots and force
  feedback to SI polling. Mapping, hotplug and rumble are tested with mocks;
  physical RG DS input and rumble remain untested.

`GameStorage` resolves all per-game paths from the trimmed internal title in
the normalized ROM header, never the filename or a ROM hash. Unsafe filename
characters are escaped; blank titles cannot share persistent storage. Cartridge
variants with the same header title share that namespace by design. Pak and
EEPROM data are written through staged files at explicit flush. States,
settings and controller profiles should use the same resolver when added.

Protocol references: [Nintendo SI Devices](https://ultra64.ca/files/documentation/online-manuals/man/pro-man/pro26/26-01.html),
[libdragon Joybus commands](https://libdragon.dev/ref/group__joybus__commands.html),
and [cartridge RTC](https://libdragon.dev/ref/group__rtc.html).

## Release gates

1. Boot test software, then retail games, with CPU, memory, DMA, timing, RSP,
   textured/depth/blended RDP rendering, and audio in place.
2. Verify a centered 320×240 viewport with genuine expanded scene content for
   2D and 3D. Present at exact 2× to 640×480 without stretch, crop, or bars.
3. Validate game storage, controllers, accessories, and the actual RG DS
   frontend. Treat 64DD as separate compatibility work.
4. Measure sustained 100% emulation speed without frameskip on the RG DS.
   This branch doesn't publish an OTA.

## Hardware coverage and target games

See [cartridges and saves](CARTRIDGES.md), [video modes](VIDEO_MODES.md),
[audio formats](AUDIO.md), and the [three-game validation matrix](RETAIL_TARGETS.md).
The core now routes PI, SP memory/DMA, AI, and VI register operations. These
have original tests but are not retail gameplay. Real microcode compatibility,
VI beam scheduling/filtering, and a runtime audio/display adapter are open.

See [RSP](RSP.md) for scalar/vector execution and the guest XBUS graphics test. See [N64 hardware audit](N64DOCS_AUDIT.md) for the latest reference RDP, Expansion Pak and viewport tests.

## RG DS Joybus bindings and retail checkpoint

| RG DS control | N64 action |
| --- | --- |
| Left stick | Analog stick |
| Right stick | C-up/down/left/right |
| D-pad | D-pad |
| A | A |
| B or X | B |
| Y or L2 or R2 | Z |
| L / R | L / R |
| Start | Start |
| Menu or click right stick (R3) | Pause and open Resume / Quit to library |
| L + R + Start | Quit to library directly |
| L3 | Cycle texture filter |
| Select | GameShark button event (host-side, not a Joybus wire bit) |

The diagnostic `--trace-rgds ROM STEPS /dev/input` attaches real Linux input
without fabricating pad presses. The built-in RG DS controller is reserved for
port 1; external gamepads use ports 2–4. The GS event is latched until consumed;
no effective cheat action is claimed until a code evaluator is connected.
For the original scripted tests see
[retail validation checkpoint](RETAIL_VALIDATION_2026-12-18.md).

## Latest development checkpoint

See the [CPU, RSP, rendering and display measurements](M315_PERFORMANCE.md)
for the current performance results and remaining release constraints.

See the [five-cartridge I/O results and reproduction command](M315_CARTRIDGE_IO.md)
for the current development baseline. Earlier checkpoints cover the
[disk IPL handoff and display](M315_BOOT_DISPLAY.md) and the
[CPU, RSP, RDP and audio](M315_CHECKPOINT.md).
This branch remains a development test, not the RG DS OTA release channel.
