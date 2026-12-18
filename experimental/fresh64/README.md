# Michael64 fresh core
Independent C++17 implementation. No ROM, IPL, BIOS, or code from the existing
emulator is included. This branch does not build or publish an OTA.

```sh
c++ -std=c++17 -O2 -Wall -Wextra -Werror fresh64.cpp -o fresh64
./fresh64 smoke.ppm
```

The test creates its own cartridge image and direct-loads it, executes a narrow
R4300 instruction subset with branch delay slots, writes big-endian RDRAM and
VI registers, and decodes every pixel of a 320x240 RGBA5551 frame. The same test
runs from byte-swapped cartridge layouts.
A second original guest program submits a display list to the DPC. The new RDP
fill/scissor slice then paints the frame and clips a second rectangle. Both
fixtures compare all 76,800 pixels. It intentionally skips console boot,
cycle timing, cartridge DMA, interrupts, RSP, textured RDP or triangle setup, audio, and unimplemented instructions. It does not yet run games or establish device speed.
The display test assumes a progressive, non-interlaced 320x240 frame. Hardware
render state, scissor and output bounds must remain separate as the renderer
is added.

## OpenGL ES 3 RDP fill backend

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
and untouched pixels. This is an offscreen 320×240 bring-up path, not an RG DS
display integration or a speed benchmark. Textured triangles, RSP execution,
rendering beyond the native draw area, and GPU-resident presentation are not
implemented. Do not infer handheld performance from the correctness readback.

## Joybus controller bring-up

A third original cartridge submits a 64-byte PIF packet via SI registers. It
checks controller identification and input polling on the four controller
ports, C-buttons, signed stick axes, no-response flags, and SI status
acknowledgment. The current SI transfer is synchronous, without MI interrupt
delivery or timing. Host input is still injected by the fixture.

Full coverage remains open: Controller Pak persistence, Rumble Pak and physical
rumble output, Transfer Pak, mouse and VRU, plus cartridge EEPROM and RTC on
the fifth channel. These belong behind the same PIF transaction interface, not
in the GPU renderer or in per-game input patches.

Protocol references: [Nintendo SI Devices](https://ultra64.ca/files/documentation/online-manuals/man/pro-man/pro26/26-01.html)
and [libdragon Joybus command documentation](https://libdragon.dev/ref/group__joybus__commands.html).
