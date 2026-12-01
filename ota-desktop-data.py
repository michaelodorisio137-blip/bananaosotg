#!/usr/bin/env python3
"""Move the desktop payload to persistent data without changing the old updater."""
from pathlib import Path
import sys, subprocess
root, package = map(Path, sys.argv[1:])
share = root / "usr/share/azdesktop"
lib = root / "usr/libexec/banana"
hashes = {name: digest for digest, name in (line.split() for line in (share / "SHA256SUMS").read_text().splitlines())}
runtime = "runtime-" + hashes["runtime.squashfs"] + ".squashfs"
(share / "runtime-name").write_text(runtime + "\n")
(share / "ota-member").write_text(package.name + "\n")
prepare = r'''#!/bin/sh
set -eu
D=${AZ_DESKTOP_DATA:-/data/banana/desktop}
S=${AZ_DESKTOP_SHARE:-/usr/share/azdesktop}
mkdir -p "$D"
exec 8>"$D/.prepare.lock"
flock 8
runtime=$(cat "$S/runtime-name")
member=$(cat "$S/ota-member")
rh=$(awk '$2=="runtime.squashfs"{print $1}' "$S/SHA256SUMS")
hh=$(awk '$2=="home.ext4"{print $1}' "$S/SHA256SUMS")
P=${AZ_DESKTOP_OTA:-/data/banana/updates/banana-rgds-$(cat /etc/banana/version).update.tar}
check() { [ -f "$2" ] && [ "$(sha256sum "$2" | cut -d ' ' -f1)" = "$1" ]; }
trap 'rm -f "$D/$runtime.new" "$D/home.ext4.new" "$D/home.ext4.gz.new"' EXIT
if ! check "$rh" "$D/$runtime"; then
    [ -f "$P" ] || { echo "Desktop setup needs the downloaded OTA archive: $P" >&2; exit 1; }
    echo "Preparing desktop runtime from the installed OTA"
    tar -xOf "$P" "$member/desktop-runtime.squashfs" > "$D/$runtime.new"
    check "$rh" "$D/$runtime.new" || { echo "Desktop runtime checksum mismatch" >&2; exit 1; }
    sync
    mv -f "$D/$runtime.new" "$D/$runtime"
fi
if [ ! -f "$D/home.ext4" ]; then
    [ -f "$P" ] || { echo "Desktop setup needs the downloaded OTA archive: $P" >&2; exit 1; }
    tar -xOf "$P" "$member/desktop-home.ext4.gz" > "$D/home.ext4.gz.new"
    gzip -dc "$D/home.ext4.gz.new" > "$D/home.ext4.new"
    check "$hh" "$D/home.ext4.new" || { echo "Desktop home seed checksum mismatch" >&2; exit 1; }
    sync
    mv -f "$D/home.ext4.new" "$D/home.ext4"
fi
sync
'''
p = lib / "prepare-azdesktop"
p.write_text(prepare)
p.chmod(0o755)
session = lib / "desktop-session"
s = session.read_text()
old = 'mount -t squashfs -o loop,ro "$S/runtime.squashfs" "$R"'
assert s.count(old) == 1
s = s.replace(old, 'runtime=$(cat "$S/runtime-name")\nmount -t squashfs -o loop,ro "$D/$runtime" "$R"')
start = s.index('if [ ! -f "$D/home.ext4" ]; then')
end = s.index('\nfi\n', start) + len('\nfi\n')
s = s[:start] + '[ -f "$D/home.ext4" ] || exit 1\n' + s[end:]
session.write_text(s)
launcher = lib / "run-azdesktop"
s = launcher.read_text()
old = 'exec unshare '
assert s.count(old) == 1
s = s.replace(old, '/usr/libexec/banana/prepare-azdesktop >>/data/banana/launch-logs/desktop.log 2>&1 || exit 1\nexec unshare ', 1)
launcher.write_text(s)
for p in (session, launcher, lib / "prepare-azdesktop"):
    subprocess.run(["sh", "-n", str(p)], check=True)
