#!/bin/bash
set -euo pipefail
version=${OTA_VERSION:?}
base=3.0.6
file=banana-rgds-$base.update.tar
curl -fsSL --retry 3 "https://github.com/$GITHUB_REPOSITORY/releases/download/v$base/$file" -o baseline.tar
echo '1dd03338bb72198a51d33c7acfb5b524584bc9c326dc946ceae86e8979189a48  baseline.tar' | sha256sum -c -
mkdir original ota
sudo tar --numeric-owner -xf baseline.tar -C original
mapfile -t roots < <(find original -type f -name rootfs.squashfs)
test "${#roots[@]}" -eq 1
dir=$(dirname "${roots[0]}")
test "$(cat "$dir/board")" = rgds
test "$(cat "$dir/VERSION")" = "$base"
(cd "$dir"; sha256sum -c sha256sums)
sudo unsquashfs -d rootfs "$dir/rootfs.squashfs"
sudo unsquashfs -d old-rootfs "$dir/rootfs.squashfs"
needed() { readelf -d "$1" | sed -n 's/.*Shared library: \[\([^]]*\)\].*/\1/p' | sort; }
ui=native-ui/banana-ui
readelf -h "$ui" | grep 'Machine:.*AArch64'
diff -u <(needed old-rootfs/usr/bin/banana-ui) <(needed "$ui")
strings "$ui" > /tmp/mikeos-ui-markers
for m in 'MikeOS ' MichaelDS MichaelAdvance Michael64 MichaelGB OriginalMichael SuperMichael MichaelDrive MichaelStation MichaelGeoPocketColor SegaMichael MichaelCast MasterMichael Michaelgear VirtualMichael 'CPAD Games' 'Hidden regions'; do
    grep -Fq "$m" /tmp/mikeos-ui-markers
done
for m in 'AZEEZOS  |  ChatGPT' 'CHATGPT  /  AZEEZOS' 'AzeezOS 3 internal eMMC' 'melonDS (Azeez Enhanced)'; do
    if grep -Fq "$m" /tmp/mikeos-ui-markers; then printf 'Unexpected visible label: %s\n' "$m"; exit 1; fi
done
sudo install -m755 "$ui" rootfs/usr/bin/banana-ui
curl -fsSL --retry 3 'https://raw.githubusercontent.com/azya52/BrickEmuPy/07fca03ac50ce39e13190de4f058ed65d5b6af22/assets/RadioShackStackChallenge.svg' -o reference.svg
sudo python3 tools/mikeos/overlay.py rootfs reference.svg
sh -n rootfs/usr/bin/banana-ui-session
printf '%s\n' "$version" | sudo tee rootfs/etc/banana/version "$dir/VERSION" >/dev/null
sudo rm "$dir/rootfs.squashfs"
sudo mksquashfs rootfs "$dir/rootfs.squashfs" -comp xz -b 131072 -noappend -processors 4
sudo unsquashfs -d verified-rootfs "$dir/rootfs.squashfs"
sudo python3 - <<'PY'
import runpy
from pathlib import Path
manifest=runpy.run_path("tools/gb-top-screen/overlay.py")["manifest"]
a,b=map(lambda n:manifest(Path(n)),("old-rootfs","verified-rootfs"))
changes={p for p in a.keys()|b.keys() if a.get(p)!=b.get(p)}
must={"usr/bin/banana-ui","usr/bin/banana-ui-session","usr/lib/os-release","etc/banana/version","usr/share/banana/themes/mikeos-stack-challenge.json"}
allowed=must|{
 "usr/share/banana/themes/azeez-word.png", "usr/share/banana/themes/dungeon-o-badge.png",
 "usr/share/banana/themes/dungeon-o-menu-badge.png", "usr/share/banana/themes/mikeos-stack-source.txt",
 "usr/share/banana/themes/mikeos-stack.png", "usr/share/banana/themes/mikeos-radio.png",
 "usr/share/banana/splash/dungeon-o-final.png","usr/share/banana/splash/stack-word-bottom.png"}
for p in changes:
    if p=="usr/share/banana/mikeos-splash" or p.startswith("usr/share/banana/mikeos-splash/"): continue
    if p.startswith("usr/share/banana/themes/") and p.endswith(".json") and p in a and p in b:
        orig=Path("old-rootfs",p).read_text(); new=Path("verified-rootfs",p).read_text()
        assert new==orig.replace('"name": "AzeezOS', '"name": "MikeOS', 1), p
        continue
    assert p in allowed,p
assert must<=changes,(must,changes)
assert a["usr/share/banana/themes/dungeon_o_badge_preview.svg"]==b["usr/share/banana/themes/dungeon_o_badge_preview.svg"]
PY
(cd "$dir"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
sudo tar --numeric-owner -cf "ota/banana-rgds-$version.update.tar" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/banana-rgds-$version.update.tar"
test "$(stat -c %s "ota/banana-rgds-$version.update.tar")" -le 268435456
(cd ota; sha256sum *.update.tar > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
