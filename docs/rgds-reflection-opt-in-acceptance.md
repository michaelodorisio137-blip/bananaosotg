# RG DS opt-in reflection acceptance

This is a developer staging overlay, not an OTA and not enabled for standard
launches. Keep a known-good OTA27 rollback and no writes to the ROM or save
directories. The candidate archive replaces only its two listed ARM64 binaries.
Verify SHA256SUMS before installing it into a disposable test image; do not
overwrite an active release feed.

1. Boot the test image normally without MIKEOS_EXPERIMENTAL_WATER. Confirm native
   menu, played/unplayed jewel, game launch and mod API-key chooser are unchanged.
2. Launch the candidate banana-ui with MIKEOS_EXPERIMENTAL_WATER=1 in *its*
   environment and choose the explicitly configured BananaFront Genesis or NES
   launch route (stock Auto or explicitly BananaFront), **not** RetroArch, with game panel on and shaders off. Run a title
   with motion. Confirm the top image is unchanged and bottom shows the same
   sequence mirrored with the wet fade, no stale sampled frames.
3. Verify the log reports lease consumer ready and first fenced bottom flip
   queued. The latter alone is not approval: photograph/video both screens for
   motion and inspect performance relative to the unchanged baseline.
4. Confirm pixel labels and rounded blue tiles, 10 s hide, one touch ripple or
   drag, double tap reveal without activating the tile below, then save/load/menu
   actions routed to their existing handling. Verify any mod-based session still
   uses its isolated save path and usual menu prompts.
5. Exit and relaunch. Confirm the bottom CPU restore is accepted, the normal
   list reappears, and normal launch still works. Verify both automatic fallbacks
   by enabling a top shader on the same emulator (no compatible loan),
   then selecting RetroArch (gate not armed). Neither may show a fake updated
   live view or affect top controls/screen. Compare performance and top behavior.
6. If the logs report consumer unavailable, failed bottom CPU restore, import or
   fence failure, or no confirmed physical output, keep the experiment off. Log
   the device, active renderer route, shader state, result after exit and both
   version hashes. No claim of compatibility until these checks pass.

The native path requires the existing top DRM lease, one-plane linear PRIME
import/export, renderable XRGB8888 GBM scanout, surfaceless GLES3, and native sync
fences. GB/GBC default GameMan, other direct engines and RetroArch are not covered
by this experiment.

## Exact stock routes and physical speed test

OTA27 route audit: GitHub Actions 51131999544, board archive SHA256
a60dc573da54f92733a9c4a15bf4f00a5a9c728c81315611b0e926c7d45fc87c.

| System | Shipped launch route | Candidate status |
|---|---|---|
| NES | run-retroarch banananes | Only if existing wrapper actually selects patched BananaFront, shaders off; hardware pending |
| Genesis | run-retroarch picodrive | Only if existing wrapper actually selects patched BananaFront, shaders off; hardware pending |
| GB | run-gameman gambatte | Unsupported by this candidate |
| GBC | run-gameman gambatte | Unsupported by this candidate |
| Saturn | run-retroarch yabasanshiro | Combined artifact only; installed candidate with explicit flag and real leased GLES3 path; hardware pending |

Both NES/Genesis keep normal behavior on actual RetroArch and when the requested
image includes a shader. Mode is not proved by configured emulator alone: require
both actual BananaFront producer and bottom owner's first fenced flip log.

For each supported physical route, run the same reproducible 30-second scene at
least three times with the experiment unset and three times set. Keep the same
core, shaders off, sound device, game and settings. Forward
BANANAFRONT_STATS to the same launched menu process with a different writable
test-log filename each run; the shipped wrapper converts it to `--stats`.
Compare reported FPS, vblank Hz, avg/p50/p99 frame time, missed/late frames,
input age, and audio underruns/dropped samples across matching measured intervals.
Record both panels in one high-frame-rate video to check the paired frames
and no extra duplicated frames or visibly delayed interaction. Reject an
increase in underruns/drops or consistent p99/input-age regression; keep the
feature disabled unless visual, input, throttle and restore checks also pass.

## Combined RetroArch overlay

Do not use the earlier two-binary owner artifact for Saturn. The combined
four-file artifact preserves the stock RetroArch executable and wraps only
the opt-in route. The separate experimental RetroArch binary is selected
only with a real leased screen, inherited reflection channel, explicit flag,
and a qualifying launcher. It must reject unsupported EGL/GL, format,
multisample or fence conditions instead of drawing a substitute image.

