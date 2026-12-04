#!/bin/bash
set -euo pipefail
test "$#" = 3
ota=$(realpath "$1")
loader=$(realpath "$2")
out=$(realpath -m "$3")
mkdir -p "$out"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
tar -xf "$ota" -C "$work"
pkg=$(find "$work" -type f -name rootfs.squashfs -printf '%h\n')
test -d "$pkg"
test "$(cat "$pkg/board")" = rgds
(cd "$pkg"; sha256sum -c sha256sums)
dtb=rk3568-anbernic-rg-ds.dtb
test -s "$pkg/$dtb"
unsquashfs -d "$work/rootfs" "$pkg/rootfs.squashfs"
python3 "$(dirname "$0")/emmc-rootfs.py" "$work/rootfs"
mksquashfs "$work/rootfs" "$work/internal.squashfs" -comp xz -b 131072 -noappend -processors 4
test "$(stat -c %s "$work/internal.squashfs")" -le $((256*1024*1024))
test "$(stat -c %s "$loader")" -lt $((16*1024*1024-32768))
truncate -s 64M "$work/boot.fat"
mkfs.vfat -n AZEMMCBOOT "$work/boot.fat"
mmd -i "$work/boot.fat" ::a ::b ::extlinux
for slot in a b; do
    mcopy -i "$work/boot.fat" "$pkg/Image" "::/$slot/Image"
    mcopy -i "$work/boot.fat" "$pkg/$dtb" "::/$slot/$dtb"
done
{
    printf 'DEFAULT a\nTIMEOUT 0\nPROMPT 0\n'
    for slot in a b; do
        printf 'LABEL %s\n  LINUX /%s/Image\n  FDT /%s/%s\n' "$slot" "$slot" "$slot" "$dtb"
        printf '  APPEND root=PARTLABEL=azeez-emmc-root-%s rootfstype=squashfs ro rootwait quiet loglevel=3 console=ttyS2,1500000 init=/sbin/init rcupdate.rcu_expedited=1 cpufreq.default_governor=performance driver_async_probe=Goodix-TS\n' "$slot"
    done
} > "$work/extlinux.conf"
mcopy -i "$work/boot.fat" "$work/extlinux.conf" ::/extlinux/extlinux.conf
mcopy -i "$work/boot.fat" ::/extlinux/extlinux.conf "$work/check.conf"
cmp "$work/extlinux.conf" "$work/check.conf"
img="$out/azeezos3-rgds-emmc-EXPERIMENTAL.img"
truncate -s 600M "$img"
sgdisk --clear --set-alignment=1 \
    --new=1:32768:163839 --typecode=1:0700 --change-name=1:azeez-emmc-boot --attributes=1:set:2 \
    --new=2:163840:688127 --typecode=2:8300 --change-name=2:azeez-emmc-root-a \
    --new=3:688128:1212415 --typecode=3:8300 --change-name=3:azeez-emmc-root-b "$img"
dd if="$loader" of="$img" bs=512 seek=64 conv=notrunc status=none
dd if="$work/boot.fat" of="$img" bs=1M seek=16 conv=notrunc status=none
for offset in 80 336; do
    dd if="$work/internal.squashfs" of="$img" bs=1M seek="$offset" conv=notrunc status=none
    cmp -n "$(stat -c %s "$work/internal.squashfs")" "$work/internal.squashfs" "$img" 0 "$((offset*1024*1024))"
done
sgdisk --verify "$img"
sgdisk --print "$img" > "$out/partition-layout.txt"
cp "$work/extlinux.conf" "$out/extlinux.conf"
cp "$(dirname "$0")/EMMC-README.md" "$out/"
(cd "$out"; sha256sum *.img > SHA256SUMS-raw.txt)
gzip -1 "$img"
(cd "$out"; gzip -t *.img.gz; sha256sum *.img.gz > SHA256SUMS.txt)
