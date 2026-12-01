#!/bin/bash
set -euo pipefail
ROOT="$PWD/runtime"
OUT="$PWD/desktop-output"
mkdir -p "$OUT"
sudo debootstrap --arch=arm64 --variant=minbase --include=ca-certificates trixie "$ROOT" https://deb.debian.org/debian
sudo cp /etc/resolv.conf "$ROOT/etc/resolv.conf"
sudo chroot "$ROOT" /bin/sh -c 'printf "%s\n" "deb https://deb.debian.org/debian trixie main" "deb https://deb.debian.org/debian-security trixie-security main" "deb https://deb.debian.org/debian trixie-updates main" > /etc/apt/sources.list; apt-get update'
sudo chroot "$ROOT" env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends firefox-esr tigervnc-standalone-server openbox thunar mousepad aria2 python3-gi gir1.2-gtk-3.0 dbus-x11 xauth xvkbd xfonts-base fonts-dejavu-core libsdl2-2.0-0 libegl1 libgl1-mesa-dri libgbm1 libdrm2 libasound2t64 util-linux x11-utils
sudo chroot "$ROOT" useradd -m -u 1000 -s /bin/sh azdesktop
sudo mkdir -p "$ROOT/usr/share/azdesktop" "$ROOT/media/data"/{roms,screenshots,recordings,downloads} "$ROOT/media/usb/roms"
gcc -O2 -Wall -Wextra tools/desktop/suite/viewer.c $(pkg-config --cflags --libs sdl2) -o "$OUT/azdesktop-viewer"
sudo install -m755 "$OUT/azdesktop-viewer" "$ROOT/usr/bin/azdesktop-viewer"
sudo install -m644 tools/desktop/suite/{archive.py,openbox.xml} "$ROOT/usr/share/azdesktop/"
sudo mkdir -p "$ROOT/usr/lib/firefox-esr/distribution"
sudo install -m644 tools/desktop/firefox/distribution/policies.json "$ROOT/usr/lib/firefox-esr/distribution/policies.json"
sudo chroot "$ROOT" /usr/bin/python3 -m py_compile /usr/share/azdesktop/archive.py
sudo chroot "$ROOT" /usr/bin/ldd /usr/bin/azdesktop-viewer | tee "$OUT/ldd.txt"
! grep -q 'not found' "$OUT/ldd.txt"
sudo chroot "$ROOT" dpkg-query -W > "$OUT/PACKAGES"
sudo mount --rbind /dev "$ROOT/dev"
sudo mount --make-rslave "$ROOT/dev"
sudo test -w "$ROOT/dev/shm"
sudo mount -t proc proc "$ROOT/proc"
sudo mount --bind /sys "$ROOT/sys"
sudo mount -o remount,bind,ro "$ROOT/sys"
cleanup(){
    # Only inside the isolated CI PID/mount namespace.
    sudo chroot "$ROOT" pkill -TERM -u azdesktop 2>/dev/null || :
    sleep 1
    sudo chroot "$ROOT" pkill -KILL -u azdesktop 2>/dev/null || :
    for i in $(seq 1 10); do
        if mountpoint -q "$ROOT/sys"; then sudo umount "$ROOT/sys" || :; fi
        if mountpoint -q "$ROOT/proc"; then sudo umount "$ROOT/proc" || :; fi
        if mountpoint -q "$ROOT/dev"; then sudo umount -R "$ROOT/dev" || :; fi
        if ! mountpoint -q "$ROOT/sys" && ! mountpoint -q "$ROOT/proc" && ! mountpoint -q "$ROOT/dev"; then return 0; fi
        sleep 1
    done
    echo 'Desktop smoke-test mounts still busy' >&2
    return 1
}
trap cleanup EXIT
sudo mkdir -p "$ROOT/run/desktop" "$ROOT/tmp/.X11-unix"
sudo chmod 1777 "$ROOT/tmp/.X11-unix"
sudo chown 1000:1000 "$ROOT/run/desktop"
sudo chmod 700 "$ROOT/run/desktop"
sudo chroot "$ROOT" runuser -u azdesktop -- env HOME=/home/azdesktop DISPLAY=:88 XAUTHORITY=/run/desktop/Xauthority sh -c 'xauth add :88 . "$(mcookie)"'
sudo chroot "$ROOT" runuser -u azdesktop -- env HOME=/home/azdesktop Xtigervnc :88 -geometry 640x480 -depth 24 -auth /run/desktop/Xauthority -nolisten tcp -rfbport -1 -rfbunixpath /run/desktop/vnc.sock -rfbunixmode 0600 -SecurityTypes None >"$OUT/xvnc.log" 2>&1 &
for i in $(seq 1 100); do sudo test -S "$ROOT/run/desktop/vnc.sock" && break; sleep .1; done
sudo test -S "$ROOT/run/desktop/vnc.sock"
# A VNC socket alone does not establish that authenticated X11 clients can connect.
for i in $(seq 1 100); do
    if sudo chroot "$ROOT" runuser -u azdesktop -- env DISPLAY=:88 XAUTHORITY=/run/desktop/Xauthority xdpyinfo >/dev/null 2>&1; then break; fi
    sleep .1
