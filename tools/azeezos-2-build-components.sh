#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
export BR2_DL_DIR="${BR2_DL_DIR:-$PWD/dl}"
mkdir -p "$BR2_DL_DIR"
target=BananaLinux/output/rgds/target
packages=(); files=(); pdf=0
add() { packages+=("$1"); shift; files+=("$@"); }
for component in "$@"; do
  case "$component" in
    ui) pdf=1; add banana-ui usr/bin/banana-ui ;;
    ui-reflection) pdf=1; add banana-ui usr/bin/banana-ui; add bananafront usr/bin/bananafront; add libretro-ppsspp-azeez usr/lib/libretro/ppsspp_azeez_libretro.so usr/share/banana/PPSSPP; add bananads usr/bin/bananads; add libretro-mupen64plus-next usr/lib/libretro/mupen64plus_next_libretro.so; add libretro-mgba usr/lib/libretro/mgba_integer_libretro.so; add libretro-bananasnes usr/lib/libretro/bananasnes_libretro.so; add libretro-pcsx-rearmed usr/lib/libretro/pcsx_rearmed_libretro.so ;;
    gba) add libretro-mgba usr/lib/libretro/mgba_integer_libretro.so usr/lib/libretro/mgba_expanded_libretro.so ;;
    snes) add libretro-bananasnes usr/lib/libretro/bananasnes_libretro.so ;;
    n64) add libretro-mupen64plus-next usr/lib/libretro/mupen64plus_next_libretro.so ;;
    nes) add libretro-fceumm usr/lib/libretro/fceumm_libretro.so ;;
    ps1) add libretro-pcsx-rearmed usr/lib/libretro/pcsx_rearmed_libretro.so ;;
    genesis) add libretro-genesis-plus-gx-wide usr/lib/libretro/genesis_plus_gx_wide_libretro.so ;;
    snes-hd) add libretro-bsnes-hd usr/lib/libretro/bsnes_hd_beta_libretro.so ;;
    ds) add bananads usr/bin/bananads ;;
    front) add bananafront usr/bin/bananafront ;;
    retroarch) add retroarch usr/bin/retroarch ;;
    virtualboy) add libretro-mednafen-vb usr/lib/libretro/mednafen_vb_libretro.so ;;
    pce) add libretro-mednafen-pce-fast usr/lib/libretro/mednafen_pce_fast_libretro.so ;;
    ngp) add libretro-mednafen-ngp usr/lib/libretro/mednafen_ngp_libretro.so ;;
    saturn) add libretro-yabasanshiro usr/lib/libretro/yabasanshiro_libretro.so ;;
    psp) add libretro-ppsspp-azeez usr/lib/libretro/ppsspp_azeez_libretro.so usr/share/banana/PPSSPP ;;
    all) bash "$0" ui gba snes n64 nes ps1 genesis snes-hd ds front retroarch virtualboy pce ngp saturn psp; make -C BananaLinux openssl-rgds; exit ;;
    *) echo "Unknown component: $component" >&2; exit 2 ;;
  esac
done
((${#packages[@]})) || exit 2
if ((pdf)); then
  cfg=BananaLinux/buildroot/configs/banana_rgds_defconfig
  printf '\nBR2_PACKAGE_POPPLER=y\nBR2_PACKAGE_POPPLER_UTILS=y\nBR2_PACKAGE_OPENJPEG=y\nBR2_PACKAGE_DEJAVU=y\n' >> "$cfg"
  make -C BananaLinux poppler-rgds dejavu-rgds
fi
for pkg in "${packages[@]}"; do make -C BananaLinux "$pkg-rgds"; done
mkdir -p component-output
for f in "${files[@]}"; do
  test -e "$target/$f"
  if [[ "$f" == *.so || "$f" == usr/bin/* ]]; then
    test -s "$target/$f"
    readelf -h "$target/$f" | grep -q AArch64
  fi
  mkdir -p "component-output/$(dirname "$f")"
  cp -a "$target/$f" "component-output/$f"
done
if ((pdf)); then
  out=component-output/usr
  mkdir -p "$out/libexec/banana" "$out/lib/azeez-pdf" "$out/share/azeez-pdf/fonts"
  for name in pdfinfo pdftoppm; do
    install -m755 "$target/usr/bin/$name" "$out/libexec/banana/$name"
    readelf -h "$out/libexec/banana/$name" | grep -q AArch64
  done
  pending=("$out/libexec/banana/pdfinfo" "$out/libexec/banana/pdftoppm")
  declare -A seen=()
  while ((${#pending[@]})); do
    binary=${pending[0]}; pending=("${pending[@]:1}")
    while IFS= read -r needed; do
      case "$needed" in libc.so.6|libm.so.6|libpthread.so.0|libdl.so.2|librt.so.1|ld-linux-aarch64.so.1|libresolv.so.2) continue;; esac
      [[ ${seen[$needed]+x} ]] && continue
      seen[$needed]=1
      src=
      for candidate in "$target/usr/lib/$needed" "$target/lib/$needed"; do
        if [[ -f "$candidate" ]]; then src=$candidate; break; fi
      done
      [[ -n "$src" ]] || { echo "Missing PDF dependency $needed"; exit 1; }
      cp -L "$src" "$out/lib/azeez-pdf/$needed"
      pending+=("$out/lib/azeez-pdf/$needed")
    done < <(readelf -d "$binary" | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p')
  done
  find "$target/usr/share/fonts" -type f -name '*.ttf' -exec cp {} "$out/share/azeez-pdf/fonts/" \;
  test -n "$(find "$out/share/azeez-pdf/fonts" -name '*.ttf' -print -quit)"
  cat > "$out/share/azeez-pdf/fonts.conf" <<'EOF'
<?xml version="1.0"?>
<!DOCTYPE fontconfig SYSTEM "urn:fontconfig:fonts.dtd">
<fontconfig>
 <dir>/usr/share/azeez-pdf/fonts</dir>
 <cachedir>/tmp/azeez-pdf-fontcache</cachedir>
</fontconfig>
EOF
  printf 'Poppler 25.10.0 (GPL-2.0+): https://poppler.freedesktop.org/poppler-25.10.0.tar.xz\nBuildroot 2026.02.3: https://github.com/buildroot/buildroot/tree/2026.02.3/package/poppler\nDejaVu fonts: https://dejavu-fonts.github.io/\n' > "$out/share/azeez-pdf/NOTICE"
fi
# Strip only non-runtime PPSSPP debugger metadata excluded by artifact upload.
rm -f component-output/usr/share/banana/PPSSPP/debugger/.git component-output/usr/share/banana/PPSSPP/debugger/.nojekyll
git rev-parse HEAD > component-output/SOURCE-COMMIT
(cd component-output; find usr -type f -print0 | sort -z | xargs -0 sha256sum > SHA256SUMS; sha256sum -c SHA256SUMS)
echo "Development binaries only: not a firmware update. Hardware validation required." > component-output/README.txt
