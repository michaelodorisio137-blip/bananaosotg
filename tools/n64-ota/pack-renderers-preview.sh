#!/bin/bash
set -euo pipefail
base_tag=v3.0.0-dev.49380086072
base_sha=7c1f20a8e2cd3b0566b2625e7bd80b861a6c8b05
gh api "repos/$GITHUB_REPOSITORY/releases/tags/$base_tag" --jq '(.draft|tostring) + " " + .target_commitish' | grep -Fx "false $base_sha"
mkdir -p base out original
file="banana-rgds-${base_tag#v}.update.tar"
gh release download "$base_tag" -D base -p "$file" -p SHA256SUMS-rgds.txt
grep -F "  $file" base/SHA256SUMS-rgds.txt | (cd base; sha256sum -c -)
printf '%s  %s\n' 6a2d597d7b7daa112f0382ce0a07f8697dc1159f70ec0074460d078a0ee711cd "base/$file" | sha256sum -c -
sudo tar --numeric-owner -xf "base/$file" -C original
mapfile -t roots < <(find original -type f -name rootfs.squashfs)
test "${#roots[@]}" -eq 1
dir=$(dirname "${roots[0]}")
test "$(cat "$dir/board")" = rgds
test "$(cat "$dir/VERSION")" = "${base_tag#v}"
(cd "$dir"; sha256sum -c sha256sums)
sudo unsquashfs -d rootfs "$dir/rootfs.squashfs"
sudo unsquashfs -d old-rootfs "$dir/rootfs.squashfs"
test "$(cat n64-native-output/SOURCE-COMMIT)" = "$GITHUB_SHA"
(cd n64-native-output; sha256sum -c SHA256SUMS)
python3 tools/n64-ota/test_rom_geometry.py
python3 tools/n64-ota/test-launch.py
python3 tools/n64-ota/test-companion.py
for lib in mupen64plus-video-GLideN64.so mupen64plus-video-parallel.so rgds-vulkan-display.so rgds-n64-companion.so; do
    readelf -h "n64-native-output/lib/$lib" | grep 'Machine:.*AArch64'
    sudo install -m755 "n64-native-output/lib/$lib" rootfs/usr/lib/azeez-n64/lib/
done
sudo install -m755 n64-ui/banana-ui rootfs/usr/bin/banana-ui
sudo install -m644 tools/n64-ota/rom_geometry.py rootfs/usr/libexec/banana/
sudo install -m755 tools/n64-ota/run-n64-standalone rootfs/usr/libexec/banana/run-n64-standalone
version=3.0.0-dev.$GITHUB_RUN_ID
printf '%s\n' "$version" | sudo tee rootfs/etc/banana/version "$dir/VERSION" >/dev/null
sudo rm "$dir/rootfs.squashfs"
sudo mksquashfs rootfs "$dir/rootfs.squashfs" -comp xz -b 131072 -noappend -processors 4
test "$(stat -c %s "$dir/rootfs.squashfs")" -le 268435456
sudo unsquashfs -d verified-rootfs "$dir/rootfs.squashfs"
sudo python3 tools/n64-ota/verify-renderers-preview.py old-rootfs verified-rootfs
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "out/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "out/banana-rgds-$version.update.tar"
test "$(stat -c %s "out/banana-rgds-$version.update.tar")" -le 268435456
(cd out; sha256sum *.update.tar > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
