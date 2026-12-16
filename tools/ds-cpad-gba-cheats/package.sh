#!/bin/bash
set -euo pipefail
version=${OTA_VERSION:?}
base=3.0.2
file=banana-rgds-$base.update.tar
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/v$base/$file" -o baseline.tar
echo "894876b6bb4e1b5d7223fdd1ef1aa775cd9c7c6a21d360bcf3e53d0afa1dbc31  baseline.tar" | sha256sum -c -
mkdir -p original ota
sudo tar --numeric-owner -xf baseline.tar -C original
mapfile -t roots < <(find original -type f -name rootfs.squashfs)
test "${#roots[@]}" -eq 1
dir=$(dirname "${roots[0]}")
test "$(cat "$dir/board")" = rgds
test "$(cat "$dir/VERSION")" = "$base"
(cd "$dir"; sha256sum -c sha256sums)
sudo unsquashfs -d rootfs "$dir/rootfs.squashfs"
sudo unsquashfs -d old-rootfs "$dir/rootfs.squashfs"
needed() { readelf -d "$1" | sed -n 's/.*Shared library: \[\([^]]*\)\]/\1/p' | sort; }
gba=native-gba/t2mgba
readelf -h "$gba" | grep 'Machine:.*AArch64'
diff -u <(needed old-rootfs/usr/bin/t2mgba) <(needed "$gba")
for marker in 'TAP FOR MENU' 'LAYERS' 'T2MGBA_PREFS_FILE' 'extended_layers' 'ON: LCD  EXTEND: LCD + MARGIN'; do
  strings "$gba" | grep -F "$marker" >/dev/null
done
if strings "$gba" | grep -F 'CHANGING RESOLUTION' >/dev/null; then
  echo 'In-game resolution restart unexpectedly retained' >&2
  exit 1
fi
ui=native-ui/banana-ui
readelf -h "$ui" | grep 'Machine:.*AArch64'
diff -u <(needed old-rootfs/usr/bin/banana-ui) <(needed "$ui")
for marker in 'CPAD Games' 'All Games' 'CPAD stick' 'Hidden regions'; do
  strings "$ui" | grep -F "$marker" >/dev/null
done
ds=native-ds/bananads
readelf -h "$ds" | grep 'Machine:.*AArch64'
diff -u <(needed old-rootfs/usr/bin/bananads) <(needed "$ds")
for marker in 'Engine A: BG0 / 3D' 'Engine B: OBJ' 'usrcheat-analog.dat'; do
  strings "$ds" | grep -F "$marker" >/dev/null
done
sh -n native-gba/run-t2mgba
sudo install -m755 "$ds" rootfs/usr/bin/bananads
curl -fsSL --retry 3 'https://raw.githubusercontent.com/libretro/libretro-database/f89f09cbe13f9f7863ecf20d0ebf2c5ce53be029/metadat/no-intro/Nintendo%20-%20Game%20Boy%20Advance.dat' -o gba-no-intro.dat
printf '%s  %s\n' 6b54ff4f66f3ffdca0dd0dd4fc2bb855e016faf2dd58a5017db20c7b30171b06 gba-no-intro.dat | sha256sum -c -
sudo python3 tools/ds-cpad-gba-cheats/index.py rootfs/usr/share/banana/gba-cheats/native gba-no-intro.dat rootfs/usr/share/azeez-gba-cheats
sudo install -m755 "$ui" rootfs/usr/bin/banana-ui
sudo install -m755 "$gba" rootfs/usr/bin/t2mgba
sudo install -m755 native-gba/run-t2mgba rootfs/usr/libexec/banana/run-t2mgba
printf '%s\n' "$version" | sudo tee rootfs/etc/banana/version "$dir/VERSION" >/dev/null
sudo rm "$dir/rootfs.squashfs"
sudo mksquashfs rootfs "$dir/rootfs.squashfs" -comp xz -b 131072 -noappend -processors 4
sudo unsquashfs -d verified-rootfs "$dir/rootfs.squashfs"
sudo python3 - <<'PY'
import runpy
from pathlib import Path
manifest=runpy.run_path("tools/gb-top-screen/overlay.py")["manifest"]
a,b=map(lambda n:manifest(Path(n)),("old-rootfs","verified-rootfs"))
changed={p for p in a.keys()|b.keys() if a.get(p)!=b.get(p)}
targets={"usr/bin/t2mgba","usr/bin/banana-ui","usr/bin/bananads","etc/banana/version","usr/libexec/banana/run-t2mgba"}
new_index={p for p in changed if p=="usr/share/azeez-gba-cheats" or p.startswith("usr/share/azeez-gba-cheats/")}
import re
assert len(new_index)>=101 and all(p not in a for p in new_index), new_index
assert all(p=="usr/share/azeez-gba-cheats" or re.fullmatch(r"usr/share/azeez-gba-cheats/[0-9A-F]{8}\.cht",p) for p in new_index), new_index
assert changed-new_index==targets,(changed-new_index,targets)
PY
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
(cd ota; sha256sum *.update.tar > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
