# Yoshi's Island DS (USA, AYWE) scene extension
Reads only the game's currently loaded RAM SET/SCEN/INFO/MPBZ scene containers,
decodes bounded LZ10 maps with exact dimensions and transparent row trims, and
qualifies each independent scrolling plane against its live native VRAM tilemap.
The upper LCD may use the lower LCD's independently proven world camera when
the hardware scroll differs by precisely 256 pixels and its own tilemap agrees.
Retains native center, gameplay state, colors, palettes, existing HUD and 3D.
Skips redundant native evidence on proven scene layers; fallback is unchanged.
Other titles and uncertified scenes retain existing rendering. Scene Layout off
disables the new provider. No cartridge graphics are embedded in this patch.
Host: 12,800 frames of actual authorized USA rev0 including tutorial gameplay
and scroll; 3,145,728 checked native-center pixels on 32 paired captures exact
to the native LCD renderer. Frame 8,800 raw native images also exact across
baseline and candidate; 64,660 changed exterior output pixels at that frame.
Whole-room and target-device performance beyond this test remain unverified.
