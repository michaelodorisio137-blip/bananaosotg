set -euxo pipefail
test "$(uname -m)" = aarch64
sudo apt-get update -qq
sudo apt-get install -y cmake build-essential libdrm-dev libasound2-dev libfreetype6-dev zlib1g-dev libgbm-dev libegl-dev libgles-dev libgl1-mesa-dri libegl-mesa0 squashfs-tools pkg-config libssl-dev libsdl2-dev clang lld
test "$(gh api "repos/$GITHUB_REPOSITORY/releases/latest" --jq .tag_name)" = v3.0.28.79
p="$PWD/tools/mikeos-32880-palette-camera"
mkdir ota evidence original ui-src out board-links
gh release download v3.0.28.79 -R "$GITHUB_REPOSITORY" -D ota
(cd ota; sha256sum -c "$p/32879-SHA256SUMS.txt")
test "$(find ota -maxdepth 1 -type f | wc -l)" -eq 51
old=banana-rgds-3.0.28.79.update.tar
new=banana-rgds-3.0.28.80.update.tar
sudo tar --numeric-owner -xf "ota/$old" -C original
root="$(find original -type f -name rootfs.squashfs -print -quit)"
dir=$(dirname "$root")
test "$(cat "$dir/board")" = rgds
test "$(cat "$dir/VERSION")" = 3.0.28.79
(cd "$dir"; sha256sum -c sha256sums; sha256sum Image *.dtb > "$GITHUB_WORKSPACE/evidence/boot-sha256")
sudo cp "$root" baseline.squashfs
sudo unsquashfs -no-progress -d rootfs "$root"
board="$PWD/rootfs"
mkdir gb
tar xzf ota/gameman-hidden-start-corresponding-source.tar.gz -C gb
(cd gb; patch --fuzz=0 -p1 < "$p/smbdx-blue.patch")
clang -O2 -D_GNU_SOURCE -DGB_INTERNAL -Igb/SameBoy "$p/test-dx-blue.c" -o test-dx-blue
./test-dx-blue | tee evidence/smbdx-blue.log
clang -O2 -D_GNU_SOURCE -Igb/SameBoy -Igb/native-gb gb/recipe/mikeos-32879-dkc-gbc-retail/test-dkc-boundary.c -o test-dkc-boundary
./test-dkc-boundary | tee evidence/dkc-boundary.log
defs=(-DGB_INTERNAL -D_GNU_SOURCE -DGB_VERSION='"1.0.1"' -DGB_COPYRIGHT_YEAR='"2026"')
clang -O2 -std=c11 -D_GNU_SOURCE -DGB_INTERNAL -Igb/native-gb -Igb/SameBoy "$PWD/gb/recipe/mikeos-32876-variant-tools/test-palette-chord.c" -o test-palette-chord
./test-palette-chord | tee evidence/wario-palette.log
for t in test-wl2 test-session-tools test-cheat-db; do
  clang -O2 "${defs[@]}" -Igb/SameBoy -Igb/native-gb gb/native-gb/$t.c gb/SameBoy/Core/*.c -lm -o "$t"
  "./$t" | tee "evidence/$t.log"
done
for t in test-wario1-span test-wario13-runtime test-wario3-stability test-wario-frame test-wl1-re-map-vm test-wl1-overworld test-wl1-title test-wl1-re test-wl1-re-art test-wl1-treasure test-wl1-submap; do
  clang -O2 -D_GNU_SOURCE -Igb/SameBoy -Igb/native-gb gb/native-gb/$t.c -o "$t"
  "./$t" | tee "evidence/$t.log"
done
clang -O2 -D_GNU_SOURCE -Igb/SameBoy -Igb/native-gb gb/recipe/mikeos-32877-wario-full240/test-wario3-palette-cycle.c -o test-wario3-palette-cycle
./test-wario3-palette-cycle | tee evidence/test-wario3-palette-cycle.log
clang -O2 "${defs[@]}" -Igb/SameBoy -Igb/native-gb gb/native-gb/test-wario13-entry.c gb/SameBoy/Core/*.c $(pkg-config --cflags --libs sdl2) -lm -o test-wario13-entry
./test-wario13-entry | tee evidence/test-wario13-entry.log
clang -O3 -flto=thin -fuse-ld=lld -mtune=cortex-a55 "${defs[@]}" -Igb/SameBoy gb/native-gb/main.c gb/SameBoy/Core/*.c $(pkg-config --cflags --libs sdl2 glesv2 freetype2) -lm -o out/gameman
readelf -h out/gameman | grep AArch64
diff -u <(readelf -d rootfs/usr/bin/gameman | grep NEEDED | sort) <(readelf -d out/gameman | grep NEEDED | sort)
strip --strip-unneeded out/gameman
sudo cp out/gameman rootfs/usr/bin/gameman
test -x "$board/usr/libexec/banana/run-gameman"
grep -F MIKEOS_VIEWPORT_TEST "$board/usr/libexec/banana/run-gameman"
./test-cheat-db "$board/usr/share/libretro/cheats" "mikeos-variant-9322bb17319fdd8df713557fac4ba560caf4048b45aef76f81ee6aef805571ab.gb" 0 | tee evidence/variant-cheat-db.log
mkdir -p gba/mgba
tar xzf ota/mikeos-gba-overlay-recovery-corresponding-source.tar.gz -C gba
tar xzf gba/recipe/upstream/mgba.tar.gz -C gba/mgba --strip-components=1
prior="$PWD/gba/recipe/mikeos-32877-wario-full240"
(cd gba; bash "$prior/prepare-gba.sh")
cp "$prior/wario4-complete-catalog.h" gba/mgba/
(cd gba/mgba; patch --fuzz=0 -p1 < "$prior/wario4-full240.patch")
cp "$p/sma-snes-colors.h" "$p/sma-snes-color-data.h" gba/mgba/
(cd gba/mgba
 patch --fuzz=0 -p1 < "$p/dkc-snes-color.patch"
 patch --fuzz=0 -p1 < "$p/dkc-auto-fetch.patch"
 patch --fuzz=0 -p1 < "$p/sma-colors.patch"
 patch --fuzz=0 -p0 < "$p/palette-preference.patch"
 patch --fuzz=0 -p1 < "$p/palette-cheat-identity.patch"
 patch --fuzz=0 -p1 < "$p/sma1-camera-hud.patch"
 patch --fuzz=0 -p1 < "$p/sma4-camera-merged.patch"
)
(cd "$p"; sha256sum -c post-build-source-patches.sha256)
(cd gba/mgba
 while read -r hash file; do
   case "$file" in stereo-*|*.md) continue;; *.patch) patch --batch --forward --fuzz=0 -p1 < "$p/$file";; esac
 done < "$p/post-build-source-patches.sha256"
)
cc -O2 "$p/test-prefs.c" -o test-prefs
./test-prefs | tee evidence/palette-prefs.log
sh -n "$p/install-dkc-palette.sh"
sudo install -Dm755 "$p/install-dkc-palette.sh" rootfs/usr/libexec/banana/install-dkc-palette
python3 gba/recipe/mikeos-32869-scenes/test-gba-cadence.py gba/mgba/t2mgba.c
cmake -S gba/mgba -B gba/build -DLIBMGBA_ONLY=ON -DBUILD_LIBRETRO=ON -DCMAKE_BUILD_TYPE=Release
cmake --build gba/build --target t2mgba --parallel 4
defs_gba=$(sed -n 's/^C_DEFINES = //p' gba/build/CMakeFiles/mgba.dir/flags.make)
for t in test-sma1-stable test-sma1-horizontal test-sma1-variant; do
  cc -O2 $defs_gba -Igba/mgba -Igba/mgba/include -Igba/build/include "$p/$t.c" -o "$t"
  "./$t" | tee "evidence/$t.log"
done
cc -O2 $defs_gba -Igba/mgba -Igba/mgba/include -Igba/build/include "$p/test-sma4-stable.c" -o test-sma4-stable
./test-sma4-stable | tee evidence/test-sma4-stable.log
cc -O2 -fsanitize=undefined $defs_gba -Igba/mgba -Igba/mgba/include -Igba/build/include "$prior/test-wario4-full240-ci.c" -o test-wario4-full240
./test-wario4-full240 | tee evidence/wario4-full240.log
SDL_VIDEODRIVER=offscreen LIBGL_ALWAYS_SOFTWARE=1 gba/build/t2mgba --scene-shader-selftest | tee evidence/gba-scene-shader.log
gba/build/t2mgba --polygon-selftest | tee evidence/gba-polygon.log
gba/build/t2mgba --layers-selftest | tee evidence/gba-layers.log
env -u T2MGBA_PREFS_FILE gba/build/t2mgba --scene-default-selftest on
readelf -h gba/build/t2mgba | grep AArch64
! readelf -Ws gba/build/t2mgba | grep -E ' retro_(run|init|load_game)$'
diff -u <(readelf -d "$board/usr/bin/t2mgba"|grep NEEDED|sed -E 's/^.*Shared library: //'|grep -v '^\[ld-linux-aarch64.so.1\]$'|sort) <(readelf -d gba/build/t2mgba|grep NEEDED|sed -E 's/^.*Shared library: //'|grep -v '^\[ld-linux-aarch64.so.1\]$'|sort)
"$board/lib/ld-linux-aarch64.so.1" --library-path "$board/usr/lib:$board/lib" "$PWD/gba/build/t2mgba" --version
python3 gba/recipe/test-gba-overlay-recovery.py "$board/lib/ld-linux-aarch64.so.1" --library-path "$board/usr/lib:$board/lib" "$PWD/gba/build/t2mgba" | tee evidence/gba-board-runtime.log
"$board/lib/ld-linux-aarch64.so.1" --library-path "$board/usr/lib:$board/lib" "$PWD/gba/build/t2mgba" --layers-selftest
strip --strip-unneeded gba/build/t2mgba
sudo cp gba/build/t2mgba rootfs/usr/bin/t2mgba
# Rebuild exact current UI and new stereo plugin; retain installed
# speaker-EQ/AirPlay implementation and all other helpers.
tar xzf ota/mikeos-ui-corresponding-source.tar.gz -C ui-src
ui="$PWD/ui-src/source/ui"
(cd "$ui"; patch --batch --fuzz=0 -p1 < "$p/stereo-ui.patch")
sudo patch --batch --fuzz=0 -d "$board" -p1 < "$p/stereo-defaults.patch"
gcc -O2 "$ui/tests/stereo-width-test.c" -o test-stereo-width
./test-stereo-width | tee evidence/stereo-width.log
links="$PWD/board-links"
for pair in freetype:libfreetype.so.6 drm:libdrm.so.2 z:libz.so.1 asound:libasound.so.2 gbm:libgbm.so.1 EGL:libEGL.so.1 GLESv2:libGLESv2.so.2; do
  name=${pair%:*}; so=${pair#*:}
  lib=$(find "$board/usr/lib" -name "$so" -print -quit)
  test -n "$lib"
  real=$(realpath "$lib")
  [[ "$real" == "$board/"* ]]
  ln -s "$real" "$links/lib$name.so"
done
flags="-L$links -Wl,-rpath-link,$board/usr/lib -Wl,-rpath-link,$board/lib"
for unit in native-session kms-output egl-import; do
  gcc -O2 -std=gnu11 -fPIC -mcpu=cortex-a55 -I/usr/include/libdrm -c "$ui/src/$unit.c" -o "/tmp/$unit.o"
done
make -C "$ui" banana-ui -j4 CC=gcc CXX=g++ CXXFLAGS="-O2 -mcpu=cortex-a55" LDFLAGS="$flags" LDLIBS="/tmp/native-session.o /tmp/kms-output.o /tmp/egl-import.o -lgbm -lEGL -lGLESv2 -lm"
make -C "$ui" libasound_module_pcm_mikeos_stereo_v2.so CC=gcc CFLAGS="-mcpu=cortex-a55" LDFLAGS="$flags"
readelf -h "$ui/banana-ui" | grep AArch64
readelf -h "$ui/libasound_module_pcm_mikeos_stereo_v2.so" | grep AArch64
readelf -Ws "$ui/libasound_module_pcm_mikeos_stereo_v2.so" | grep '_snd_pcm_mikeos_stereo_v2_open'
diff -u <(readelf -d rootfs/usr/bin/banana-ui | grep NEEDED | sort) <(readelf -d "$ui/banana-ui" | grep NEEDED | sort)
g++ -std=c++17 -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$ui/src" $(pkg-config --cflags freetype2) "$ui/tests/restored-playlists-test.cpp" "$ui/src/library.cpp" "$ui/src/theme.cpp" "$ui/src/zip.cpp" "$ui/src/zipdir.cpp" "$ui/rnds/RndsRaster.cpp" "$ui/rnds/RndsUI.cpp" $(pkg-config --libs freetype2 zlib) -lpthread -o test-collection
./test-collection "$ui/assets/rnds" | tee evidence/playlist-test.log
strip --strip-unneeded "$ui/banana-ui" "$ui/libasound_module_pcm_mikeos_stereo_v2.so"
sudo cp "$ui/banana-ui" rootfs/usr/bin/banana-ui
sudo install -Dm755 "$ui/libasound_module_pcm_mikeos_stereo_v2.so" rootfs/usr/lib/alsa-lib/libasound_module_pcm_mikeos_stereo_v2.so
test "$(cat rootfs/etc/banana/version)" = 3.0.28.79
printf '%s\n' 3.0.28.80 | sudo tee rootfs/etc/banana/version >/dev/null
printf '%s\n' 3.0.28.80 | sudo tee "$dir/VERSION" >/dev/null
sudo rm "$root"
sudo mksquashfs rootfs "$root" -comp xz -b 131072 -noappend -processors 4 -no-progress
sudo unsquashfs -no-progress -d baseline-root baseline.squashfs
sudo unsquashfs -no-progress -d verified-root "$root"
sudo python3 - <<'PY'
from pathlib import Path
import os,stat,hashlib
def tree(base):
    result={}
    for p in Path(base).rglob('*'):
        k=str(p.relative_to(base)); s=p.lstat()
        mode=s.st_mode; value=None
        if stat.S_ISLNK(mode): value=os.readlink(p)
        elif stat.S_ISREG(mode):
            with p.open('rb') as f: value=hashlib.file_digest(f,'sha256').hexdigest()
        elif stat.S_ISCHR(mode) or stat.S_ISBLK(mode): value=s.st_rdev
        result[k]=(mode,s.st_uid,s.st_gid,value)
    return result
a,b=tree('baseline-root'),tree('verified-root')
assert b.keys()-a.keys()=={"usr/libexec/banana/install-dkc-palette","usr/lib/alsa-lib/libasound_module_pcm_mikeos_stereo_v2.so"} and not a.keys()-b.keys(),(b.keys()-a.keys(),a.keys()-b.keys())
changed={k for k in a if a[k]!=b[k]}
assert changed=={'usr/bin/gameman','usr/bin/t2mgba','usr/bin/banana-ui','etc/banana/version','etc/banana/settings.conf'},changed
assert all(a[k][:3]==b[k][:3] for k in changed)
print('PASS exact overlay: GB/GBA, UI/stereo plugin, palette helper and version; launchers and old EQ preserved')
PY
(cd "$dir"; sha256sum -c "$GITHUB_WORKSPACE/evidence/boot-sha256"; sha256sum Image *.dtb rootfs.squashfs | sudo tee sha256sums >/dev/null; sha256sum -c sha256sums)
test "$(stat -c %s "$root")" -le 268435456
rm "ota/$old"
sudo tar --numeric-owner -cf "ota/$new" -C original "$(basename "$dir")"
sudo chown "$(id -u):$(id -g)" "ota/$new"
test "$(stat -c %s "ota/$new")" -le 268435456
(cd ota; sha256sum "$new" > SHA256SUMS-rgds.txt; sha256sum -c SHA256SUMS-rgds.txt)
mkdir -p gb/recipe/mikeos-32880-palette-camera
cp -a "$p/." gb/recipe/mikeos-32880-palette-camera/
cp .github/workflows/mikeos-32880-palette-camera.yml gb/recipe/mikeos-32880-palette-camera/
tar --exclude='*.o' --exclude='*.a' --exclude='.git' -czf ota/gameman-hidden-start-corresponding-source.tar.gz -C gb .
mkdir -p gba/recipe/mikeos-32880-palette-camera
cp -a "$p/." gba/recipe/mikeos-32880-palette-camera/
cp .github/workflows/mikeos-32880-palette-camera.yml gba/recipe/mikeos-32880-palette-camera/
tar -czf ota/mikeos-gba-overlay-recovery-corresponding-source.tar.gz -C gba recipe
mkdir -p ui-src/recipe/mikeos-32880-palette-camera
cp -a "$p/." ui-src/recipe/mikeos-32880-palette-camera/
cp .github/workflows/mikeos-32880-palette-camera.yml ui-src/recipe/mikeos-32880-palette-camera/
tar --exclude='banana-ui' --exclude='libasound_module_pcm_mikeos_stereo_v2.so' --exclude='rc-obj' --exclude='*.o' --exclude='*.a' --exclude='.git' -czf ota/mikeos-ui-corresponding-source.tar.gz -C ui-src .
test "$(find ota -maxdepth 1 -type f | wc -l)" -eq 51
(cd ota; grep -vE '  (banana-rgds-3\.0\.28\.79\.update\.tar|SHA256SUMS-rgds\.txt|mikeos-ui-corresponding-source\.tar\.gz|gameman-hidden-start-corresponding-source\.tar\.gz|mikeos-gba-overlay-recovery-corresponding-source\.tar\.gz)$' "$p/32879-SHA256SUMS.txt" | sha256sum -c -)
(cd ota; sha256sum * > ../evidence/32880-SHA256SUMS.txt; sha256sum -c ../evidence/32880-SHA256SUMS.txt)
mkdir firmware-out sources-out
cp "ota/$new" ota/SHA256SUMS-rgds.txt ota/MikeOS-28.75-test-data-pack.zip ota/MikeOS-28.77-test-data-pack.zip ota/MikeOS-28.78-test-data-pack.zip firmware-out/
cp ota/*.tar.gz sources-out/
echo "Rootfs bytes: $(stat -c %s "$root")"
echo "OTA bytes: $(stat -c %s "ota/$new")"
