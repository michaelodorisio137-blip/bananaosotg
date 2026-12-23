#!/usr/bin/env python3
"""Exercise the actual libretro GX Wide core, both hardware-cropped and
fixed 320x240 canvases, with optional real layer session and no session."""
import os,sys,ctypes as C,mmap,tempfile,struct,pathlib,subprocess
from test import smsrom,mdrom,Info
P=pathlib.Path
kind=sys.argv[1]
so=str(P(sys.argv[2]).resolve())
mode=sys.argv[3]
target=P(sys.argv[4])
with tempfile.TemporaryDirectory() as d:
 folder=P(d)
 ext={'sms':'sms','gg':'gg','md':'md'}[kind]
 native=lambda: smsrom(kind=='gg') if kind!='md' else mdrom()
 rom=folder/f'test.{ext}';rom.write_bytes(native())
 if mode in ('expanded','layers'):os.environ['AZEEZ_EXPANDED_VIEWPORT']='1'
 else:os.environ.pop('AZEEZ_EXPANDED_VIEWPORT',None)
 for key in ('MIKEOS_LAYER_SESSION_DIR','MIKEOS_LAYER_CONTROL'):
  os.environ.pop(key,None)
 m=None
 if mode=='layers':
  f=folder/'control'
  ident={'sms':4,'gg':5,'md':3}[kind]
  f.write_bytes(struct.pack('<4I',0x52594c4d,1,ident,0xaa if kind=='md' else 0xa));f.chmod(0o600)
  fd=os.open(f,os.O_RDWR);m=mmap.mmap(fd,16);os.close(fd)
  os.environ['MIKEOS_LAYER_SESSION_DIR']=str(folder);os.environ['MIKEOS_LAYER_CONTROL']=str(f)
 lib=C.CDLL(so)
 ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p)
 VID=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
 AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16)
 BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t);POLL=C.CFUNCTYPE(None)
 INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
 class Geometry(C.Structure):
  _fields_=[('w',C.c_uint),('h',C.c_uint),('maxw',C.c_uint),('maxh',C.c_uint),('aspect',C.c_float)]
 class AV(C.Structure):
  _fields_=[('geo',Geometry),('fps',C.c_double),('rate',C.c_double)]
 frames=[None]; pixel=[2]
 @ENV
 def env(cmd,arg):
  if not arg:return False
  if cmd==10:
   pixel[0]=4 if C.cast(arg,C.POINTER(C.c_int)).contents.value==1 else 2
   return True
  if cmd in (9,31):
   C.cast(arg,C.POINTER(C.c_char_p)).contents.value=os.fsencode(folder);return True
  if cmd==37:
   g=C.cast(arg,C.POINTER(Geometry)).contents; assert g.w>0 and g.h>0;return True
  return False
 @VID
 def video(data,w,h,pitch):
  if data:
   assert w>0 and h>0 and pitch>=w*pixel[0]
   raw=C.string_at(data,pitch*h)
   frames[0]=(w,h,b''.join(raw[y*pitch:y*pitch+w*pixel[0]] for y in range(h)))
 @AUDIO
 def audio(a,b):pass
 @BATCH
 def batch(data,n):return n
 @POLL
 def poll():pass
 @INPUT
 def inp(a,b,c,d):return 0
 for n,x in [('environment',env),('video_refresh',video),('audio_sample',audio),('audio_sample_batch',batch),('input_poll',poll),('input_state',inp)]:
  getattr(lib,'retro_set_'+n)(x)
 lib.retro_init()
 raw=C.create_string_buffer(rom.read_bytes())
 info=Info(os.fsencode(rom),C.cast(raw,C.c_void_p),len(raw)-1,None)
 lib.retro_load_game.restype=C.c_bool
 assert lib.retro_load_game(C.byref(info))
 av=AV();lib.retro_get_system_av_info(C.byref(av))
 if mode in ('expanded','layers') and kind!='md':
  assert (av.geo.w,av.geo.h,av.geo.maxw,av.geo.maxh)==(320,240,320,240),list((av.geo.w,av.geo.h,av.geo.maxw,av.geo.maxh))
  assert abs(av.geo.aspect-4/3)<0.0001
 for _ in range(60):lib.retro_run()
 def write(name):
  w,h,data=frames[0];assert pixel[0]==2
  (target/name).write_bytes(struct.pack('<II',w,h)+data)
  print(kind,mode,name,w,h,'distinct pixels',len(set(data[i:i+2] for i in range(0,len(data),2))))
 write(f'{kind}-{mode}.raw')
 if mode=='layers':
  assert (folder/'ready').read_bytes()==struct.pack('<II',0x52594c4d,ident)
  for name,value in [('native',0x5),('off',0),('bg',0x2),('obj',0x8)]:
   if kind=='md':break
   struct.pack_into('<I',m,12,value)
   for _ in range(2):lib.retro_run()
   write(f'{kind}-layers-{name}.raw')
 lib.retro_unload_game();lib.retro_deinit()
 if m:m.close()
