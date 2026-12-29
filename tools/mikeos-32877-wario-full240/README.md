# MikeOS 28.77 candidate-only source recipe

Exact 28.76 base: all 49 assets SHA256 verified. Copy recipe to
tools/mikeos-32877-wario-full240/ and workflow.yml to
.github/workflows/mikeos-32877-wario-full240.yml (no branch or CI run here).

Integration:
- WL1 and RE direct authenticated maps, bounded RE resolver and native whole-frame fallback.
- WL2 full frame/menu/pause/region paths, including final bounded raster follow-up.
- WL3 exact room proof and scanline palette-cycle tracking; final 543 material masks including surface swimming. Existing A+B palette selection preserved.
- WL4 final D: authentic room descriptors, bounded span/row recovery and GLES path; native/HUD/guest unchanged in verified replays. Existing retail menu and shoe fixes intact.

Shared GB files were manually merged narrowly (main.c, scene-adapter.h, wario13-runtime.h); all other hunks originate in individual agents' independently validated patches. Consolidated patch dry-applies --fuzz=0 against the exact released 28.76 native source. Wario 4 reconstructs the exact corresponding-source archive in its original patch order, then applies final D. No launchers changed from 28.76; strict rootfs delta is GB/GBA/UI binaries and version only.

Data pack: 28.77 zip built from exact old 28.75 zip. Prior pack and URL remain accessible. Only the existing WL3 profile and its visual manifest changed; all other 34 ZIP members identical. No new seed saves, ROMs, BIOS, extracted art, audit-only caches or audio. Profile metadata is a semantic material mask, used by existing profile loader; no game pixel assets. The updater allows replacing only the exact previous 28.75 WL3 profile, while refusing custom or corrupt files. Exact 29 persistent members/17 seeds/8 cache/2 profiles. New pack SHA256 59fe3447410cc5cd66a8599d1a74b83c5092b6da5b32fcbabda40c01068274b5, 497755 bytes.

CI preserves all 49 previous asset identities except explicitly updated firmware, checksum, and three corresponding source archives. Both old and new packs included (50 assets total). Source archives package all changed sources and reproducible build steps; no ROMs or saves bundled in the recipe. Baseline OTA 256491520 bytes, 11943936 bytes (11.39MiB) spare under 256MiB cap; strict CI check on actual new rootfs and OTA sizes remains mandatory.

No physical RG DS full-speed or all-level traversal claim. Independent title audits covered real room-entry sweeps and exact native/RAM hashes, but some title/transition/scroll/boss cases still fail closed; host timing is not handheld performance. No new speculative scene fills or unknown mod/cheat inheritance.
