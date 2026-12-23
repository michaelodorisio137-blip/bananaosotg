#!/usr/bin/env python3
from pathlib import Path
from importlib.machinery import SourceFileLoader
from importlib.util import spec_from_loader,module_from_spec
import tempfile,sys,zipfile,os
here=Path(__file__).resolve().parent
loader=SourceFileLoader('dd',str(here/'mikeos-mupen-dd')); m=module_from_spec(spec_from_loader(loader.name,loader)); loader.exec_module(m)
reset=Path(sys.argv[1]).resolve(); assert m.valid_disk(reset)
with tempfile.TemporaryDirectory() as d:
 p=Path(d); data=p/'data'; (data/'bios').mkdir(parents=True); core=p/'boot.so';core.touch(); rom=p/'cart.z64';rom.write_bytes(b'ROM'); cfg=p/'game.cfg';cfg.write_text('system_directory = "'+str(data/'bios')+'"\n'); a=['--config',str(cfg),'--appendconfig',str(cfg),'-L','/usr/lib/libretro/mupen64plus_next_libretro.so',str(rom)]
 runs=[]
 def run(cmd,env):
  runs.append((cmd,env))
  if 'MIKE64_DD_RESET' in env:
   opts=Path(env['MIKE64_DD_RECEIPT']).parent
   assert (opts/'Mupen64plus/IPL.n64').stat().st_size==m.IPL_SIZE
   assert Path(cmd[cmd.index('-L')+1])==core and Path(cmd[-1])==reset
   assert 'auto_overrides_enable = "false"' in (opts/'boot.cfg').read_text()
   if receipt is not None:Path(env['MIKE64_DD_RECEIPT']).write_bytes(receipt)
   return exitcode
  assert cmd==['retroarch',*a] and 'MIKE64_DD_RESET' not in env
  return 0
 def trial(expected,code=0,note=None,env=None):
  global receipt,exitcode
  receipt=note;exitcode=code;runs.clear();res=m.launch(a,data=data,core=core,reset=reset,env=env or {},run=run,temp_root=d);assert len(runs)==expected,(runs,res);assert not list(p.glob('mikeos-dd-*'));return res
 assert trial(1)==0
 with zipfile.ZipFile(data/'bios'/m.IPL_NAMES[-1],'w') as z:z.writestr('nested/ipl.n64',bytes.fromhex('80270740')+bytes(m.IPL_SIZE-4))
 assert trial(1)==0
 assert trial(1,3,b'M64B\n')==3
 assert trial(1,0,b'wrong')==0
 assert trial(2,0,b'M64B\n')==0
 assert trial(1,0,b'M64B\n',{'AZ_CART_ACTIVE':'1'})==0
 Path(str(rom)+'.ndd').touch();assert trial(1)==0
 assert rom.read_bytes()==b'ROM'
print('PASS: exact NDD/checksum, local ZIP staging, strict receipt and clean exit, no cartridge mutation')

# Exercise real child FD inheritance, not a mocked process.
r,w=os.pipe()
try:
 assert m.run_child([sys.executable,'-c','import os; os.write(int(os.environ["BANANA_REFLECTION_FD"]),b"FD")'],dict(os.environ,BANANA_DRM_LEASE_FD=str(r),BANANA_REFLECTION_FD=str(w)))==0
 assert os.read(r,2)==b'FD'
finally:
 os.close(r);os.close(w)
print('PASS: actual subprocess retains DRM lease and reflection descriptor')
