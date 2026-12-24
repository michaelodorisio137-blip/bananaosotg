#!/usr/bin/env bash
# Exact assembled component virtual-hardware validation. Not a TV test.
# Usage: verify-candidate.sh ROOTFS GRAB_STAGE MENU_STAGE RUNTIME_STAGE TEST_RECEIVER
set -euo pipefail
root=$(realpath "$1"); grab=$(realpath "$2"); menu=$(realpath "$3"); runtime=$(realpath "$4"); rxbin=$(realpath "$5")
for d in "$grab" "$menu" "$runtime"; do
  (cd "$d"; sha256sum -c SHA256SUMS)
  test -z "$(find "$d/usr" -type l)"
done
for d in "$grab" "$menu" "$runtime"; do sudo cp -a "$d/usr/." "$root/usr/"; done
D=/run/banana/mikeos-airplay
sudo mkdir -p "$root$D" "$root/dev" "$root/proc"
sudo chmod 700 "$root$D"
sudo mount --bind /dev "$root/dev"
sudo mount -t proc proc "$root/proc"
rx=
cleanup(){
  if [[ -n "$rx" ]]; then kill "$rx" 2>/dev/null || true;wait "$rx" 2>/dev/null || true;fi
  sudo umount "$root/proc"
  sudo umount "$root/dev"
}
trap cleanup EXIT
# Retain actual baseline loader and dependencies. No chroot changes outside
# the isolated candidate tree.
sudo chroot "$root" /usr/libexec/banana/airplay/grab -version
sudo chroot "$root" /usr/libexec/banana/airplay/doubletake -version
for profile in modern lg; do
  extra=(); if [[ "$profile" == lg ]]; then extra=(-accept-ntp-fallback); fi
  "$rxbin" -profile "$profile" "${extra[@]}" -device-id AB:CD:EF:12:34:56 -stats-interval 1s > "receiver-$profile.log" 2>&1 &
  rx=$!
  sleep 2; kill -0 "$rx"
  ffmpeg -hide_banner -loglevel error -re -f lavfi -i testsrc2=size=640x480:rate=30 -t 10 -pix_fmt yuv420p -f rawvideo pipe:1 |
    sudo chroot "$root" /usr/libexec/banana/airplay/grab -hide_banner -loglevel error -f rawvideo -pix_fmt yuv420p -video_size 640x480 -framerate 30 -i pipe:0 -f s16le -ar 48000 -ac 2 -i /dev/zero -t 10 -c:v rawvideo -pix_fmt yuv420p -c:a pcm_s16le -f matroska pipe:1 |
    timeout 60 sudo chroot "$root" /usr/libexec/banana/airplay/doubletake -target 127.0.0.1 -port 7000 -device-id AB:CD:EF:12:34:56 -creds "$D/test-$profile-credentials.json" -video-source - -s 640x480@30 -hwaccel none -video-codec h264 2>&1 | tee "sender-$profile.log"
  sleep 2
  kill -INT "$rx"; wait "$rx";rx=
  grep MIKEOS_AIRPLAY_MEDIA_READY "sender-$profile.log"
  python3 - "$profile" <<'PY2'
import re,sys
profile=sys.argv[1]
s=open('receiver-'+profile+'.log').read().splitlines()[-1]
assert s.startswith('final stats:'),s
def get(k):return int(re.search(r'\b'+k+r'=(\d+)',s)[1])
assert get('video_played')>=285,s
assert get('audio_played')>=400000,s
for k in ('video_crypto_errors','decode_errors','timestamp_errors','missing_samples','lost'):
    assert get(k)==0,s
if profile=='lg':assert get('connections')>=2,'LG fixture must actually exercise authenticated PTP→NTP fallback: '+s
print(profile,s)
PY2
  sudo rm -f "$root$D/test-$profile-credentials.json"
done
sudo rm -f "$root$D/gst.registry"
echo 'PASS: actual firmware loader, both native ARM64 stage binaries, raw media pipeline, modern and explicit LG incomplete-PTP fallback profiles and audio decode.'
