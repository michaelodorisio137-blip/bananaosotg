#!/usr/bin/env python3
"""Public-domain generated cartridges test actual libretro renderer/layer ABI."""
import ctypes as C,mmap,os,struct,tempfile,sys
from pathlib import Path
def nrom():
 p=bytearray()
 def emit(*bs):p.extend(bs)
 def wr(a,v):emit(0xa9,v,0x8d,a&255,a>>8)
 emit(0x78,0xd8,0xa2,0xff,0x9a,0xe8,0x8e,0,0x20,0x8e,1,0x20)
 for _ in range(2):emit(0x2c,2,0x20,0x10,0xfb)
 wr(0x2006,0x3f);wr(0x2006,0)
 for v in [0x0f,0x21,0x21,0x21]*4+[0x0f,0x16,0x16,0x16]*4:wr(0x2007,v)
 wr(0x2003,0)
 for i in range(64):
  for b in ([63,1,0,252] if i==0 else [0xf8,0,0,0]):wr(0x2004,b)
 wr(0x2005,0);wr(0x2005,0);wr(0x2006,0x20);wr(0x2006,0)
 wr(0x2005,0);wr(0x2005,0);wr(0x2001,0x1e)
 pc=0x8000+len(p);emit(0x4c,pc&255,pc>>8)
 p.extend(bytes(0x3ffa-len(p)));p.extend(struct.pack('<HHH',0x8000,0x8000,0x8000))
 return b'NES\x1a'+bytes([1,1])+bytes(10)+bytes(p)+bytes([255]*8+[0]*8)*2+bytes(8192-32)
def mdrom():
 p=bytearray(0x200);struct.pack_into('>II',p,0,0xfffe00,0x200)
 for i in range(2,64):struct.pack_into('>I',p,i*4,0x200)
 p[0x100:0x110]=b'SEGA GENESIS    ';p[0x120:0x150]=b'MIKEOS PUBLIC DOMAIN LAYER FIXTURE'.ljust(48,b' ')
 p[0x150:0x180]=p[0x120:0x150];p[0x180:0x18e]=b'GM TEST0000-00';p[0x1f0:0x200]=b'U'.ljust(16,b' ')
 def w(a,v):p.extend(struct.pack('>HHI',0x33fc,v&65535,a))
 def l(a,v):p.extend(struct.pack('>HII',0x23fc,v,a))
 def vr(a):l(0xc00004,0x40000000|((a&0x3fff)<<16)|((a>>14)&3))
 def reg(r,v):w(0xc00004,0x8000|(r<<8)|v)
 p.extend(bytes.fromhex('46fc2700'));l(0xa14000,0x53454741)
 for r,v in [(0,4),(1,4),(2,0x30),(3,0x34),(4,7),(5,0x78),(7,0),(11,0),(12,0),(13,0x3f),(15,2),(16,0),(17,0),(18,0)]:reg(r,v)
 l(0xc00004,0xc0000000)
 for v in [0,0x000e,0x00e0,0x0e00]+[0]*12:w(0xc00000,v)
 vr(32)
 for n in (1,2,3):
  for _ in range(16):w(0xc00000,0x1111*n)
 vr(0xe000)
 for _ in range(1024):w(0xc00000,1)
 vr(0xc000)
 for i in range(1024):w(0xc00000,2 if (i%32)%2==0 else 0)
 vr(0xf000)
 for v in (0x00c0,0x0400,3,0x017c):w(0xc00000,v)
 reg(1,0x44);p.extend(bytes.fromhex('60fe'))
 size=max(0x10000,(len(p)+0x7fff)&~0x7fff);p.extend(bytes(size-len(p)))
 struct.pack_into('>IIII',p,0x1a0,0,size-1,0xff0000,0xffffff)
 return bytes(p)
