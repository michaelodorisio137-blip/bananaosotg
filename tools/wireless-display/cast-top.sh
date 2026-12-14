#!/bin/sh
# Called in its own session by the Settings application's spawn().
set -eu
D=/run/banana/azeez-cast-top
C=/data/banana/settings.conf
L=/data/banana/logs/wireless-display.log
mkdir -p "$D" "$(dirname "$L")"
setting(){ awk -F= -v k="$1" '{n=$1;gsub(/^[ \t]+|[ \t]+$/,"",n);if(n==k){v=substr($0,index($0,"=")+1);gsub(/^[ \t]+|[ \t\r]+$/,"",v)}} END{print v}' "$C" 2>/dev/null; }
state(){ printf '%s\n' "$*" > "$D/status.new"; mv "$D/status.new" "$D/status"; }
case "${1:-status}" in
stop) touch "$D/stop"; exit 0 ;;
status) cat "$D/status" 2>/dev/null || echo "Stopped"; exit 0 ;;
start) ;;
*) exit 2 ;;
esac
# Atomic lock, with safe stale-lock cleanup on next reboot (/run).
if ! mkdir "$D/active" 2>/dev/null; then exit 0; fi
child=
# The UI spawn() calls setsid before exec. Never signal outside this session.
read -r own < "/proc/$$/stat"
rest=${own##*) }; set -- ${rest}
[ "${4:-}" = "$$" ] || { state "Cast requires an independent session"; rmdir "$D/active"; exit 1; }
signal_session(){
  sig=$1
  for p in /proc/[0-9]*/stat; do
    [ -r "$p" ] || continue
    read -r line < "$p" 2>/dev/null || continue
    rest=${line##*) }; set -- $rest
    id=${p#/proc/}; id=${id%/stat}
    if [ "${4:-}" = "$$" ] && [ "$id" != "$$" ]; then
      kill "-$sig" "$id" 2>/dev/null || :
    fi
  done
}
cleanup(){
  if [ -n "$child" ]; then
    signal_session STOP
    signal_session KILL
    wait "$child" 2>/dev/null || :
  fi
  rm -f "$D/stop"; rmdir "$D/active" 2>/dev/null || :
}
trap cleanup EXIT
trap 'state Stopped; exit 0' HUP INT TERM
rm -f "$D/stop"
host=$(setting cast_top_host || :)
mode=$(setting cast_top_encoder || :)
height=$(setting cast_top_height || :)
rotation=$(setting cast_top_rotation || :)
case "$mode" in auto|hardware|software) ;; *) mode=auto ;; esac
case "$height" in 480|720|1080) ;; *) height=480 ;; esac
case "$rotation" in 0|90|180|270) ;; *) rotation=0 ;; esac
if ! printf '%s\n' "$host" | awk -F. 'NF!=4{exit 1}{for(i=1;i<=4;i++)if($i !~ /^[0-9]+$/ || $i>255)exit 1}'; then state "Set receiver IPv4 address first"; exit 1; fi
# Banana's established physical top-screen mapping. Never choose another connector.
top=${BANANA_TOP:-DSI-2}
case "$top" in DSI-1|DSI-2) ;; *) state "Unknown top panel"; exit 1 ;; esac
resolve(){
 /usr/libexec/banana/cast/display-list 2>/dev/null | awk -v top="$top" '$2==top && $3 ~ /^CRTC=[0-9]+$/ {sub(/^CRTC=/,"",$3);print $1,$3;n++} END{if(n!=1)exit 1}'
}
if ! mapping=$(resolve) || [ -z "$mapping" ]; then state "Top panel unavailable"; exit 1; fi
set -- $mapping
[ "$#" = 2 ] || { state "Ambiguous top panel"; exit 1; }
card=$1; crtc=$2
state "Testing top display..."
: > "$L"
/usr/bin/azeez-cast stream "$host" "$card" "$crtc" "$mode" "$height" "$rotation" >> "$L" 2>&1 &
child=$!
while kill -0 "$child" 2>/dev/null; do
  if [ -f "$D/stop" ]; then state Stopped; exit 0; fi
  if ! now=$(resolve) || [ "$now" != "$mapping" ]; then state "Top panel changed; restart cast"; exit 1; fi
  if grep -q 'Receiver: VLC' "$L"; then state "Sending top screen"; fi
  sleep 1
done
wait "$child" || :
child=
state "Cast ended; see wireless-display.log"
