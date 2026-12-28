# MikeOS 3.0.28.62 — authentic title and overworld panels

Parent: normal OTA 3.0.28.61, exact verified MichaelBoy source. These
source-only repairs use live console tilemaps, authored ROM map structure
and exact sprite/HUD proof, without bundling game ROMs, assets or music.
Every provider is revision/mode guarded and falls back to the original
native LCD when its evidence fails. Game logic, original pixels, gameplay
renderer, and save data remain unchanged.

* Wario Land original and RE 1.2 title with authentic animated water,
  true sky color, 1:1 sign; the original island now pans through 240 of
  its 256 authored rows, with the RE scene and game unchanged.
* Super Mario Land 2 and DX title and main island, using the real 512x256
  atlas and original native Window/OAM HUD, grouped and anchored.
* SMB Deluxe title, file selector, main menu and first world map panel,
  using its real scroll and authored map bounds. See evidence for scope.

Actual ROM replays verify native/expanded gameplay hashes and the
independent synthetic regression tests verify rendering and fallback.
Physical handheld FPS and unplayed later scenes are not verified.
