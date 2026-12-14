#!/bin/sh
# Keep Vulkan test saves separate; recover failed launches with standalone T2mGBA.
set -eu
[ "$#" = 1 ] && [ -f "$1" ] || exit 2
base=/data/banana/mgba-vulkan
mkdir -p "$base/config" "$base/saves" "$base/states" "$base/logs"
log=$base/logs/last.log
printf 'AzeezOS mGBA Vulkan launch\n' > "$log"
status=0
(
    export HOME="$base" XDG_CONFIG_HOME="$base/config"
    export SDL_VIDEODRIVER=kmsdrm SDL_AUDIODRIVER=alsa
    export AZEEZ_GBA_VULKAN=1 PAN_I_WANT_A_BROKEN_VULKAN_DRIVER=1
    . /usr/libexec/banana/one-panel
    trap 'one_panel_restore' EXIT
    one_panel_dark top
    /usr/bin/rgds-mgba-vulkan -f -2 -s 0 \
      -C "savegamePath=$base/saves" -C "savestatePath=$base/states" \
      -C lockAspectRatio=1 -C lockIntegerScaling=1 -C resampleVideo=0 \
      -C interframeBlending=0 -C rewindEnable=0 -C audioSync=1 -C videoSync=1 \
      "$1" &
    pid=$!
    trap 'kill -TERM "$pid" 2>/dev/null || true; wait "$pid" 2>/dev/null || true; exit 143' TERM INT HUP
    wait "$pid"
) >> "$log" 2>&1 &
session=$!
trap 'kill -TERM "$session" 2>/dev/null || true; wait "$session" 2>/dev/null || true; exit 143' TERM INT HUP
wait "$session" || status=$?
case "$status" in
    0|129|130|143) exit "$status";;
esac
printf 'Vulkan exited %s. Relaunching in standalone T2mGBA with its regular saves.\n' "$status" >> "$log"
exec /usr/libexec/banana/run-t2mgba "$1"
