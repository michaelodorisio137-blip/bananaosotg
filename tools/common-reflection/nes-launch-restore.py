#!/usr/bin/env python3
"""Restore the shipped, real fceumm PPU-expanded route for NES only."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
def one(s,a,b):
    if s.count(a)!=1: raise RuntimeError(f"expected exactly one {a!r}, got {s.count(a)}")
    return s.replace(a,b,1)
def update(path,fn):
    p=root/path
    p.write_text(fn(p.read_text()))
# Keep current system descriptor (and therefore its audited reflection gate);
# normalize the shipped default core alias before Auto frontend dispatch.
alias='''# MikeOS NES: select the checked-in real expanded PPU core for the default alias.
if [ "${BANANA_SYSTEM:-}" = nes ] && [ "${1:-}" = banananes ] && [ -f /usr/lib/libretro/fceumm_libretro.so ]; then
    shift; set -- fceumm "$@"
fi
'''
fixed='''# MikeOS NES: extension belongs to the core, never a frontend stretch.
AZ_NES_FIXED=0
if [ "${BANANA_SYSTEM:-}" = nes ]; then
    case "${CORE##*/}" in
        banananes_libretro.so|fceumm_libretro.so)
            case "${1:-}" in
                /*) ;; # explicitly selected external/test core stays explicit
                *) if [ -f /usr/lib/libretro/fceumm_libretro.so ]; then
                       CORE=/usr/lib/libretro/fceumm_libretro.so
                       export AZEEZ_EXPANDED_VIEWPORT=1
                       export BANANAFRONT_BORDER=off BANANAFRONT_PLANE_SCALE=0
                       AZ_NES_FIXED=1
                   fi ;;
            esac ;;
    esac
fi
'''
def bf(s):
    s=one(s,'CFG=/data/retroarch/retroarch.cfg',fixed+'CFG=/data/retroarch/retroarch.cfg')
    s=one(s,'[ "$AZ_SNES_FIXED" != 1 ] || SH=','[ "$AZ_SNES_FIXED" != 1 ] || SH=\n[ "$AZ_NES_FIXED" != 1 ] || SH=')
    s=one(s,'if [ "$AZ_SNES_FIXED" = 1 ] || [ "$(setting azeez_native_integer)" = on ]','if [ "$AZ_NES_FIXED" = 1 ] || [ "$AZ_SNES_FIXED" = 1 ] || [ "$(setting azeez_native_integer)" = on ]')
    return s
def ra(s):
    s=one(s,'BF_SYSTEMS="gb gbc gba megadrive pico-8 nes snes"',alias+'BF_SYSTEMS="gb gbc gba megadrive pico-8 nes snes"')
    s=one(s,'CFG=/data/retroarch/retroarch.cfg',fixed+'CFG=/data/retroarch/retroarch.cfg')
    s=one(s,'[ "$(setting azeez_native_integer)" = on ] && AZ_INT=1','[ "$(setting azeez_native_integer)" = on ] && AZ_INT=1\n[ "$AZ_NES_FIXED" = 1 ] && AZ_INT=1')
    return s
def wrapper(s):
    return one(s,'nes:/usr/lib/libretro/banananes_libretro.so|','nes:/usr/lib/libretro/fceumm_libretro.so|nes:/usr/lib/libretro/banananes_libretro.so|')
update('usr/libexec/banana/run-bananafront',bf)
update('usr/libexec/banana/run-retroarch',ra)
update('usr/bin/retroarch',wrapper)
print('NES only: original fceumm PPU 320x240 route and integer presentation restored, existing reflection gate preserved')