def snesrom():
 p=bytearray()
 def emit(*bs):p.extend(bs)
 def wr(a,v):emit(0xa9,v,0x8d,a&255,a>>8)
 emit(0x78,0x18,0xfb,0xe2,0x30)
 wr(0x2100,0x80);wr(0x2105,1);wr(0x2107,4);wr(0x210b,0)
 wr(0x2121,0)
 for v in [0,0,31,0]:wr(0x2122,v)
 wr(0x2115,0x80);wr(0x2116,0);wr(0x2117,0)
 # Tile 0, 4bpp: all pixels index1.
 for i in range(16):wr(0x2118,0xff if i<8 else 0);wr(0x2119,0)
 wr(0x210d,0);wr(0x210d,0);wr(0x210e,0);wr(0x210e,0)
 wr(0x212c,1);wr(0x212d,0);wr(0x2130,0);wr(0x2131,0);wr(0x2100,0x0f)
 emit(0x80,0xfe)
 p.extend(bytes(0x7fc0-len(p)));p.extend(b'MIKEOS LAYER FIXTURE '.ljust(21,b' '))
 p.extend(bytes([0x20,0,5,0,1,0,0,0xff,0xff,0,0]))
 p.extend(bytes(0x8000-len(p)));struct.pack_into('<H',p,0x7ffc,0x8000)
 return bytes(p)
def smsrom(gg=False):
 p=bytearray([0xf3,0x31,0xf0,0xdf])
 def out(port,value):p.extend((0x3e,value,0xd3,port))
 def reg(r,v):out(0xbf,v);out(0xbf,0x80|r)
 def addr(a,cram=False):out(0xbf,a&255);out(0xbf,(a>>8)|(0xc0 if cram else 0x40))
 for r,v in [(0,4),(1,0),(2,0xe),(5,0x7e),(6,0),(7,0),(8,0),(9,0)]:reg(r,v)
 addr(0,True)
 for i in range(32):
  if gg:out(0xbe,0x0f if i==1 else 0xf0 if i==17 else 0);out(0xbe,0)
  else:out(0xbe,3 if i==1 else 12 if i==17 else 0)
 addr(0)
 for n in range(8):
  for v in (255,0,0,0):out(0xbe,v)
 for n in range(8):
  for v in (255,0,0,0):out(0xbe,v)
 addr(0x3f00)
 for v in (63,0xd0):out(0xbe,v)
 addr(0x3f80)
 for v in (230 if gg else 252,1):out(0xbe,v)
 reg(1,0x40);p.extend((0x18,0xfe))
 p.extend(bytes(0x8000-len(p)));p[0x7ff0:0x7ff8]=b'TMR SEGA';p[0x7fff]=0x6c if gg else 0x4c
 return bytes(p)
class Info(C.Structure):
 _fields_=[('path',C.c_char_p),('data',C.c_void_p),('size',C.c_size_t),('meta',C.c_char_p)]
