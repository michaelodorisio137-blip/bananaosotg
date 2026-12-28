# MikeOS 3.0.28.61: Wario Land RE 1.2 scene renderer

Parent: normal OTA 3.0.28.60. Rebuild MichaelBoy only on ARM64. The
exact RE 1.2 revision (graphics-only author patch applied privately to the
user's original) is identified by ROM size, header and fingerprint. No game
ROM, game assets, saved game, or authored music are included here.

The candidate reads the actual RAM map, periodic artwork remap and CGB
attribute tables, including coordinate-specific overlays. It exposes tiles
only after comparing the native live tilemap and attributes. The gameplay
view is repositioned into the 320x240 authored scene, preserving 1:1 pixel
size. A verified native Window is moved to the transparent top HUD. The
main island uses the exact native artwork and actual open-water tiles.
Unproven gameplay, paused screens and other rooms use the safe native
fallback. The original GB and other titles retain their previous profiles.

The private replay provides a first-course and main-island proof, not a
claim that every room or physical handheld speed is verified. See
evidence.json for exact replay metrics, patch digest and regression gate.
