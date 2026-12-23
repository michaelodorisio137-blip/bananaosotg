import os, subprocess,tempfile,json,sys
from pathlib import Path
baseline=Path('rootfs').resolve()
with tempfile.TemporaryDirectory() as td:
 p=Path(td)
 def local(s):
  for path in ('/usr/libexec/banana','/usr/lib/libretro','/usr/bin/bananafront','/usr/bin/banana-perf','/usr/lib/superdrastic/shaders','/etc/banana','/data','/run/banana'): s=s.replace(path,str(p)+path)
  return s
 def put(rel,body=''):
  f=p/rel.lstrip('/');f.parent.mkdir(parents=True,exist_ok=True);f.write_text(body);f.chmod(0o755);return f
 for rel in ('usr/libexec/banana/run-bananafront','usr/libexec/banana/run-retroarch'): put(rel,local((baseline/rel).read_text()))
 for rel in ('usr/libexec/banana/azeez-perf-snapshot','usr/bin/banana-perf'): put(rel,'#!/bin/sh\nexit 0\n')
 for core in ('banananes','fceumm'):put('usr/lib/libretro/'+core+'_libretro.so','mock')
 (p/'usr/lib/superdrastic/shaders').mkdir(parents=True)
 result=p/'result'
 put('usr/bin/bananafront',f'#!{sys.executable}\nimport sys,os,json,socket\nfd=int(os.environ["BANANA_REFLECTION_FD"]);socket.socket(fileno=fd).send(b"x");open({str(result)!r},"w").write(json.dumps([sys.argv[1:],os.environ.get("AZEEZ_EXPANDED_VIEWPORT"),os.environ.get("BANANAFRONT_PLANE_SCALE")]))\n')
 settings=put('data/banana/settings.conf')
 put('etc/banana/settings.conf','ra_frontend = auto\nazeez_native_integer = off\nra_shader = sharpadjust\n')
 rom=put('data/roms/nes/test.nes','TEST')
 for mode in ('off','scanlines','lcd_grid'):
  settings.write_text(f'display_shader = {mode}\n')
  env=dict(os.environ,BANANA_SYSTEM='nes',BANANA_DRM_LEASE_FD='8',BANANA_RA_CMD='/dev/null')
  subprocess.run(['/tmp/link-test',str(p/'usr/libexec/banana/run-retroarch'),'banananes',str(rom)],env=env,check=True,timeout=15)
  args,expanded,scale=json.loads(result.read_text());result.unlink();assert expanded=='1' and scale=='0' and str(p/'usr/lib/libretro/fceumm_libretro.so') in args and args[args.index('--scale')+1]=='integer'
  if mode!='off': assert args[args.index('--shader')+1].startswith('az-display-')
  else: assert '--shader' not in args
 print("PASS exact shipped NES launch route: valid inherited reflection socket, actual core and scale, all shader modes.")
