#!/bin/bash
set -euo pipefail
BASE="v3.0.0-dev.49391146898"
FILE="banana-rgds-${BASE#v}.update.tar"
mkdir -p base ota original
gh release download "$BASE" -D base -p "$FILE" -p SHA256SUMS-rgds.txt
printf '%s  %s\n' 3695081b82232dfbb696e16a1df89ec1c01a909d7833e848ee45f45710fdd240 "base/$FILE" | sha256sum -c -
(cd base; sha256sum -c SHA256SUMS-rgds.txt)
sudo tar --numeric-owner -xf "base/$FILE" -C original
mapfile -t roots < <(find original -type f -name rootfs.squashfs)
test "${#roots[@]}" -eq 1
dir=$(dirname "${roots[0]}")
test "$(cat "$dir/board")" = rgds
test "$(cat "$dir/VERSION")" = "${BASE#v}"
(cd "$dir"; sha256sum -c sha256sums)
sudo unsquashfs -d rootfs "$dir/rootfs.squashfs"
sudo unsquashfs -d old-rootfs "$dir/rootfs.squashfs"
(cd mac-component; sha256sum -c SHA256SUMS)
sudo python3 tools/mac68k/attach.py rootfs mac-component
testhome=$(mktemp -d)
HOME="$testhome" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 15s qemu-aarch64 -L rootfs rootfs/usr/bin/BasiliskII --help > "$testhome/help" 2>&1 || test "$?" -eq 1
grep -Fi 'Basilisk II' "$testhome/help"
version=3.0.0-dev.$GITHUB_RUN_ID
printf '%s\n' "$version" | sudo tee rootfs/etc/banana/version "$dir/VERSION" >/dev/null
sudo rm "$dir/rootfs.squashfs"
sudo mksquashfs rootfs "$dir/rootfs.squashfs" -comp xz -b 131072 -noappend -processors 4
test "$(stat -c %s "$dir/rootfs.squashfs")" -le 268435456
sudo unsquashfs -d verified-rootfs "$dir/rootfs.squashfs"
sudo python3 tools/mac68k/verify.py old-rootfs verified-rootfs
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
cp mac-component/macemu-corresponding-source.tar.gz ota/
(cd ota; sha256sum *.update.tar macemu-corresponding-source.tar.gz > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
