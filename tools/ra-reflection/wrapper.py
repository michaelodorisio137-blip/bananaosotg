#!/usr/bin/env python3
"""Render and test only the explicitly leased, opt-in stock core routes."""
from pathlib import Path
import os,subprocess,sys,tempfile
PAIRS={
    'nes':'banananes','megadrive':'picodrive','snes':'snes9x','c64':'vice_x64sc',
    'zxspectrum':'fuse','virtualboy':'mednafen_vb','pcengine':'mednafen_pce_fast',
    'ngpc':'mednafen_ngp','pico-8':'fake08','saturn':'yabasanshiro','psp':'ppsspp_azeez','psx':'pcsx_rearmed'
}
STOCK='exec /usr/bin/azeez-vulkan run /usr/libexec/banana/retroarch-vulkan-bin "$@"'
EXPERIMENT='/usr/libexec/banana/retroarch-reflection-bin'
def render(s):
    assert s.count(STOCK)==1
    pairs='|'.join(k+':/usr/lib/libretro/'+v+'_libretro.so' for k,v in PAIRS.items())
    insert='''# Experimental reflection only when the actual shipped core receives a top-panel lease.
if [ "${MIKEOS_EXPERIMENTAL_WATER:-}" = 1 ] && [ -n "${BANANA_REFLECTION_FD:-}" ] && [ -n "${BANANA_DRM_LEASE_FD:-}" ] && [ -x /usr/libexec/banana/retroarch-reflection-bin ]; then
    ra_mirror_core=
    ra_mirror_core_count=0
    ra_mirror_expect_core=0
    for ra_mirror_arg in "$@"; do
        if [ "$ra_mirror_expect_core" = 1 ]; then
            ra_mirror_core=$ra_mirror_arg
            ra_mirror_core_count=$((ra_mirror_core_count + 1))
            ra_mirror_expect_core=0
        elif [ "$ra_mirror_arg" = -L ]; then
            ra_mirror_expect_core=1
        fi
    done
    if [ "$ra_mirror_core_count" = 1 ] && [ "$ra_mirror_expect_core" = 0 ]; then
        case "${BANANA_SYSTEM:-}:$ra_mirror_core" in
            PAIRS)
                exec /usr/bin/azeez-vulkan run /usr/libexec/banana/retroarch-reflection-bin "$@" ;;
        esac
    fi
fi
'''
    return s.replace(STOCK,insert.replace('PAIRS',pairs)+STOCK)
def selftest(s):
    with tempfile.TemporaryDirectory() as td:
        d=Path(td)
        shim=d/'azeez-vulkan'
        shim.write_text('#!/bin/sh\nshift\nexec "$@"\n')
        for name in ('stock','candidate'):
            p=d/name
            p.write_text('#!/bin/sh\nprintf "%s\\n" '+name+'\nprintf "%s\\n" "$@"\n')
            p.chmod(0o755)
        shim.chmod(0o755)
        p=d/'retroarch'
        p.write_text(s.replace('/usr/bin/azeez-vulkan',str(shim)).replace('/usr/libexec/banana/retroarch-vulkan-bin',str(d/'stock')).replace(EXPERIMENT,str(d/'candidate')))
        p.chmod(0o755)
        def call(system,core,expect,changes=None,args=None):
            env=os.environ.copy()
            env.update(BANANA_SYSTEM=system,MIKEOS_EXPERIMENTAL_WATER='1',BANANA_REFLECTION_FD='8',BANANA_DRM_LEASE_FD='9')
            if changes:
                for k,v in changes.items():
                    if v is None:env.pop(k,None)
                    else:env[k]=v
            if args is None:args=['--config','/data/a b.cfg','-L',core,'/data/my game.rom']
            actual=subprocess.check_output([str(p),*args],env=env,text=True).splitlines()
            assert actual==[expect,*args],(system,actual,expect,args)
        for system,core in PAIRS.items():
            c='/usr/lib/libretro/'+core+'_libretro.so'
            call(system,c,'candidate')
            for key in ('MIKEOS_EXPERIMENTAL_WATER','BANANA_REFLECTION_FD','BANANA_DRM_LEASE_FD'):
                call(system,c,'stock',{key:None})
            call(system,'/data/retroarch/cores/'+core+'_libretro.so','stock')
            call(system,c,'stock',args=['-L',c,'-L',c,'/data/my game.rom'])
        call('gba','/usr/lib/libretro/gpsp_libretro.so','stock')
        call('nds','/usr/lib/libretro/melonds_libretro.so','stock')
        (d/'candidate').unlink()
        call('saturn','/usr/lib/libretro/yabasanshiro_libretro.so','stock')
    print('Explicit stock core pairs and default/disabled/lease/custom-core/duplicate/missing binary pass-through passed')
if __name__=='__main__':
    if len(sys.argv)==2 and sys.argv[1]=='--selftest':
        selftest(render('#!/bin/sh\n'+STOCK+'\n'))
    else:
        s=render(Path(sys.argv[1]).read_text())
        selftest(s)
        p=Path(sys.argv[2]);p.write_text(s);p.chmod(0o755)
