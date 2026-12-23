#!/usr/bin/env python3
import os,subprocess,tempfile,sys,struct
from pathlib import Path
from test import nrom, snesrom, mdrom, smsrom
stage=Path(sys.argv[1])
with tempfile.TemporaryDirectory() as td:
 p=Path(td)
 def local(s):
  for path in ('/usr/libexec/banana','/usr/lib/libretro','/usr/bin/bananafront','/etc/banana','/data','/run/banana'):
   s=s.replace(path,str(p)+path)
  return s
 def put(rel,body=None):
  f=p/rel.lstrip('/');f.parent.mkdir(parents=True,exist_ok=True)
  if isinstance(body,bytes):f.write_bytes(body)
  elif body is not None:f.write_text(body)
  else:f.touch()
  f.chmod(0o755);return f
 for rel in ('usr/libexec/banana/run-bananafront','usr/libexec/banana/run-retroarch','usr/libexec/banana/classic-layer-session'):
  put(rel,local((stage/rel).read_text()))
 for core in ('banananes','fceumm','picodrive','genesis_plus_gx_wide','snes9x','bananasnes'):
  put('usr/lib/libretro/'+core+'_libretro.so')
 for f in ('etc/banana/settings.conf','data/banana/settings.conf'):
  put(f,'ra_frontend = auto\nazeez_native_integer = off\ncore.mastersystem = picodrive\ncore.gamegear = picodrive\n')
 put('data/retroarch/retroarch.cfg','video_scale_integer = "false"\n')
 put('run/banana/.keep');result=p/'result'
 mock=put('usr/bin/bananafront',f'#!/bin/sh\nprintf "%s\\n" "$AZEEZ_EXPANDED_VIEWPORT" "$MIKEOS_LAYER_CONTROL" "$@" > "{result}"\n')
 cases=[('nes','banananes','fceumm','nes',nrom,1,10),('snes','snes9x','bananasnes','sfc',snesrom,2,0x1aa),('megadrive','picodrive','genesis_plus_gx_wide','md',mdrom,3,0xaa),('mastersystem','genesis_plus_gx_wide','genesis_plus_gx_wide','sms',smsrom,4,10),('gamegear','genesis_plus_gx_wide','genesis_plus_gx_wide','gg',lambda:smsrom(True),5,10)]
 for system,alias,core,ext,romgen,kind,defaults in cases:
  rom=put('data/roms/'+system+'/test rom.'+ext,romgen())
  for launcher in ('run-bananafront','run-retroarch'):
   session=p/'run/banana'/('classic-layers.'+system+'-'+launcher);session.mkdir(mode=0o700)
   env=dict(os.environ,BANANA_SYSTEM=system,BANANA_DRM_LEASE_FD='8',BANANAFRONT_BIN=str(mock),BANANA_RA_CMD='/dev/null',MIKEOS_LAYER_SESSION_DIR=str(session),MIKEOS_LAYER_PROFILE_ROOT=str(p/'data/banana/classic-layers'))
   run=subprocess.run(['sh',str(p/'usr/libexec/banana'/launcher),alias,str(rom)],env=env,capture_output=True,text=True,timeout=15)
   assert result.exists(),(system,launcher,run.returncode,run.stderr)
   got=result.read_text().splitlines();result.unlink();print(system,launcher,got)
   assert got[0]=='1' and str(p/'usr/lib/libretro'/f'{core}_libretro.so') in got
   assert str(rom) in got and got[got.index('--scale')+1]=='integer'
   assert got[got.index('--save-dir')+1]==str(p/'data/saves')
   assert got[1]==str(session/'control'),(system,launcher,run.stderr)
   assert struct.unpack('<4I',(session/'control').read_bytes())==(0x52594c4d,1,kind,defaults)
   if system in ('mastersystem','gamegear'):
    # Real launch must not depend upon the optional layer control session.
    env.pop('MIKEOS_LAYER_SESSION_DIR');env.pop('MIKEOS_LAYER_PROFILE_ROOT')
    run=subprocess.run(['sh',str(p/'usr/libexec/banana'/launcher),alias,str(rom)],env=env,capture_output=True,text=True,timeout=15)
    assert result.exists(),(system,launcher,run.returncode,run.stderr)
    got=result.read_text().splitlines();result.unlink()
    assert got[0]=='1' and got[1]=='' and str(p/'usr/lib/libretro'/'genesis_plus_gx_wide_libretro.so') in got
    assert got[got.index('--scale')+1]=='integer'
 # Explicit RA chooses reflection shim only for known exact routes.
 source=(stage/'usr/bin/retroarch').read_text()
 stock=put('stock');candidate=put('candidate');shim=put('shim','#!/bin/sh\nprintf "%s\\n" "$@"\n')
 wrapper=put('wrapper',source.replace('/usr/bin/azeez-vulkan',str(shim)).replace('/usr/libexec/banana/retroarch-vulkan-bin',str(stock)).replace('/usr/libexec/banana/retroarch-reflection-bin',str(candidate)))
 for system in ('mastersystem','gamegear'):
  args=['-L','/usr/lib/libretro/genesis_plus_gx_wide_libretro.so','rom file']
  e=dict(os.environ,BANANA_SYSTEM=system,MIKEOS_EXPERIMENTAL_WATER='1',BANANA_REFLECTION_FD='7',BANANA_DRM_LEASE_FD='8')
  assert subprocess.check_output(['sh',str(wrapper),*args],env=e,text=True).splitlines()==['run',str(candidate),*args]
print('PASS actual Sega 8-bit and prior native expanded routes; real helper; integer scale; unchanged save dir; explicit RA reflection')
