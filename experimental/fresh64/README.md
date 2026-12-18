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
cycle timing, cartridge DMA, interrupts, RSP, textured RDP or triangle setup, audio, controllers, and
unimplemented instructions. It does not yet run games or establish device speed.
The display test assumes a progressive, non-interlaced 320x240 frame. Hardware
render state, scissor and output bounds must remain separate as the renderer
is added.
