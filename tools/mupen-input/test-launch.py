import os,sys,tempfile,subprocess,json
from pathlib import Path
launcher=Path(sys.argv[1]).read_text()
with tempfile.TemporaryDirectory() as t:
 p=Path(t)
 def put(rel,body=''):
  f=p/rel
  f.parent.mkdir(parents=True,exist_ok=True)
  f.write_text(body)
  f.chmod(0o755)
  return f
 def local(s):
  for path in ('/usr/libexec/banana','/usr/lib/libretro','/usr/bin/banana-perf','/etc/banana','/data','/run/banana'):
   s=s.replace(path,str(p)+path)
  return s
 run=put('usr/libexec/banana/run-retroarch',local(launcher))
 for stub in ('usr/bin/banana-perf','usr/libexec/banana/azeez-perf-snapshot','usr/libexec/banana/ra-secrets','mock-bin/sync'):
  put(stub,'#!/bin/sh\nexit 0\n')
 for core in ('mupen64plus_next','parallel_n64','pcsx_rearmed'):
  put('usr/lib/libretro/'+core+'_libretro.so')
 for file in ('etc/banana/settings.conf','data/banana/settings.conf'):
  put(file,'ra_frontend = retroarch\nazeez_native_integer = off\ncore.n64 = parallel_n64\nra_swap_dpad_stick.n64 = on\n')
 put('data/retroarch/cores/mupen64plus_next_libretro.so','stale downloaded core')
 put('data/retroarch/retroarch.cfg',local('core_options_path = "/data/retroarch/retroarch-core-options.cfg"\nvideo_monitor_index = "2"\nvideo_driver = "gl"\n'))
 rom=put('data/roms/n64/Super Mario 64.z64','fixture')
 cfgdir=p/'data/retroarch/config/Mupen64Plus-Next'
 names=['Mupen64Plus-Next.opt','n64.opt','Super Mario 64.opt']
 opts='mupen64plus-cpucore = "pure_interpreter"\nmupen64plus-EnableNativeResFactor = "4"\nmupen64plus-ThreadedRenderer = "False"\nmupen64plus-CountPerOp = "3"\n'
 for n in names: put('data/retroarch/config/Mupen64Plus-Next/'+n,opts)
 put('data/retroarch/retroarch-core-options.cfg',opts)
 for n in ('.banana-defaults-1','.banana-defaults-n64-1','.banana-defaults-n64-2'):
  put('data/retroarch/'+n)
 put('run/banana/.keep')
 stub=put('mock-bin/retroarch',f'''#!/usr/bin/env python3
import os,sys,pathlib,json
p=pathlib.Path({str(p)!r})
cfg=p/'data/retroarch/config/Mupen64Plus-Next'
opts={{x.name:x.read_text() for x in cfg.glob('*.opt')}}
opts['global']=(p/'data/retroarch/retroarch-core-options.cfg').read_text()
(p/'result.json').write_text(json.dumps({{'argv':sys.argv,'vc':os.environ.get('AZEEZ_EXPANDED_VIEWPORT'),'swap':os.environ.get('MIKEOS_N64_SWAP'),'mode':os.environ.get('AZEEZ_N64_MODE'),'opts':opts,'perf':(p/'run/banana/retroarch-performance.cfg').read_text()}}))
''')
 env={**os.environ,'PATH':str(p/'mock-bin')+':'+os.environ['PATH'],'BANANA_SYSTEM':'n64','BANANA_DRM_LEASE_FD':'8','BANANA_RA_CMD':'/dev/null'}
 proc=subprocess.run(['sh',str(run),'mupen64plus_next',str(rom)],env=env,text=True,capture_output=True,timeout=20)
 assert (p/'result.json').exists(),proc.stderr
 result=json.loads((p/'result.json').read_text())
 assert result['argv'][result['argv'].index('-L')+1]==str(p/'usr/lib/libretro/mupen64plus_next_libretro.so')
 assert result['argv'][-1]==str(rom)
 assert result['vc']=='1'
 assert result['swap']=='1' and result['mode']=='240p',result
 assert 'video_scale_integer = "true"' in result['perf']
 assert 'video_max_swapchain_images = "3"' in result['perf']
 # Switch Off in actual settings and re-run, including stale environment.
 put('data/banana/settings.conf','ra_frontend = retroarch\nazeez_native_integer = off\ncore.n64 = parallel_n64\nra_swap_dpad_stick.n64 = off\n')
 env['MIKEOS_N64_SWAP']='1'
 (p/'result.json').unlink()
 subprocess.run(['sh',str(run),'mupen64plus_next',str(rom)],env=env,text=True,capture_output=True,timeout=20)
 assert json.loads((p/'result.json').read_text())['swap'] is None
 # Other emulator routes must not inherit the N64 input swap.
 env['BANANA_SYSTEM']='psx'
 (p/'result.json').unlink()
 other_rom=put('data/roms/psx/test.bin','fixture')
 subprocess.run(['sh',str(run),'pcsx_rearmed',str(other_rom)],env=env,text=True,capture_output=True,timeout=20)
 result=json.loads((p/'result.json').read_text())
 assert result['swap'] is None and result['argv'][-1]==str(other_rom),result
 assert result['argv'][result['argv'].index('-L')+1]==str(p/'usr/lib/libretro/pcsx_rearmed_libretro.so')
 print('PASS real launcher ignores stale N64 choices, exports only selected P1 swap, preserves default and PS1 route.')
