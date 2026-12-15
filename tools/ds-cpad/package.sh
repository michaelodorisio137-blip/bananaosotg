#!/bin/bash
set -euo pipefail
tag=v3.0.0-dev.49425830153
base="banana-rgds-3.0.0-dev.49425830153.update.tar"
mkdir -p original ota
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/$tag/$base" -o baseline.tar
echo "642ffe263986e3fc931d48cc19bc4b8ade1c11f0c6a5c10122266caca2e5b14b  baseline.tar" | sha256sum -c -
sudo tar --numeric-owner -xf baseline.tar -C original
mapfile -t roots < <(find original -type f -name rootfs.squashfs)
test "${#roots[@]}" -eq 1
dir=$(dirname "${roots[0]}")
test "$(cat "$dir/board")" = rgds
test "$(cat "$dir/VERSION")" = 3.0.0-dev.49425830153
(cd "$dir"; sha256sum -c sha256sums)
sudo unsquashfs -d rootfs "$dir/rootfs.squashfs"
sudo unsquashfs -d old-rootfs "$dir/rootfs.squashfs"
bin=component-output/usr/bin/bananads
for sym in '[az-cpad]' 'usrcheat-analog.dat' 'native 480p: no frame discard' '[az-mali]'; do strings "$bin" | grep -F "$sym" >/dev/null; done
needed() { readelf -d "$1" | sed -n 's/.*Shared library: \[\([^]]*\)\]/\1/p'|sort; }
diff -u <(needed old-rootfs/usr/bin/bananads) <(needed "$bin")
sudo install -m755 "$bin" rootfs/usr/bin/bananads
sudo install -m755 tools/ds-cpad/fetch-catalog.sh rootfs/usr/libexec/banana/fetch-ds-analog-catalog
sudo python3 - <<'PY'
from pathlib import Path
p=Path("rootfs/usr/libexec/banana/run-bananads")
s=p.read_text()
anchor='exec /usr/bin/bananads "$ROM"'
assert s.count(anchor)==1
p.write_text(s.replace(anchor, '/usr/libexec/banana/fetch-ds-analog-catalog >>"$L/analog-catalog.log" 2>&1 || true\n'+anchor))
PY
sh -n rootfs/usr/libexec/banana/run-bananads
version=3.0.0-dev.$GITHUB_RUN_ID
printf '%s\n' "$version" | sudo tee rootfs/etc/banana/version "$dir/VERSION" >/dev/null
sudo rm "$dir/rootfs.squashfs"
sudo mksquashfs rootfs "$dir/rootfs.squashfs" -comp xz -b 131072 -noappend -processors 4
sudo unsquashfs -d verified-rootfs "$dir/rootfs.squashfs"
sudo python3 - <<'PY'
import runpy
from pathlib import Path
manifest=runpy.run_path("tools/gb-top-screen/overlay.py")["manifest"]
a,b=map(lambda n:manifest(Path(n)),("old-rootfs","verified-rootfs"))
assert {p for p in a.keys()|b.keys() if a.get(p)!=b.get(p)}=={
 'usr/bin/bananads','usr/libexec/banana/run-bananads',
 'usr/libexec/banana/fetch-ds-analog-catalog','etc/banana/version'}
PY
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
(cd ota; sha256sum *.update.tar > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
