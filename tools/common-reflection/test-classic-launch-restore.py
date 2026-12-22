import os,subprocess,tempfile,sys
from pathlib import Path
root,stage=map(Path,sys.argv[1:])
with tempfile.TemporaryDirectory() as td:
    p=Path(td)
    def local(s):
        for path in ('/usr/libexec/banana','/usr/lib/libretro','/usr/bin/bananafront','/etc/banana','/data','/run/banana'):
            s=s.replace(path,str(p)+path)
        return s
    def put(path,body=None,mode=0o755):
        f=p/path.lstrip('/');f.parent.mkdir(parents=True,exist_ok=True)
        if body is not None:f.write_text(body)
        else:f.touch()
        f.chmod(mode);return f
    for rel in ('usr/libexec/banana/run-bananafront','usr/libexec/banana/run-retroarch'):
        put(rel,local((stage/rel).read_text()))
    for core in ('banananes','fceumm','picodrive','genesis_plus_gx_wide','snes9x','bananasnes'):
        put('usr/lib/libretro/'+core+'_libretro.so')
    for f in ('etc/banana/settings.conf','data/banana/settings.conf'):
        put(f,'ra_frontend = auto\nazeez_native_integer = off\n')
    put('data/retroarch/retroarch.cfg','video_scale_integer = "false"\n')
    put('run/banana/.keep'); result=p/'result'
    mock=put('usr/bin/bananafront',f'#!/bin/sh\nprintf "%s\\n" "$AZEEZ_EXPANDED_VIEWPORT" "$@" > "{result}"\n')
    for system,alias,core in [('nes','banananes','fceumm'),('snes','snes9x','bananasnes'),('megadrive','picodrive','genesis_plus_gx_wide')]:
        rom=put('data/roms/'+system+'/test rom.bin')
        env=dict(os.environ,BANANA_SYSTEM=system,BANANA_DRM_LEASE_FD='8',BANANAFRONT_BIN=str(mock),BANANA_RA_CMD='/dev/null')
        for launcher in ['run-bananafront','run-retroarch']:
            run=subprocess.run(['sh',str(p/'usr/libexec/banana'/launcher),alias,str(rom)],env=env,capture_output=True,text=True,timeout=15)
            assert result.exists(),(system,launcher,run.returncode,run.stderr)
            got=result.read_text().splitlines();result.unlink();print(system,launcher,got)
            assert got[0]=='1' and str(p/'usr/lib/libretro'/f'{core}_libretro.so') in got
            assert str(rom) in got and got[got.index('--scale')+1]=='integer'
            assert got[got.index('--save-dir')+1]==str(p/'data/saves')
    source=(stage/'usr/bin/retroarch').read_text()
    stock=put('stock');candidate=put('candidate')
    shim=put('shim','#!/bin/sh\nprintf "%s\\n" "$@"\n')
    w=put('wrapper',source.replace('/usr/bin/azeez-vulkan',str(shim)).replace('/usr/libexec/banana/retroarch-vulkan-bin',str(stock)).replace('/usr/libexec/banana/retroarch-reflection-bin',str(candidate)))
    for sys,core in [('nes','fceumm'),('snes','bananasnes'),('megadrive','genesis_plus_gx_wide'),('n64','mupen64plus_next'),('psx','pcsx_rearmed'),('saturn','yabasanshiro')]:
        args=['-L','/usr/lib/libretro/'+core+'_libretro.so','rom file']
        e=dict(os.environ,BANANA_SYSTEM=sys,MIKEOS_EXPERIMENTAL_WATER='1',BANANA_REFLECTION_FD='7',BANANA_DRM_LEASE_FD='8')
        assert subprocess.check_output(['sh',str(w),*args],env=e,text=True).splitlines()==['run',str(candidate),*args]
print('PASS actual complete legacy shell dispatch for NES, SNES, Genesis to native expanded cores; exact reflected fallback routes preserved')
