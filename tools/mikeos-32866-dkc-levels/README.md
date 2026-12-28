# MikeOS 28.66 — DKC trilogy gameplay
Based on exact MikeOS 28.65 public release. Source-only overlay replaces t2mgba and firmware version, keeping prior title, menu, map and general scene behavior.

- DKC1 USA/Europe: independent authentic foreground and parallax maps in Jungle Hijinxs and its animal-token bonus, fixed room-specific native anchors, game-owned palette and raster, permitted live offscreen sprites. SNES DKC1 authorized reference compared visually; GBA supplies every rendered asset.
- DKC2 USA, Pirate Panic: four live source layers, fixed authored sky and repeating rigging where proved. Cached tile resolution and bounded live hardware map proof.
- DKC3 USA, Lakeside Limbo: four proven source layers, correct foreground/sky/mountains/docks/water, no stale vertical wrap. Corrupt camera coordinates and ambiguous phases fail closed.
- Shared software row compositor decodes verified exterior tile runs without altering generic sampler or guest LCD pixels. The GLES path retains the source-grid sampler.
- 44,780 combined host native outputs exact against baseline, every integrated expanded and provider output exact against isolated verified candidates. DKC3 opening and map 7,500 additional exact frames. Synthetic fixtures test invalid pointers, source bounds, flips, cache/reset, all four layers and row-index equality, including extreme camera values.
- Host timing: DKC1 same-binary paired row path reduces median by 0.707 ms Jungle/0.266 ms bonus compared with scalar; DKC2 fastest baseline 3.229 ms to slowest candidate 2.818 ms; DKC3 first paired baseline median 3.304 ms to 2.801–2.832 ms. Host variability and no handheld FPS measurement. Later levels and untested revisions remain unverified; unsupported geometry uses existing path.

No ROMs, save states, screenshots, graphics, or audio included in source. The CI evidence verifier checks the pinned host evidence manifest and ARM64 CI executes synthetic regression fixtures and t2mgba self-tests.
