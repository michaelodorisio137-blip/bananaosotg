# AzeezOS native GB/GBC preview
Independent SDL2 frontend for pinned SameBoy (MIT license; see upstream LICENSE). No RetroArch or mGBA linkage.
Run: ./azeezgb game.gbc 240 [boot-dir] [save-path]
F1/F2/F3 or right-stick click switches 144p/240p/480p. Escape exits. A/B, Start/Select and D-pad use SDL gamecontroller mapping. New battery saves default to ROM.azgb.sav to avoid overwriting older emulator saves.
144p: 160x144 at exact 3x, centered. 240p: 320x240 logical raster, exact 2x output. 480p: 640x480 output raster with original artwork drawn in exact 2x blocks; no high-resolution replacement assets yet.
Initial Mode-3 scanline tile sampling preserves the native LCD. Only 256 unique columns can be sampled from GB VRAM; unknown pixels remain backdrop. This is not a complete world decoder and can still show HUD tiles or stale map data. Mario Deluxe NES-reference level decoder, offscreen objects, game-specific HUD rules, palette migration, shaders, launcher and combined OTA integration remain unimplemented. Do not replace the existing firmware until hardware validation. SDL device/display selection is provisional; test exact RG DS panel output and runtime library compatibility.
