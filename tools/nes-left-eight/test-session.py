#!/usr/bin/env python3
"""Exercise actual NES profile helper and actual core ACK with raw, ZIP and 7z content."""
import ctypes as C, hashlib, os, runpy, struct, subprocess, sys, tempfile, zipfile
from pathlib import Path
from test import rom,Info
m=runpy.run_path(sys.argv[1]);core=Path(sys.argv[2]).resolve()
data=rom(0x18,3,32)
def ack(folder,control,raw):
 os.environ['MIKEOS_LAYER_SESSION_DIR']=str(folder);os.environ['MIKEOS_LAYER_CONTROL']=str(control)
 lib=C.CDLL(str(core))
 ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p);VID=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
 AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16);BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t)
 POLL=C.CFUNCTYPE(None);INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
 @ENV
 def env(cmd,arg):
  if cmd==10:return True
  if cmd in (9,31):C.cast(arg,C.POINTER(C.c_char_p)).contents.value=os.fsencode(folder);return True
  return False
 @VID
 def video(p,w,h,pitch):pass
 @AUDIO
 def audio(a,b):pass
 @BATCH
 def batch(data,n):return n
 @POLL
 def poll():pass
 @INPUT
 def inp(a,b,c,d):return 0
 for n,x in [('environment',env),('video_refresh',video),('audio_sample',audio),('audio_sample_batch',batch),('input_poll',poll),('input_state',inp)]:getattr(lib,'retro_set_'+n)(x)
 lib.retro_init();buf=C.create_string_buffer(raw.read_bytes());info=Info(os.fsencode(raw),C.cast(buf,C.c_void_p),len(buf)-1,None)
 lib.retro_load_game.restype=C.c_bool;assert lib.retro_load_game(C.byref(info))
 for _ in range(3):lib.retro_run()
 assert (folder/'ready').read_bytes()==struct.pack('<II',0x52594c4d,1)
 lib.retro_unload_game();lib.retro_deinit()
with tempfile.TemporaryDirectory() as td:
 folder=Path(td);raw=folder/'fixture ROM.nes';raw.write_bytes(data)
 z=folder/'fixture.zip';sz=folder/'fixture.7z';amb=folder/'ambiguous.7z'
 with zipfile.ZipFile(z,'w') as f:f.write(raw,'nested/renamed.nes')
 seven=os.getenv('MIKEOS_TEST_7ZZ','/usr/bin/7zz')
 subprocess.run([seven,'a','-t7z','-y',str(sz),raw.name],cwd=folder,check=True,stdout=subprocess.DEVNULL)
 other=folder/'different.nes';other.write_bytes(data[:-1]+b'X')
 subprocess.run([seven,'a','-t7z','-y',str(amb),raw.name,other.name],cwd=folder,check=True,stdout=subprocess.DEVNULL)
 os.environ['AZEEZ_EXPANDED_VIEWPORT']='1';profiles=folder/'profiles';h=hashlib.sha256(data).hexdigest()
 expected=struct.pack('<4I',0x52594c4d,1,1,10)
 for i,path in enumerate([raw,z,sz]):
  d=folder/f'session{i}';d.mkdir(mode=0o700)
  ctrl=Path(m['prepare'](d,profiles,'nes',str(core),str(path),core.parent))
  assert ctrl.read_bytes()==expected
  assert (d/'meta').read_text()==f'1 2 3 10 {h}\n'
  ack(d,ctrl,raw)
  if i==0:
   expected=struct.pack('<4I',0x52594c4d,1,1,8)
   profile=profiles/('1-'+h+'.profile');profile.write_bytes(expected);profile.chmod(0o600)
  print('PASS actual core ready ACK and shared per-game identity:',path.suffix)
 assert len(list(profiles.glob('*.profile')))==1
 try:m['rom_bytes'](amb,1)
 except ValueError:pass
 else:raise AssertionError('ambiguous 7z accepted')
 print('PASS ambiguous archive rejected; profile identity is exact ROM bytes')