Acceptance on the actual handheld: run Saturn on the shipped YabaSanshiro GLES
route and confirm the bottom reflection contains the final top output (including
any enabled top shader) while only the bottom gets the wet effect. Test explicit
RetroArch on NES and Genesis in addition to their Auto/BananaFront paths. Run
baseline, instrumented opt-in, and opt-in unsupported configurations, each with
the same content and load. Compare paired frame timing, dropped/late frames, and
audio underruns. Confirm the first fenced flip log, ten-second hide, no
click-through on double-tap, visible native controls and unchanged input, and
normal bottom restoration on exit. Test regular plus mod launch separately
without changing originals or default save paths. Keep the feature off until
measured on actual hardware. Compilation does not validate scanout or audio.

Keep screen shaders on only for the RetroArch sender's post-shader acceptance
case. BananaFront's shader route still deliberately falls back.

## Expanded stock shared-frontend inventory

Additional stock single-screen console/game targets audited in OTA27
(workflows 51141136470 and 51141625411). An audited route is not a tested
renderer. These are the exact opt-in integration targets, not unconditional
support or a change to normal backend selection.

| System | Confirmed shipped path | Conditions for candidate |
|---|---|---|
| SNES | run-retroarch snes9x | Leased candidate RA GLES or validated selected BananaFront |
| Commodore 64 | run-retroarch vice_x64sc | Leased candidate RA GLES; native on-screen keyboard unchanged |
| ZX Spectrum | run-retroarch fuse | Leased candidate RA GLES; native on-screen keyboard unchanged |
| Virtual Boy | run-retroarch mednafen_vb | Leased candidate RA GLES |
| PC Engine | run-retroarch mednafen_pce_fast | Leased candidate RA GLES |
| Neo Geo Pocket Color | run-retroarch mednafen_ngp | Leased candidate RA GLES |
| PlayStation | run-ps1 → run-retroarch pcsx_rearmed | Exact Sony wrapper and leased candidate RA |
| PSP | run-retroarch ppsspp_azeez | Leased candidate RA GLES only; Vulkan path must retain existing output |
| PICO-8 cart | run-pico8 → fake08 when official runtime absent | Leased candidate frontend; official runtime and Splore untouched |

GameMan GB/GBC and other standalone engines require separate producer work.
Master System, Game Gear and Dreamcast have no stock shelf entries in this
released configuration. Do not silently add systems, switch cores, or use a
different emulator as a substitute. Native GBA, dual-screen software, external
apps and ports remain outside this shared-reflection scope.

For RetroArch, capture the same scene with the experiment unset and set, using
the same emulator release, game options, controller, audio hardware and
configuration. Record both screens together, and save the frontend verbose log
and the active PCM status/xrun observations. There is no verified existing
RetroArch per-frame p99/underrun collector on these devices. Report this
limitation and do not substitute host compile or QEMU numbers for actual
handheld measurements.

## Fast bottom compositor

The existing nonblocking producer protocol and route gates do not change. The
independent DRM owner now reduces each valid fenced frame into a private
160x120 GPU texture using one linear filtered sample per small target pixel.
Native bottom composition samples that texture once per physical pixel; the
ambient shimmer and four constantly evaluated waves are gone. The sole newest
touch ripple expires in 750 ms. The fade reaches black at the lower edge and
the overlay is still native resolution. The static rainbow is calculated once
per column and baked into the dirty HUD, independently of the reflection fade.
There is no new game-thread wait, CPU game-pixel readback, nor fixed preview
cadence. The owner polls busy work and skips unavailable loans as before.

The actual snapshot helper and shader pass a Mesa EGL surfaceless pixel test:
mirrored orientation, softened center boundary, darker depth to black, crisp
opaque and translucent native HUD. This test is not hardware timing proof.
Retain the prior three matched 30-second runs, additionally watching
GPU renderer contention, bottom frame cadence and the black fade on both
BananaFront and each eligible RetroArch route. Never turn off the fallback
gate or present a test certificate as handheld verification.

## Default-gated candidate

On audited top-screen game lease routes, an unset MIKEOS_EXPERIMENTAL_WATER selects the GPU path. `MIKEOS_EXPERIMENTAL_WATER=0` or existing `azeez_idle_reflection=off` keeps static original controls. Only a real inherited socket asks the unchanged RetroArch wrapper for the candidate. The old 5 Hz CPU mirror is disabled instead of used as fallback. A driver/fence failure restores static controls, not a low-rate mirror; logs and device test must prove actual GPU scanout. Physical performance remains unverified.
