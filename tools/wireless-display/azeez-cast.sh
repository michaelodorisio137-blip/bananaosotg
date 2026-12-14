#!/bin/sh
# Explicit opt-in local-network screen output. Does not acquire DRM master or alter display settings.
set -eu
FF=${AZEEZ_CAST_FFMPEG:-/usr/libexec/banana/cast/ffmpeg}
export LD_LIBRARY_PATH="/usr/libexec/banana/cast/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
usage() { echo "Usage: azeez-cast list | test CARD CRTC [auto|hardware|software] | stream IPV4 CARD CRTC [auto|hardware|software] [480|720|1080] [0|90|180|270]" >&2; exit 2; }
[ "$#" -gt 0 ] || usage
action=$1; shift
case "$action" in
list) exec /usr/libexec/banana/cast/display-list ;;
test) [ "$#" -ge 2 ] && [ "$#" -le 3 ] || usage; host=; card=$1; crtc=$2; mode=${3:-auto}; height=480; rotation=0 ;;
stream) [ "$#" -ge 3 ] && [ "$#" -le 6 ] || usage; host=$1; card=$2; crtc=$3; mode=${4:-auto}; height=${5:-480}; rotation=${6:-0}
  echo "$host" | awk -F. 'NF!=4{exit 1}{for(i=1;i<=4;i++)if($i !~ /^[0-9]+$/ || $i>255 || $i<0)exit 1}' || usage ;;
*) usage ;;
esac
case "$card" in /dev/dri/card[0-9]*) ;; *) usage ;; esac
[ -c "$card" ] || { echo "DRM card unavailable" >&2; exit 1; }
case "$crtc" in ''|*[!0-9]*) usage ;; esac
case "$mode" in auto|hardware|software) ;; *) usage ;; esac
case "$height" in 480) width=640 ;; 720) width=1280 ;; 1080) width=1920 ;; *) usage ;; esac
case "$rotation" in 0) turn= ;; 90) turn=',transpose=clock' ;; 180) turn=',hflip,vflip' ;; 270) turn=',transpose=cclock' ;; *) usage ;; esac
[ -x "$FF" ] || { echo "Cast runtime missing" >&2; exit 1; }
# Actual capture and encode are required; listing an encoder alone is not success.
# Capture format is determined by the current DRM scanout, not the guest console.
run() {
  enc=$1; shift
  case "$enc" in
    h264_v4l2m2m) set -- -c:v "$enc" -b:v 4M -g 30 "$@" ;;
    libx264) set -- -c:v "$enc" -preset ultrafast -tune zerolatency -threads 2 -g 30 -b:v 3M "$@" ;;
    *) return 2 ;;
  esac
  set -- "$FF" -nostdin -hide_banner -loglevel warning -f kmsgrab -device "$card" -crtc_id "$crtc" -framerate 30 -i - \
    -an -vf "hwdownload,format=$fmt$turn,scale=$width:$height:force_original_aspect_ratio=decrease:flags=neighbor,pad=$width:$height:(ow-iw)/2:(oh-ih)/2,format=nv12" "$@"
  if [ "$probe" = 1 ]; then timeout 12 "$@"; else exec nice -n 5 "$@"; fi
}
selected=
probe=1
case "$mode" in hardware) candidates=h264_v4l2m2m ;; software) candidates=libx264 ;; auto) candidates='h264_v4l2m2m libx264' ;; esac
for enc in $candidates; do
  for fmt in bgr0 rgb0 bgra rgba rgb565le; do
    if run "$enc" -frames:v 15 -f null -; then selected=$enc; break 2; fi
  done
done
[ -n "$selected" ] || { echo "No working capture/encoder combination. Local display unchanged." >&2; exit 1; }
echo "Capture/encode test passed: $selected / $fmt / $width x $height @30" >&2
[ "$action" = stream ] || exit 0
echo "Receiver: VLC udp://@:5000 on $host (trusted LAN only; unencrypted video)" >&2
# Lower scheduling priority; no changes to display, game process, or boot configuration.
probe=0
run "$selected" -f mpegts -muxdelay 0 -muxpreload 0 "udp://$host:5000?pkt_size=1316"
