import os, re, subprocess, tempfile, json, shutil, sys
from pathlib import Path
board=Path(sys.argv[1]).resolve()
for system,core,mode in [('psx','pcsx_rearmed',None),('saturn','yabasanshiro',None),('saturn','yabasanshiro','480p'),('saturn','yabasanshiro','240p'),('n64','mupen64plus_next',None),('pcengine','mednafen_pce_fast',None),('ngpc','mednafen_ngp',None)]:
    with tempfile.TemporaryDirectory() as td:
        p=Path(td)
        def local(s):
            for path in ('/usr/libexec/banana','/usr/lib/libretro','/usr/share/banana','/usr/bin/retroarch','/usr/bin/banana-perf','/etc/banana','/data','/run/banana','/sys/class/drm'):
                s=s.replace(path,str(p)+path)
            return s
        def put(path,txt='',mode=0o755):
            f=p/path.lstrip('/');f.parent.mkdir(parents=True,exist_ok=True);f.write_text(txt);f.chmod(mode);return f
        for name in ('run-retroarch','run-ps1'):
            put('usr/libexec/banana/'+name,local((board/'usr/libexec/banana'/name).read_text()))
        for name in ('ra-secrets','saves-flat','one-panel','retroarch-core-update','ra-controls','ra-cheats','ra-button-map'):
            put('usr/libexec/banana/'+name,'#!/bin/sh\nexit 0\n')
        put('usr/bin/banana-perf','#!/bin/sh\nexit 0\n')
        put('usr/lib/libretro/'+core+'_libretro.so')
        put('etc/banana/settings.conf',(board/'etc/banana/settings.conf').read_text())
        put('etc/banana/retroarch.cfg',(board/'etc/banana/retroarch.cfg').read_text())
        put('data/retroarch/retroarch.cfg',(board/'etc/banana/retroarch.cfg').read_text())
        put('run/banana/.keep')
        if system=='saturn' and mode:put('data/retroarch/config/YabaSanshiro/YabaSanshiro.opt',f'yabasanshiro_resolution_mode = "{mode}"\n')
        if system=='saturn':
            # Synthetic zero bytes only exercise size/path acceptance in the
            # launch wrapper. Mock executable never emulates this non-BIOS.
            for directory in ('data/bios','data/retroarch/system','data/roms/bios'):
                for name in ('saturn_bios.bin','sega_101.bin','mpr-17933.bin','saturn.bin','bios.bin'):
                    f=put(directory+'/'+name);f.write_bytes(bytes(512*1024))
        rom=put('data/roms/'+system+'/fixture.cue')
        result=p/'result.json'
        mock='''#!/usr/bin/env python3
import json,os,sys,pathlib
args=sys.argv[1:];files=[]
for v in args:
    for f in v.removeprefix('--appendconfig=').split('|'):
        if f.endswith('.cfg') and pathlib.Path(f).is_file():
            files.append((f,pathlib.Path(f).read_text()))
pathlib.Path(%r).write_text(json.dumps({'argv':args,'files':files,'expanded':os.getenv('AZEEZ_EXPANDED_VIEWPORT'),'driver':os.getenv('BANANA_SYSTEM')}))
''' % str(result)
        exe=put('usr/bin/retroarch',mock)
        # Some stock wrappers choose executable by lookup rather than /usr/bin.
        env=dict(os.environ,PATH=str(exe.parent)+':'+os.environ['PATH'],BANANA_SYSTEM=system,BANANA_DRM_LEASE_FD='8',BANANA_RA_CMD='/dev/null',BANANA_ROM=str(rom))
        args=[str(p/'usr/libexec/banana/run-retroarch'),core,str(rom)]
        if system=='psx':args=[str(p/'usr/libexec/banana/run-ps1'),str(rom)]
        q=subprocess.run(['sh',*args],env=env,text=True,capture_output=True,timeout=20)
        if not result.exists():
            print(system,'FAIL entry did not reach mock',q.returncode,q.stdout[-2000:],q.stderr[-3000:]);raise SystemExit(1)
        got=json.loads(result.read_text())
        print(system,'argv',got['argv'],'expanded',got['expanded'])
        conf={}
        for fname,content in got['files']:
            for line in content.splitlines():
                if '=' in line and not line.startswith('#'):
                    k,v=line.split('=',1);conf[k.strip()]=v.strip()
            print('CONFIG',fname)
        print('EFFECTIVE',system,{k:conf.get(k) for k in ('video_driver','video_context_driver','video_threaded','video_scale_integer','aspect_ratio_index','video_smooth','video_shader_enable','video_max_swapchain_images')})
        if system in ('psx','n64','pcengine','ngpc'):assert got['expanded']=='1'
        if system=='saturn':
            assert conf.get('video_scale_integer')==('"false"' if mode=='480p' else '"true"'),(mode,conf)
        if system in ('pcengine','ngpc'):assert conf.get('video_scale_integer')=='"true"' and conf.get('video_scale_integer_scaling')=='"0"'
        if system=='saturn' and mode!='480p':assert conf.get('video_scale_integer_scaling')=='"0"'
        print('PASS',system,mode or 'default','native route policy')
        assert str(rom) in got['argv']
