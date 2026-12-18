# Nintendo 64 VI modes and Michael64 presentation

Nintendo's SDK documents 56 presets: 14 each for NTSC, MPAL (PAL-M), PAL
and FPAL (full-screen PAL, not a separate crystal). The 14 suffixes that
exist for each family are:

| Source class | Mode suffixes | Nominal framebuffer |
| --- | --- | --- |
| Low resolution, non-interlaced | LPN1, LAN1, LPN2, LAN2 | 320×240, FPAL 320×288 |
| Low resolution, interlaced and filtered between lines | LPF1, LAF1, LPF2, LAF2 | 320×240, FPAL 320×288 |
| High resolution, normal interlace | HPN1, HAN1, HPN2 | 640×480, FPAL 640×576 |
| High resolution, deflickered interlace | HPF1, HAF1, HPF2 | 640×480, FPAL 640×576 |

P/A are point sampling/antialiasing in the preset name. 1/2 are RGBA5551
and RGBA8888 framebuffer pixel sizes. These are preset source dimensions, not
an exhaustive list of in-game draw rectangles or programmed source sizes.
Titles can choose other strides, origins, active intervals and fixed-point
sample rates, and use different modes in different scenes.

- The VI's 14 registers describe timings and sampling, not the originally
  allocated framebuffer height and not the RDP scissor or active draw area.
- Horizontal active bounds count output pixel groups. Vertical active bounds
  count half-lines; an interlaced frame combines two field windows. The two
  fields can set different source origins, offsets or scales.
- Source sample offsets and steps use unsigned 2.10 register fields. They are
  tracked separately from active windows and the independent source stride.
- Michael64's centered 320×240 viewport and exact 2× to the RG DS 640×480
  panel are a different stage. Changing the native profile must not alter the
  device output contract; decoding the VI window alone cannot reveal texels
  or geometry the game never drew.
- For actual retail-mode inventory, capture ROM revision, timing family and
  VI register transitions per scene (menus, race, multiplayer and cutscenes
  as applicable), plus the RDP render target and scissor. The SDK preset
  catalog is not a game-by-game verification.

The decoder handles packed geometry and status fields directly, provides
nearest-point source bounds and nominal field cadence/interrupts. The
reference renderer now retains genuinely submitted primitives outside the
guest RDP scissor on a separate shadow target, and a logical presentation
fixture assembles complementary interlaced draw fields. The VI timing window
does not determine a full-width framebuffer's 240/480-line allocation.
Exact leap correction, field-origin synchronization in retail scenes, VI
pixel effects, physical panel timing, arbitrary guest render resolutions
and geometry/2D data discarded before the RDP remain open.
See [the current audit](N64DOCS_AUDIT.md).

References:
- [Nintendo osViSetMode](https://ultra64.ca/files/documentation/online-manuals/man-v5-1/n64man/os/osViSetMode.htm)
- [Nintendo Programming Manual, chapter 30](https://ultra64.ca/files/documentation/online-manuals/man-v5-2/allman52/pro-man/pro30/30-01.htm)
- [libdragon VI register configuration](https://libdragon.dev/ref/vi_8h_source)
- [U.S. Patent 6,331,856, video-interface register drawings](https://patents.google.com/patent/US6331856B1/en)
