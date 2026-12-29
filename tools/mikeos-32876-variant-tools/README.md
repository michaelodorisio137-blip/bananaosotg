# MikeOS 28.76 candidate-only recipe

Base: exact 28.75 release (49 assets, SHA256 manifest verified), no repository mutations.
Copy this recipe to repository tools/mikeos-32876-variant-tools/.
Copy workflow.yml to .github/workflows/mikeos-32876-variant-tools.yml.
CI builds only on branch mikeos-32876-variant-tools or explicit workflow dispatch.
The normal published 28.75 release must remain latest until CI passes and publish is separately authorized.

28.76 changes:
- Wario Land II/III: exact verified ROM/profile palettes switch from controller chord A+B Down (Wario), Right (Mario), Left (Luigi), Up (Waluigi). Color only, no physics, no new sprites, no game-ROM alteration; exact existing material-mask requirement. Per-ROM selection persisted separately from cheats/saves. Coverage limited to tested masks.
- GB/GBC raw Plaza mod route now native MichaelBoy; GB/GBC/GBA Plaza battery storage qualified by target SHA. Managed color variants native routing and names recognized by save launchers.
- Verified battery layout for exact SML2 DX 1.8.1 and WL RE 1.2; only copies 8192-byte ordinary base battery once with hash checks, never overwrites progress. RE's named Infinite Lives code verified address and disabled until selected. Unknown variants retain independent manual native cheat/save profiles, not unverified base codes.
- Existing ordinary save and old legacy mod directories retained. Uncertified legacy variant saves require explicit identification/migration. No physical device validation or generic mod compatibility claim.

The 28.75 data pack is byte-identical and URL unchanged; 17 test saves, 8 precache files and 2 visual profiles validated. Both updated source archives include exact overlay, recipe and regression source. No ROMs, proprietary assets, BIOS, game music or save files in this recipe.

Host:
- exact source patch apply, --fuzz=0: PASS both GB and UI
- exact 49 SHA256 baseline: PASS
- palette chord host test: PASS
- GB/GBA mocked native launcher smoke: PASS
- actual 28.75 data pack install/regression: PASS exact 29 persistent members; ordinary save untouched, corruption refused
- exact variant native cheat DB parser: PASS one curated Wario RE row
- YAML, Bash CI body and sh launcher syntax: PASS
ARM64 CI and physical RG DS run not performed here.
