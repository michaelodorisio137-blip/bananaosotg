import os, subprocess, tempfile, json
from pathlib import Path
import sys, shutil
root,stage=map(Path,sys.argv[1:])
with tempfile.TemporaryDirectory() as td:
    p=Path(td)
    def local(s):
        # The exact shell launchers execute normally, only paths redirected.
        for path in ('/usr/libexec/banana','/usr/lib/libretro','/usr/bin/bananafront','/etc/banana','/data','/run/banana'):
            s=s.replace(path,str(p)+path)
        return s
    def put(path,body=None,mode=0o755):
        f=p/path.lstrip('/');f.parent.mkdir(parents=True,exist_ok=True)
        if body is not None:f.write_text(body)
        else:f.touch()
        f.chmod(mode); return f
    for rel in ('usr/libexec/banana/run-bananafront','usr/libexec/banana/run-retroarch'):
        put(rel,local((stage/rel).read_text()))
    for core in ('banananes','fceumm','picodrive'):
        put('usr/lib/libretro/'+core+'_libretro.so')
    settings=put('etc/banana/settings.conf','ra_frontend = auto\nazeez_native_integer = off\n')
    put('data/banana/settings.conf','ra_frontend = auto\nazeez_native_integer = off\n')
    put('data/retroarch/retroarch.cfg','video_scale_integer = "false"\n')
    rom=put('data/roms/nes/test rom.nes')
    put('run/banana/.keep')
    result=p/'result'
    mock=put('usr/bin/bananafront',f'#!/bin/sh\nprintf "%s\\n" "$AZEEZ_EXPANDED_VIEWPORT" "$@" > "{result}"\n')
    env=dict(os.environ,BANANA_SYSTEM='nes',BANANA_DRM_LEASE_FD='8',BANANAFRONT_BIN=str(mock),BANANA_RA_CMD='/dev/null')
    # The actual firmware uses Auto -> BananaFront for supported paths. Explicit
    # frontend selection remains unchanged. Exercise direct BF and Auto entry.
    for launcher in ['run-bananafront','run-retroarch']:
        args=[str(p/'usr/libexec/banana'/launcher),'banananes',str(rom)]
        run=subprocess.run(['sh',*args],env=env,capture_output=True,text=True,timeout=15)
        if run.returncode or not result.exists():
            print(run.stdout,run.stderr)
            raise RuntimeError(f'{launcher} did not reach real native entry mock; return={run.returncode}')
        got=result.read_text().splitlines();result.unlink()
        print(launcher,got)
        assert got[0]=='1'
        assert str(p/'usr/lib/libretro/fceumm_libretro.so') in got
        assert str(rom) in got
        assert '--scale' in got and got[got.index('--scale')+1]=='integer'
        assert '--save-dir' in got and got[got.index('--save-dir')+1]==str(p/'data/saves')
print('PASS: full actual NES native entry and Auto dispatch selects fceumm, expanded flag, whole-pixel scaling, original save/ROM paths')
