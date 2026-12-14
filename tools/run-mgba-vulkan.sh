#!/bin/sh
# Native Vulkan bitmap prototype; do not touch T2mGBA saves or settings.
set -eu
[ "$#" = 1 ] && [ -f "$1" ] || exit 2
base=/data/banana/mgba-vulkan
mkdir -p "$base/config" "$base/saves" "$base/states" "$base/logs"
export HOME="$base" XDG_CONFIG_HOME="$base/config"
export SDL_VIDEODRIVER=kmsdrm SDL_AUDIODRIVER=alsa
export AZEEZ_GBA_VULKAN=1 PAN_I_WANT_A_BROKEN_VULKAN_DRIVER=1
. /usr/libexec/banana/one-panel
one_panel_dark top
trap 'one_panel_restore' EXIT
/usr/bin/rgds-mgba-vulkan -f -2 -s 0 \
  -C "savegamePath=$base/saves" -C "savestatePath=$base/states" \
  -C lockAspectRatio=1 -C lockIntegerScaling=1 -C resampleVideo=0 \
  -C interframeBlending=0 -C rewindEnable=0 -C audioSync=1 -C videoSync=1 \
  "$1" >> "$base/logs/last.log" 2>&1 &
pid=$!
trap 'kill -TERM "$pid" 2>/dev/null || true' TERM INT HUP
status=0
wait "$pid" || status=$?
while kill -0 "$pid" 2>/dev/null; do wait "$pid" || status=$?; done
exit "$status"
