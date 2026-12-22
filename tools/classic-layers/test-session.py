#!/usr/bin/env python3
import os,struct,tempfile,zipfile
from pathlib import Path
import session
from test import nrom,mdrom,snesrom,smsrom
os.environ['AZEEZ_EXPANDED_VIEWPORT']='1'
cases=[
 ('nes','fceumm_libretro.so','.nes',nrom,1,3,0xa),
 ('snes','bananasnes_libretro.so','.sfc',snesrom,2,15,0x1aa),
 ('megadrive','genesis_plus_gx_wide_libretro.so','.md',mdrom,3,15,0xaa),
 ('mastersystem','picodrive_libretro.so','.sms',smsrom,4,3,0xa),
 ('gamegear','picodrive_libretro.so','.gg',lambda:smsrom(True),5,3,0xa)]
def state(p):return struct.unpack('<4I',Path(p).read_bytes())
with tempfile.TemporaryDirectory() as d:
 root=Path(d);cores=root/'cores';cores.mkdir();profiles=root/'profiles'
 i=0
 for sys,name,ext,gen,k,caps,defaults in cases:
  core=cores/name;core.touch()
  rom=root/('native'+ext);raw=gen();rom.write_bytes(raw)
  def launch(r):
   global i
   i+=1;s=root/('session'+str(i));s.mkdir(mode=0o700)
   path=session.prepare(s,profiles,sys,str(core),str(r),cores)
   return s,path
  s,p=launch(rom)
  assert state(p)==(session.MAGIC,session.VERSION,k,defaults)
  _,_,c,v,h=(s/'meta').read_text().split();assert int(c)==caps and int(v)==defaults
  profile=profiles/(str(k)+'-'+h+'.profile')
  profile.write_bytes(struct.pack('<4I',session.MAGIC,session.VERSION,k,defaults&~3));profile.chmod(0o600)
  renamed=root/('rename'+ext);renamed.write_bytes(raw)
  _,p=launch(renamed);assert state(p)[-1]==defaults&~3
  archive=root/(sys+'.zip')
  with zipfile.ZipFile(archive,'w') as z:z.writestr('hidden'+ext,raw)
  _,p=launch(archive);assert state(p)[-1]==defaults&~3
  mod=root/('mod'+ext);new=bytearray(raw);new[0x300]^=1;mod.write_bytes(new)
  _,p=launch(mod);assert state(p)[-1]==defaults
  print('PASS',sys,'actual helper defaults; renamed and ZIP identity; mod isolation')
