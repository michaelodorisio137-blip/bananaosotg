from pathlib import Path
import sys
root=Path(sys.argv[1])
def one(s,a,b):
    assert s.count(a)==1,(a,s.count(a))
    return s.replace(a,b,1)
alias='''# Historical expanded raster aliases: preserve the existing UI descriptor.
case "${BANANA_SYSTEM:-}:${1:-}" in
    snes:snes9x) [ ! -f /usr/lib/libretro/bananasnes_libretro.so ] || { shift; set -- bananasnes "$@"; } ;;
    megadrive:picodrive) [ ! -f /usr/lib/libretro/genesis_plus_gx_wide_libretro.so ] || { shift; set -- genesis_plus_gx_wide "$@"; } ;;
esac
'''
fixed='''# Use the real native PPU/VDP expanded raster, no frontend stretch.
AZ_CLASSIC_FIXED=0
case "${BANANA_SYSTEM:-}:${CORE##*/}" in
    snes:snes9x_libretro.so|snes:bananasnes_libretro.so) AZ_CLASSIC_CORE=bananasnes ;;
    megadrive:picodrive_libretro.so|megadrive:genesis_plus_gx_wide_libretro.so) AZ_CLASSIC_CORE=genesis_plus_gx_wide ;;
    *) AZ_CLASSIC_CORE= ;;
esac
case "${1:-}" in
    /*) ;; # explicit external test/core route stays explicit
    *) if [ -n "$AZ_CLASSIC_CORE" ] && [ -f "/usr/lib/libretro/${AZ_CLASSIC_CORE}_libretro.so" ]; then
           CORE="/usr/lib/libretro/${AZ_CLASSIC_CORE}_libretro.so"
           export AZEEZ_EXPANDED_VIEWPORT=1
           export BANANAFRONT_BORDER=off BANANAFRONT_PLANE_SCALE=0
           AZ_CLASSIC_FIXED=1
       fi ;;
esac
'''
def update(rel,fn):
    p=root/rel;p.write_text(fn(p.read_text()))
def bf(s):
    s=one(s,'CFG=/data/retroarch/retroarch.cfg',fixed+'CFG=/data/retroarch/retroarch.cfg')
    s=one(s,'[ "$AZ_NES_FIXED" != 1 ] || SH=','[ "$AZ_NES_FIXED" != 1 ] || SH=\n[ "$AZ_CLASSIC_FIXED" != 1 ] || SH=')
    return one(s,'if [ "$AZ_NES_FIXED" = 1 ] ||','if [ "$AZ_CLASSIC_FIXED" = 1 ] || [ "$AZ_NES_FIXED" = 1 ] ||')
def ra(s):
    s=one(s,'BF_SYSTEMS="gb gbc gba megadrive pico-8 nes snes"',alias+'BF_SYSTEMS="gb gbc gba megadrive pico-8 nes snes"')
    s=one(s,'CFG=/data/retroarch/retroarch.cfg',fixed+'[ "$AZ_CLASSIC_FIXED" = 1 ] && AZ_FIXED_INTEGER=1\nCFG=/data/retroarch/retroarch.cfg')
    return one(s,'[ "$AZ_NES_FIXED" = 1 ] && AZ_INT=1','[ "$AZ_NES_FIXED" = 1 ] && AZ_INT=1\n[ "$AZ_CLASSIC_FIXED" = 1 ] && AZ_INT=1')
def wrapper(s):
    s=one(s,'snes:/usr/lib/libretro/snes9x_libretro.so|','snes:/usr/lib/libretro/bananasnes_libretro.so|snes:/usr/lib/libretro/snes9x_libretro.so|')
    return one(s,'megadrive:/usr/lib/libretro/picodrive_libretro.so|','megadrive:/usr/lib/libretro/genesis_plus_gx_wide_libretro.so|megadrive:/usr/lib/libretro/picodrive_libretro.so|')
update('usr/libexec/banana/run-bananafront',bf)
update('usr/libexec/banana/run-retroarch',ra)
update('usr/bin/retroarch',wrapper)