done
sudo chroot "$ROOT" runuser -u azdesktop -- env DISPLAY=:88 XAUTHORITY=/run/desktop/Xauthority xdpyinfo >/dev/null
sudo chroot "$ROOT" env SDL_VIDEODRIVER=dummy /usr/bin/azdesktop-viewer /run/desktop/vnc.sock --smoke
# Test the same graphical path as the handheld, not Firefox's separate headless compositor.
sudo install -d -o 1000 -g 1000 -m 700 "$ROOT/home/azdesktop/.mozilla/firefox/az-smoke"
# Register the disposable profile in Firefox’s normal per-user profile registry.
sudo tee "$ROOT/home/azdesktop/.mozilla/firefox/profiles.ini" >/dev/null <<'PROFILES'
[General]
StartWithLastProfile=1
Version=2

[Profile0]
Name=az-smoke
IsRelative=1
Path=az-smoke
Default=1
PROFILES
sudo chown -R 1000:1000 "$ROOT/home/azdesktop/.mozilla"
sudo chroot "$ROOT" runuser -u azdesktop -- env HOME=/home/azdesktop sh -c 'test -w "$HOME/.mozilla/firefox/az-smoke" && touch "$HOME/.mozilla/firefox/az-smoke/.write-test" && rm "$HOME/.mozilla/firefox/az-smoke/.write-test"'
# Start a window manager just as on-device; suppress only first-run distractions in the disposable test profile.
sudo chroot "$ROOT" runuser -u azdesktop -- env HOME=/home/azdesktop DISPLAY=:88 XAUTHORITY=/run/desktop/Xauthority openbox --config-file /usr/share/azdesktop/openbox.xml >"$OUT/openbox.log" 2>&1 &
sudo tee "$ROOT/home/azdesktop/.mozilla/firefox/az-smoke/user.js" >/dev/null <<'PREFS'
user_pref("browser.aboutwelcome.enabled", false);
user_pref("browser.startup.firstrunSkipsHomepage", true);
user_pref("browser.startup.homepage_override.mstone", "ignore");
user_pref("browser.shell.checkDefaultBrowser", false);
user_pref("browser.startup.page", 1);
user_pref("browser.startup.homepage", "file:///tmp/browser-smoke.html");
user_pref("browser.newtabpage.enabled", false);
user_pref("browser.sessionstore.resume_from_crash", false);
user_pref("gfx.webrender.software", true);
user_pref("layers.acceleration.disabled", true);
user_pref("media.hardware-video-decoding.enabled", false);
PREFS
sudo chown 1000:1000 "$ROOT/home/azdesktop/.mozilla/firefox/az-smoke/user.js"
# Check that the X server is ready and that the test user can open the page.
sudo chroot "$ROOT" runuser -u azdesktop -- test -r /home/azdesktop/.mozilla/firefox/az-smoke/user.js
printf '%s\n' '<!doctype html><html><head><title>AzeezOS browser smoke</title></head><body style="margin:0;background:#00ff00"><h1>AzeezOS</h1></body></html>' | sudo tee "$ROOT/tmp/browser-smoke.html" >/dev/null
sudo chroot "$ROOT" runuser -u azdesktop -- env HOME=/home/azdesktop DISPLAY=:88 XAUTHORITY=/run/desktop/Xauthority XDG_RUNTIME_DIR=/run/desktop GDK_BACKEND=x11 MOZ_ENABLE_WAYLAND=0 MOZ_X11_EGL=0 LIBGL_ALWAYS_SOFTWARE=1 MOZ_DISABLE_CONTENT_SANDBOX=1 MOZ_DISABLE_RDD_SANDBOX=1 dbus-run-session -- firefox-esr --no-remote -P az-smoke --kiosk file:///tmp/browser-smoke.html >"$OUT/firefox.log" 2>&1 &
browser=$!
# CI-only sandbox overrides above accommodate the isolated chroot runner; never exported into the packaged runtime.
# Require green pixels from the actual Firefox page in the RFB framebuffer.
if ! sudo chroot "$ROOT" env SDL_VIDEODRIVER=dummy /usr/bin/azdesktop-viewer /run/desktop/vnc.sock --smoke-browser; then
    # Preserve the actual X11 window tree, browser process state and WM logs in the existing diagnostic artifact.
    { echo "=== X11 windows ==="; sudo chroot "$ROOT" runuser -u azdesktop -- env DISPLAY=:88 XAUTHORITY=/run/desktop/Xauthority xwininfo -root -tree || :;
      echo "=== X11 root properties ==="; sudo chroot "$ROOT" runuser -u azdesktop -- env DISPLAY=:88 XAUTHORITY=/run/desktop/Xauthority xprop -root || :;
      echo "=== Openbox ==="; cat "$OUT/openbox.log" || :;
      echo "=== Profile registry ==="; sudo cat "$ROOT/home/azdesktop/.mozilla/firefox/profiles.ini" || :;
      sudo ls -ld "$ROOT/home/azdesktop" "$ROOT/home/azdesktop/.mozilla/firefox/az-smoke" || :;
      echo "=== Processes ==="; sudo chroot "$ROOT" ps -ef || :; } >>"$OUT/firefox.log" 2>&1
    cat "$OUT/firefox.log" "$OUT/xvnc.log"
    exit 1
