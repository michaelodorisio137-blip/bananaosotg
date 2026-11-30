# AzeezOS unified Video Settings contract

## Entry points
One OS-owned Video Settings page from main settings and the bottom-screen in-game menu. Tabs: Emulator-wide (selected emulator/core), Per game (current or selected ROM). Both use the same fields and renderer adapters. No duplicated legacy resolution controls.

## Canonical settings
| Key | Allowed values | Default |
|---|---|---|
| resolution | auto, 240p, 480p | auto |
| texture_filter | nearest, bilinear, 3point | nearest (proposed default; preserve existing explicit choices on migration) |
| antialiasing | off, 2x, 4x | off |
| display_shader | clean, lcd_grid, scanlines | clean |

Texture filtering must be real renderer-level sampling: nearest, four-tap bilinear, three-point triangular. AA is geometry-only 2/4 sample MSAA or equivalent verified renderer-level coverage; never FXAA or whole-frame blur. Resolve multisampling before pixel-aligned HUD/sprite composition where possible. No extra resolution multiplier for AA. If a backend lacks a capability, show Unsupported rather than silently pretending it is enabled. Report effective sample count and filter; do not force AA on unsupported cores.

## Invariants
240p = 320x240 rendered canvas at exact 2x on 640x480 panel. 480p = 640x480 rendered canvas at exact 1x. Auto follows game mode including mid-game changes; explicitly handle interlaced and unusual source modes. Preserve centered original picture and native pixel grid; expand renderer to genuine exterior scene; validity-based cleanup only, no cropping or stretching. No fractional output scaling, legacy resolution multipliers, or competing core/frontend overrides. Threaded video remains enabled on applicable RetroArch launch paths. Preserve NES and DS baselines. 2D-only systems do not pretend to support geometry AA.

## Scope and persistence
Factory defaults < emulator/core defaults < per-game explicit overrides. Each game field can inherit independently. Use stable system/core and ROM identity, not display title; keep disc/region variants distinct. Save atomically and preserve unrelated preferences. Reset game overrides returns to inheritance without modifying emulator defaults. Existing legacy explicit choices should be migrated only when unambiguous; preserve backups. Enforce invariant settings independently of user-editable profiles.

Apply supported live changes safely at a frame boundary; indicate when a renderer restart is needed and never silently restart. Both launchers and standalone emulators consume the same resolved profile. Do not write shared RetroArch settings from a per-game edit. UI displays effective settings and unsupported capability states. Do not claim implementation or hardware validation from this specification alone.

## Acceptance
N64 first: Yoshi's Story, Mario 64, Conker, DK64, dynamic 240p/480p transitions, 2D rectangles and framebuffer effects. Verify each texture filter and actual 0/2/4 sample geometry AA, HUD unchanged, no new bars/stretching, exact output dimensions, save/relaunch persistence and override precedence. Test DS/GBA and other renderer adapters independently. Measure frame rate and frame times on RG DS; no performance guarantees from build success.
