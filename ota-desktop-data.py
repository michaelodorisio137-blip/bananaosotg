#!/usr/bin/env python3
"""Move the desktop payload to persistent data without changing the old updater."""
from pathlib import Path
import sys, subprocess, hashlib, gzip, shutil
root, package, source, out = map(Path, sys.argv[1:5])
version = sys.argv[5]
out.mkdir(parents=True, exist_ok=True)
share = root / "usr/share/azdesktop"
lib = root / "usr/libexec/banana"
hashes = {name: digest for digest, name in (line.split() for line in (share / "SHA256SUMS").read_text().splitlines())}
runtime = "runtime-" + hashes["runtime.squashfs"] + ".squashfs"
(share / "runtime-name").write_text(runtime + "\n")
(share / "ota-member").write_text(package.name + "\n")
(share / "asset-url").write_text("https://github.com/michaelodorisio137-blip/bananaosotg/releases/download/v" + version + "/\n")
parts = []
with (source / "runtime.squashfs").open("rb") as f:
    for i in range(1000):
        buf = f.read(16 * 1024 * 1024)
        if not buf:
            break
        name = f"desktop-runtime.part-{i:03d}"
        (out / name).write_bytes(buf)
        parts.append(f"{hashlib.sha256(buf).hexdigest()} {len(buf)} {name}")
    else:
        raise SystemExit("Too many desktop parts")
if not parts:
    raise SystemExit("Empty desktop runtime")
(share / "runtime-parts").write_text("\n".join(parts) + "\n")
home = out / "desktop-home.ext4.gz"
with (source / "home.ext4").open("rb") as src, home.open("wb") as dst:
    with gzip.GzipFile(filename="", fileobj=dst, mode="wb", compresslevel=1, mtime=0) as z:
        shutil.copyfileobj(src, z)
if home.stat().st_size > 16 * 1024 * 1024:
    raise SystemExit("Home seed exceeds chunk limit")
(share / "home-part").write_text(f"{hashlib.sha256(home.read_bytes()).hexdigest()} {home.stat().st_size} {home.name}\n")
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
URL=$(cat "$S/asset-url")
PART="$D/.desktop-part.new"
SPARSE=${AZ_DESKTOP_SPARSE:-/usr/libexec/banana/az-sparse-write}
check() { [ -f "$2" ] && [ "$(sha256sum "$2" | cut -d ' ' -f1)" = "$1" ]; }
trap 'rm -f "$D/$runtime.new" "$D/home.ext4.new" "$PART"' EXIT
fetch_part() {
    hash=$1 size=$2 name=$3
    case "$name" in desktop-runtime.part-[0-9][0-9][0-9]|desktop-home.ext4.gz) ;; *) return 1;; esac
    [ "$size" -gt 0 ] && [ "$size" -le 16777216 ] || return 1
    if [ -n "${AZ_DESKTOP_ASSET_DIR:-}" ]; then
        cp "$AZ_DESKTOP_ASSET_DIR/$name" "$PART"
    elif [ -f "/data/banana/updates/$name" ] && check "$hash" "/data/banana/updates/$name"; then
        cp "/data/banana/updates/$name" "$PART"
    else
        curl --fail --location --retry 2 --connect-timeout 15 --max-time 600 --proto '=https' --proto-redir '=https' --max-filesize "$size" -o "$PART" "$URL$name"
    fi
    [ "$(wc -c < "$PART")" -eq "$size" ] && check "$hash" "$PART" || { echo "Desktop part failed checksum: $name" >&2; return 1; }
}
if ! check "$rh" "$D/$runtime"; then
    echo "Preparing desktop runtime one verified part at a time"
    : > "$D/$runtime.new"
    while read -r hash size name; do
        fetch_part "$hash" "$size" "$name"
        cat "$PART" >> "$D/$runtime.new"
        rm -f "$PART"
    done < "$S/runtime-parts"
    check "$rh" "$D/$runtime.new" || { echo "Desktop runtime checksum mismatch" >&2; exit 1; }
    sync
    mv -f "$D/$runtime.new" "$D/$runtime"
fi
if [ ! -f "$D/home.ext4" ]; then
    read -r hash size name < "$S/home-part"
    fetch_part "$hash" "$size" "$name"
    gzip -dc "$PART" | "$SPARSE" "$D/home.ext4.new"
    check "$hh" "$D/home.ext4.new" || { echo "Desktop home seed checksum mismatch" >&2; exit 1; }
    sync
    mv -f "$D/home.ext4.new" "$D/home.ext4"
    rm -f "$PART"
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