fi
sudo chroot "$ROOT" pkill -TERM -u azdesktop -x firefox-esr || :
kill "$browser" 2>/dev/null || :
sudo chroot "$ROOT" pkill -TERM -u azdesktop || :
cleanup
wait || :
trap - EXIT
sudo chroot "$ROOT" env DEBIAN_FRONTEND=noninteractive apt-get purge -y x11-utils
sudo chroot "$ROOT" dpkg-query -W > "$OUT/PACKAGES"
sudo chroot "$ROOT" apt-get clean
sudo rm -rf "$ROOT/var/lib/apt/lists/"* "$ROOT/tmp/"* "$ROOT/run/"*
sudo rm -rf "$ROOT/home/azdesktop"
sudo mkdir -p "$ROOT/home/azdesktop"
sudo chown 1000:1000 "$ROOT/home/azdesktop"
sudo chmod 700 "$ROOT/home/azdesktop"
sudo rm -f "$ROOT/etc/resolv.conf";sudo touch "$ROOT/etc/resolv.conf"
mkdir -p profile-seed/azdesktop
sudo chown 1000:1000 profile-seed/azdesktop
sudo chmod 700 profile-seed/azdesktop
truncate -s 512M "$OUT/home.ext4"
sudo mke2fs -q -F -t ext4 -d profile-seed "$OUT/home.ext4"
sudo mksquashfs "$ROOT" "$OUT/runtime.squashfs" -comp xz -b 131072 -noappend -processors 4
sudo chown "$(id -u):$(id -g)" "$OUT/"*
(cd "$OUT"; sha256sum runtime.squashfs home.ext4 PACKAGES > SHA256SUMS; sha256sum -c SHA256SUMS)
