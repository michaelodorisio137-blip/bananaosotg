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
   launch route, **not** RetroArch, with game panel on and shaders off. Run a title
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
