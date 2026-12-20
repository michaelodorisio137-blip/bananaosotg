#!/bin/bash
set -euo pipefail
base=3.0.23
url="https://github.com/$GITHUB_REPOSITORY/releases/download/v$base"
curl -fsSL --retry 4 "$url/banana-rgds-$base.update.tar" -o baseline.tar
echo '6f3e32a146121782e85fcb57bdc0233d79aced7352114da11268999aade2c306  baseline.tar' | sha256sum -c -
mkdir -p original staged
sudo tar --numeric-owner -xf baseline.tar -C original
mapfile -t roots < <(find original -type f -name rootfs.squashfs)
test "${#roots[@]}" -eq 1
dir=$(dirname "${roots[0]}")
test "$(cat "$dir/board")" = rgds
test "$(cat "$dir/VERSION")" = "$base"
(cd "$dir"; sha256sum -c sha256sums)
sudo unsquashfs -no-progress -d rootfs "$dir/rootfs.squashfs"
sudo unsquashfs -no-progress -d original-root "$dir/rootfs.squashfs"
sudo env PYTHONDONTWRITEBYTECODE=1 python3 tools/diagnostics-ota/overlay.py rootfs
cmp original-root/etc/banana/version rootfs/etc/banana/version
sh -n rootfs/etc/init.d/rcS
for f in rootfs/usr/libexec/banana/run-*.diagnostics-original; do
    shim="${f%.diagnostics-original}"
    cmp "$f" "original-root/${shim#rootfs/}"
    sh -n "$shim"
done
menu=ui-recipes/BananaLinux/output/rgds/target/usr/bin/banana-ui
readelf -h "$menu" | grep 'Machine:.*AArch64'
strings "$menu" > /tmp/diagnostics-ui-markers
for label in 'Send diagnostics' 'Check for updates' 'Beta channel' 'Michael64 Experimental: 64DD' 'Michael64 Experimental: cartridge test' 'MichaelDS'; do
    grep -Fq "$label" /tmp/diagnostics-ui-markers
done
needed() { readelf -d "$1" | sed -n 's/.*Shared library: \[\([^]]*\)\].*/\1/p' | sort; }
# Older link recipes can also list the already-active ELF interpreter as
# DT_NEEDED. Require the same absolute interpreter and real library set.
interpreter() { readelf -lW "$1" | sed -n 's/.*Requesting program interpreter: \([^]]*\)].*/\1/p'; }
original_interp=$(interpreter original-root/usr/bin/banana-ui)
test "$original_interp" = /lib/ld-linux-aarch64.so.1
test "$(interpreter "$menu")" = "$original_interp"
loader=${original_interp##*/}
runtime_needed() { needed "$1" | awk -v loader="$loader" '$0 != loader'; }
diff -u <(runtime_needed original-root/usr/bin/banana-ui) <(runtime_needed "$menu")
sudo install -m755 "$menu" rootfs/usr/bin/banana-ui
# A CI artifact, deliberately not an installable/signed release.
sudo mksquashfs rootfs staged/rootfs.squashfs -comp xz -b 131072 -noappend -processors 4 -no-progress
sudo unsquashfs -no-progress -d verified-root staged/rootfs.squashfs
sudo env PYTHONDONTWRITEBYTECODE=1 python3 - <<'PY'
from pathlib import Path
import runpy
manifest = runpy.run_path("tools/gb-top-screen/overlay.py")["manifest"]
before, after = (manifest(Path(p)) for p in ("original-root","verified-root"))
changed = {p for p in before.keys() | after.keys() if before.get(p) != after.get(p)}
prefix = "usr/libexec/banana/"
launchers = {p for p in before if p.startswith(prefix+"run-")}
allowed = launchers | {p+".diagnostics-original" for p in launchers} | {
    "etc/init.d/rcS", "usr/bin/banana-ui", prefix+"mikeos-diagnostics"}
assert changed == allowed,(changed-allowed,allowed-changed)
assert all(before[p] == after[p+".diagnostics-original"] for p in launchers)
print("PASS: only the menu, startup hook and diagnostic launch shims changed.")
PY
(cd staged; sha256sum rootfs.squashfs > SHA256SUMS; sha256sum -c SHA256SUMS)
