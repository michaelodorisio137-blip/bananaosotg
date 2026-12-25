# MikeOS Framebuffer 3D extension v1
Read-only shared presentation contract for source-adapted software-rendered engines.
This component is based on the exact 3.0.28.27 GBA, SNES and GX Wide source archives.
No emulator, save, ROM, CPU timing, or existing viewport/tile route is replaced.

## Guest/render adapter
The engine must **actually render** a larger projection with identical original
camera focal length, coordinate convention, sampling density, and native HUD/layer
composition. It reserves a 64-byte packet at the tail of its supported RAM bank,
plus a separate framebuffer/palette. A standard unmodified ROM has no packet,
so its existing output is unchanged. No scan through arbitrary RAM is performed.

The packet is 64 little-endian bytes, irrespective of guest architecture. An
engine adapter commits magic bytes and generation/inverse after completing the
associated frame. Descriptor address = physical RAM size - 64. The producer
must reserve all packet/payload bytes in its memory layout. The emulator never
writes, allocates or modifies these bytes, or uses an unbounded pointer.
Source frame is RGB565, 8-bit index+RGB565 palette, or packed 4-bit index+
RGB565 palette (low nibble first). Offset is relative to the same physical
bank. This covers GBA EWRAM, SNES WRAM, actual SuperFX RAM, Genesis 68K RAM and
actual SVP DRAM. Current GBA native 240p software and SNES 320x240/640x480 integer
canvas are supported; Genesis 320x240/low progressive mode only. 480p GBA GPU
mode is unchanged (no expensive readback); unsupported modes fail closed.

| byte | field |
| --- | --- |
| 0–15 | ASCII `MIKEOS.FB3D.V1!` + NUL |
| 16–19 | nonzero generation |
| 20–23 | bitwise inverse |
| 24–31 | destination x,y,width,height (u16 each) |
| 32–39 | protected native scene x,y,width,height (u16 each) |
| 40–41 | source byte pitch |
| 42–43 | format 1=RGB565, 2=INDEX8, 3=INDEX4 |
| 44–47 | pixel offset |
| 48–51 | palette offset (unused for RGB565) |
| 52–53 | flags; bit0 allows deliberate filling of blank bands within declared native bounds only |
| 54–55 | exact native blank RGB565 value (only meaningful with bit0) |
| 56–63 | zero |

The host validates all bounds, requires complete generation, and compares
**every protected native pixel** with the presented game's original native
core output. It never overwrites those pixels. A mismatch causes zero mutation.
When bit0 is unset the whole native console raster must match and remains exact.
With bit0 the explicitly centered protected viewport is compared; inside-native
writes may only replace the specified blank pixel value outside the protected
viewport, and no nonblank HUD/game pixel is changed. All source pixels are from
the renderer and none are inferred, copied from opposite edge, stretched or
synthesized. Respect all existing manual layer controls. The original ordinary
render path is retained, with no frame copy/readback/file lookup when inactive.

## Original titles: verified limitations, not claimed patches
* **Super Monkey Ball Jr. GBA:** source-only primary recompiler
  https://github.com/gusdslara/supermonkeyballjr-recomp describes the original
  rasterizer as ARM code in LZ77 IWRAM overlays and lists USA overlay
  `03003C38 <- 08332E98 / 080749E4`, `03003C58 <- 0807465C` in
  tools/recomp/ramcode.txt. This is a useful starting point for local
  checksum-bound renderer discovery, not proof of triangle ABI or clip patch.
  The project's current round/wide shell is geometric lens/stretch; true
  native-renderer replacement is a separate future phase in its own README.
  MikeOS must not import that stretch or claim real extra geometry from it.
  The user's legitimate matching ROM is needed locally to analyze and verify
  the renderer overlays; no retail game data is included.
* **Doom/FX SNES:** original author's GPL assembly
  https://github.com/RandalLinden/DOOM-FX, `source/rle.i`, `rlbuild.a`,
  `rltracew2.a`, `rldraww.a`, `rlram7.a`: view 27x18 chars = 216x144,
  renderer split into three 72px bands with independent clip/wall plot state.
  The apparently unused 2 tile rows in each GSU screen column contain live
  engine data (AMLevelText, visible sector/use lines, enemy lists, etc.).
  Therefore merely widening GSU PLOT or VRAM decoding overwrites gameplay.
  Genuine title adapter must redesign that layout, regenerate ray/clip
  tables with unchanged focal length, and produce a valid surface packet.
* **Dirt Trax FX**, other commercial Super FX engines and **Virtua Racing
  SVP** have distinct private renderer ABIs. No verified ROM-specific
  adapter exists yet. Pixel memory alone cannot reconstruct unrendered
  geometry. An engine that never emits extra pixels cannot gain extra
  scenery from this runtime without a corresponding source/renderer patch.

A synthetic ray-rendered 3D room is employed in the tests. Real guest ARM,
65816 and 68000 code submits the same wider scene via native memory/DMA and
renders its native center through the emulator's real PPU/VDP. No copyrighted
game data is used. This proves the interface, not retail compatibility or
physical RG DS full-speed performance.
