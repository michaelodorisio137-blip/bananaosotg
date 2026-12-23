#!/usr/bin/env python3
"""Real libretro video callback from controlled NROMs, including masked left eight."""
import ctypes as C,os,struct,tempfile,sys,subprocess
from pathlib import Path
def rom(mask,scroll,behind):
 p=bytearray()
 def emit(*bs):p.extend(bs)
 def wr(a,v):emit(0xa9,v,0x8d,a&255,a>>8)
 emit(0x78,0xd8,0xa2,0xff,0x9a,0xe8,0x8e,0,0x20,0x8e,1,0x20)
 for _ in range(2):emit(0x2c,2,0x20,0x10,0xfb)
 wr(0x2006,0x3f);wr(0x2006,0)
 for v in [0xf,0x21,0x25,0x28]*4+[0xf,0x16,0x12,0x18]*4:wr(0x2007,v)
 wr(0x2003,0)
 for i in range(64):
  for b in ([63,1,behind,0] if i==0 else [0xf8,0,0,0]):wr(0x2004,b)
 wr(0x2006,0x20);wr(0x2006,0);wr(0x2005,scroll);wr(0x2005,0);wr(0x2001,mask)
 pc=0x8000+len(p);emit(0x4c,pc&255,pc>>8)
 p.extend(bytes(0x3ffa-len(p)));p.extend(struct.pack('<HHH',0x8000,0x8000,0x8000))
 return b'NES\x1a'+bytes([1,1])+bytes(10)+bytes(p)+bytes([0xaa]*8+[0]*8+[255]*8+[0]*8)+bytes(8192-32)
class Info(C.Structure):
 _fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
def run(so,mask,scroll,behind,expanded,layers,out):
 with tempfile.TemporaryDirectory() as td:
  folder=Path(td);path=folder/'fixture.nes';data=rom(mask,scroll,behind);path.write_bytes(data)
  control=folder/'control';control.write_bytes(struct.pack('<4I',0x52594c4d,1,1,layers));control.chmod(0o600)
  os.environ['MIKEOS_LAYER_CONTROL']=str(control)
  if expanded:os.environ['AZEEZ_EXPANDED_VIEWPORT']='1'
  else:os.environ.pop('AZEEZ_EXPANDED_VIEWPORT',None)
  lib=C.CDLL(str(Path(so).resolve()))
  ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p);VID=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
  AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16);BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t)
  POLL=C.CFUNCTYPE(None);INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
  bpp=[4];frame=[None]
  @ENV
  def env(cmd,arg):
   if cmd==10:
    bpp[0]=4 if C.cast(arg,C.POINTER(C.c_int)).contents.value==1 else 2;return True
   if cmd in (9,31):C.cast(arg,C.POINTER(C.c_char_p)).contents.value=os.fsencode(folder);return True
   return False
  @VID
  def video(p,w,h,pitch):
   if p:
    frame[0]=(w,h,bpp[0],b''.join(C.string_at(p+y*pitch,w*bpp[0]) for y in range(h)))
  @AUDIO
  def audio(a,b):pass
  @BATCH
  def batch(data,n):return n
  @POLL
  def poll():pass
  @INPUT
  def inp(a,b,c,d):return 0
  for n,x in [('environment',env),('video_refresh',video),('audio_sample',audio),('audio_sample_batch',batch),('input_poll',poll),('input_state',inp)]:getattr(lib,'retro_set_'+n)(x)
  lib.retro_init();raw=C.create_string_buffer(data);info=Info(os.fsencode(path),C.cast(raw,C.c_void_p),len(data),None)
  lib.retro_load_game.restype=C.c_bool;assert lib.retro_load_game(C.byref(info))
  lib.retro_serialize_size.restype=C.c_size_t
  lib.retro_serialize.argtypes=[C.c_void_p,C.c_size_t];lib.retro_serialize.restype=C.c_bool
  for _ in range(100):lib.retro_run()
  w,h,b,p=frame[0];Path(out).write_bytes(struct.pack('<3I',w,h,b)+p)
  sz=lib.retro_serialize_size();buf=C.create_string_buffer(sz);assert lib.retro_serialize(buf,sz)
  Path(str(out)+'.state').write_bytes(buf.raw)
  lib.retro_unload_game();lib.retro_deinit()
def compare(base,patched):
 with tempfile.TemporaryDirectory() as td:
  d=Path(td);cache={}
  def get(core,mask,scroll,behind,expanded,layers):
   k=(core,mask,scroll,behind,expanded,layers)
   if k not in cache:
    f=d/str(len(cache));subprocess.run([sys.executable,__file__,'run',core,*map(str,k[1:]),str(f)],check=True,stdout=subprocess.DEVNULL)
    data=f.read_bytes();w,h,b=struct.unpack('<3I',data[:12]);cache[k]=((w,h,b,data[12:]),Path(str(f)+'.state').read_bytes())
   return cache[k]
  def pix(frame,x,y):
   w,h,b,p=frame;return p[(y*w+x)*b:(y*w+x+1)*b]
  total=0
  for scroll in (0,3,7):
   for behind in (0,32):
    # Both hidden, BG-only clipped, OBJ-only clipped, neither clipped.
    for mask in (0x18,0x1a,0x1c,0x1e):
     for mode in (10,5,0,8,2,9,6):
      old,osv=get(base,mask,scroll,behind,1,mode)
      fixed,fsv=get(patched,mask,scroll,behind,1,mode)
      expected_mask=mask | (2 if mode&3==2 else 0) | (4 if (mode>>2)&3==2 else 0)
      expected,_=get(base,expected_mask,scroll,behind,1,mode)
      assert old[:3]==fixed[:3]==expected[:3] and old[:2]==(320,240)
      assert osv==fsv,'Emulated savestate changed'
      changes=0
      for y in range(240):
       for x in range(320):
        if 32<=x<40 and 20<=y<220:
         assert pix(fixed,x,y)==pix(expected,x,y),(scroll,behind,mask,mode,x,y,pix(fixed,x,y),pix(expected,x,y))
         changes+=pix(old,x,y)!=pix(fixed,x,y)
        elif not 32<=x<40:
         assert pix(old,x,y)==pix(fixed,x,y),(scroll,behind,mask,mode,x,y)
      if mask==0x18 and mode==10:assert changes>700,changes
      if mask==0x1a and mode==8:assert changes>0,changes
      if expected_mask==mask:assert old==fixed
      total+=1
    a,ast=get(base,0x18,scroll,behind,0,10);b,bst=get(patched,0x18,scroll,behind,0,10);assert a==b and ast==bst,'Native raster altered'
    a,ast=get(base,0,scroll,behind,1,10);b,bst=get(patched,0,scroll,behind,1,10);assert a==b and ast==bst,'Full-screen blanking altered'
    print(f'PASS fine X={scroll}, sprite priority={behind}: all four edge mask combinations, seven layer modes, native and blanking exact')
  print(f'PASS {total} expanded cases and native/blanking regessions')
if __name__=='__main__':
 if sys.argv[1]=='run':
  args=sys.argv[2:];run(args[0],*map(int,args[1:6]),args[6])
 else:compare(*sys.argv[1:3])
