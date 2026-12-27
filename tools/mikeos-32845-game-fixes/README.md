# MikeOS 28.45 title-specific scene repairs

The user's reported no-op in 28.44 was real in multiple code paths: the GLES
exterior pass never sampled multi-layer title providers; Wario 4 used a fixed
tileset and assumed full room bounds; Mario Advance 2 rejected the authentic
mosaic enable bit even when the mosaic size was 1; Mario Land checked HUD
scroll instead of gameplay scroll; Wario Land 1 used static room origin
rather than live camera and Wario Land 3 rejected actor-marked map tile IDs.
Metroid II rejected stationary rooms and dynamic shot blocks. These are
source-supported fixes, not assumptions that all games share one engine.

- GB/GBC: Mario Land 1/2 DX phase, checkpoint and physical bank/attribute
  qualification; Wario Land 1/3 camera/region/flags; Metroid II block,
  stationary and wrap qualification; Kirby Dream Land full-room renderer;
  DKL1/2/3 ROM-map candidate formats. Preserve Wario II and DKLIII.
- GBA: source-derived SMA2/3/4 (specific US revisions/modes), Wario 4
  real room pointer and camera, Sonic Advance 1–3 descriptor/inherited
  animation validation, DKC 1–3 24×24 cartridge metadata catalog,
  Klonoa EOD BG2, Banjo Grunty's Revenge 32×32 room candidate,
  Crash/Spyro shared VV **2D only** fallback, Kirby Nightmare in Dream Land
  A7KE regular BG2 candidate. All fail closed if evidence disagrees.
- GLES: title palette index texture uses one channel per layer with 65535
  for ordinary VRAM fallback and 0 for verified transparency. Native center,
  hardware windows/priority/blend, affine sampling and original colors
  unchanged. Non-unit mosaic or per-line incompatible affine uses fallback.
- Real host test: 13,000 GB/GBC frames and 9,600 GBA frames complete native
  and scene hashes match baseline for previously verified titles; standalone
  DKC1 owned-ROM catalog 113/113 room maps decoded with 194,414 metatiles;
  catalog-only real gameplay proof 841/5600 frames. Actual handheld and other
  new retail titles remain unverified. Tests for new adapters are explicitly
  source-shaped synthetic, not actual game frames. No ROMs/assets are shipped.

Still outstanding: actual retail qualification across revisions and room
transitions, SMA1, Sonic Genesis engine-specific decoder, Kirby Amazing
Mirror and Dream Land 2, Klonoa Dream Champ Tournament, other isometric
Spyro/Fusion, Crash Nitro Kart/other 3D Crash and Banjo Pilot, any data that
the guest has not generated or proven. DKC2/3 inline Huffman format variants
are not accepted until verified. Keep ordinary native/VRAM path when
unqualified; no gameplay clock modification.

Sources:
- Kingizor/STripper, MIT, src/dkc_gba.c and src/dkc2_gba.c (DKC metadata).
- lilDavid/warioland4 and wario-land/WL4Editor, map16/room/camera metadata.
- MainMemory/AdvanceTools and gba-rom Dimps stage docs (Sonic).
- KarisaAdvynia/sma2-disasm, sma3-disasm, sma4-disasm (Mario engine routines).
- huderlem/kirbydreamland, overjt/knidl (Kirby).
- jellees/bkgr, BinarySerializer/Ray1Map, Dream-Atelier/kl-eod-decomp,
  metroidret/M2RoS, Toruzz SML1 DX, Kak2X/wl (engine data structures).
