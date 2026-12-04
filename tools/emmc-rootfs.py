#!/usr/bin/env python3
"""Internal RG DS candidate: boot from unique eMMC roots; SD ROMs read-only."""
from pathlib import Path
import sys, subprocess
root = Path(sys.argv[1])
p = root / "etc/init.d/rcS"
s = p.read_text()
old = "SLOT=a; grep -q 'root=PARTLABEL=banana-root-b' /proc/cmdline && SLOT=b"
new = "SLOT=a; grep -Eq 'root=PARTLABEL=(banana-root-b|azeez-emmc-root-b)( |$)' /proc/cmdline && SLOT=b"
assert s.count(old) == 1, "slot detection changed"
s = s.replace(old, new, 1)
anchor = "\n/usr/libexec/banana/data-layout\n"
assert s.count(anchor) == 1, "data layout anchor changed"
s = s.replace(anchor, anchor + '/usr/libexec/banana/azeez-emmc-romsd "$DISK" || :\n', 1)
p.write_text(s)
helper = root / "usr/libexec/banana/azeez-emmc-romsd"
helper.write_text(r'''#!/bin/sh
# SD storage only. Never repair, repartition, or format a removable card.
set -eu
disk=$1
[ "$(cat "/sys/class/block/$(basename "$disk")/device/type" 2>/dev/null)" = MMC ] || exit 0
target=
for d in /sys/class/block/mmcblk*; do
    [ -f "$d/device/type" ] || continue
    name=$(basename "$d")
    case "$name" in *p[0-9]*|*boot*|*rpmb*) continue;; esac
    [ "$(cat "$d/device/type")" = SD ] || continue
    [ -z "$target" ] || exit 1
    target=$name
done
[ -n "$target" ] || exit 0
mountpoint=/run/azeez-romsd
mkdir -p "$mountpoint" /data/roms
for part in "/dev/$target"p4 "/dev/$target"p1 "/dev/$target"; do
    [ -b "$part" ] || continue
    mount -t exfat -o ro,noatime "$part" "$mountpoint" 2>/dev/null ||
        mount -t vfat -o ro,noatime "$part" "$mountpoint" 2>/dev/null || continue
    if [ -d "$mountpoint/roms" ]; then
        if mount -o bind "$mountpoint/roms" /data/roms; then
            printf '%s\n' "$part" > /run/banana/azeez-romsd
            exit 0
        fi
    fi
    umount "$mountpoint" || exit 1
done
exit 0
''')
helper.chmod(0o755)
for f in (p, helper):
    subprocess.run(["sh", "-n", str(f)], check=True)
print("eMMC root slots and read-only SD ROM storage integrated")