def run(kind,so,fixture_only=None):
 ident={'nes':(1,'nes',nrom,0xa),'gxwide':(3,'md',mdrom,0xaa),'snes':(2,'sfc',snesrom,0x2aa),'sms':(4,'sms',smsrom,0xa),'gg':(5,'gg',lambda:smsrom(True),0xa)}
 k,ext,generate,defaults=ident[kind]
 if fixture_only:Path(fixture_only).write_bytes(generate());return
 d=tempfile.TemporaryDirectory();folder=Path(d.name);rom=folder/f'layer-fixture.{ext}';rom.write_bytes(generate())
 control=folder/'control';fd=os.open(control,os.O_CREAT|os.O_RDWR,0o600)
 os.write(fd,struct.pack('<4I',0x52594c4d,1,k,defaults));m=mmap.mmap(fd,16);os.close(fd)
 os.environ['MIKEOS_LAYER_CONTROL']=str(control);os.environ['MIKEOS_LAYER_SESSION_DIR']=str(folder);os.environ['AZEEZ_EXPANDED_VIEWPORT']='1'
 lib=C.CDLL(str(Path(so).resolve()))
 ENV=C.CFUNCTYPE(C.c_bool,C.c_uint,C.c_void_p);VID=C.CFUNCTYPE(None,C.c_void_p,C.c_uint,C.c_uint,C.c_size_t)
 AUDIO=C.CFUNCTYPE(None,C.c_int16,C.c_int16);BATCH=C.CFUNCTYPE(C.c_size_t,C.c_void_p,C.c_size_t)
 POLL=C.CFUNCTYPE(None);INPUT=C.CFUNCTYPE(C.c_int16,C.c_uint,C.c_uint,C.c_uint,C.c_uint)
 pixel_size=[4];frame=[None]
 @ENV
 def env(cmd,arg):
  if cmd==10:
   pixel_size[0]=4 if C.cast(arg,C.POINTER(C.c_int)).contents.value==1 else 2;return True
  if cmd in (9,31):
   C.cast(arg,C.POINTER(C.c_char_p)).contents.value=os.fsencode(folder);return True
  return False
 @VID
 def video(data,w,h,pitch):
  if data:frame[0]=(w,h,pitch,C.string_at(data,h*pitch))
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
 raw=C.create_string_buffer(rom.read_bytes());info=Info(os.fsencode(rom),C.cast(raw,C.c_void_p),len(raw)-1,None)
 lib.retro_load_game.restype=C.c_bool;assert lib.retro_load_game(C.byref(info))
 for _ in range(30):lib.retro_run()
 assert (folder/'ready').read_bytes()==struct.pack('<II',0x52594c4d,k)
 def getmode(value):
  struct.pack_into('<I',m,12,value);lib.retro_run();lib.retro_run()
  w,h,pitch,data=frame[0];size=pixel_size[0]
  return w,h,lambda x,y:data[y*pitch+x*size:y*pitch+(x+1)*size]
 w,h,alls=getmode(defaults)
 _,_,none=getmode(0)
 print(kind,'geometry',w,h,'center',alls(w//2,h//2).hex(),none(w//2,h//2).hex())
 if kind=='nes':
  _,_,nativebg=getmode(0x9);_,_,noobj=getmode(0x2);_,_,objonly=getmode(0x8)
  assert (w,h)==(320,240)
  assert alls(0,100)==alls(100,100) and alls(100,100)!=none(100,100)
  assert nativebg(100,100)==alls(100,100) and nativebg(0,100)==none(0,100)
  assert alls(290,65)!=noobj(290,65) and alls(290,65)==objonly(290,65)
 elif kind=='gxwide':
  _,_,nativea=getmode(0xa9);_,_,nobgA=getmode(0xa8);_,_,nobgB=getmode(0xa2)
  colors=[set(z(x,100) for x in range(w)) for z in (alls,nativea,nobgA,nobgB,none)]
  assert len(colors[0])>=2 and colors[2]!=colors[0] and colors[3]!=colors[0] and len(colors[4])==1
  assert (w,h)==(320,240) and any(alls(x,100)!=nativea(x,100) for x in range(32))
  assert all(alls(x,100)==nativea(x,100) for x in range(32,288))
 elif kind=='snes':
  assert (w,h)==(320,240),(w,h);_,_,native=getmode(0x2a9)
  assert alls(100,100)!=none(100,100) and alls(0,100)!=none(0,100)
  assert alls(100,100)==native(100,100) and native(0,100)==none(0,100)
 else:
  assert (w,h)==(320,240),(w,h)
  _,_,native=getmode(0x5);_,_,bgonly=getmode(0x2);_,_,objonly=getmode(0x8)
  assert alls(w//2,h//2)!=none(w//2,h//2)
  assert native(w//2,h//2)==alls(w//2,h//2)
  assert alls(0,100)!=native(0,100) and native(0,100)==none(0,100)
  edge=262 if kind=='gg' else 289
  assert alls(edge,88)!=bgonly(edge,88) and alls(edge,88)==objonly(edge,88)
 lib.retro_unload_game();lib.retro_deinit();m.close();d.cleanup()
 print('PASS actual libretro renderer',kind)
if __name__=='__main__':run(sys.argv[1],sys.argv[2],sys.argv[3] if len(sys.argv)>3 else None)
