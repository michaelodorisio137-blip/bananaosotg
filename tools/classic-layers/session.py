#!/usr/bin/env python3
"""Prepare one private classic layer session after the *actual* launcher selects its core and content."""
import hashlib, json, os, stat, struct, sys, tempfile, zipfile
from pathlib import Path

MAGIC=0x52594c4d
VERSION=1
KINDS={'nes':1,'snes':2,'megadrive':3,'genesis':3,'mastersystem':4,'sms':4,'gamegear':5,'gg':5}
EXTS={1:{'.nes'},2:{'.sfc','.smc'},3:{'.md','.bin','.gen'},4:{'.sms'},5:{'.gg'}}
# (core name, layer count, actual Extend capability mask, valid defaults)
POLICY={
 (1,'fceumm_libretro.so'):(2,0x3,0xa),
 (2,'bananasnes_libretro.so'):(5,0xf,0x1aa), # native SNES OBJ until real exterior renderer exists
 (3,'genesis_plus_gx_wide_libretro.so'):(4,0xf,0xaa),
 (3,'picodrive_libretro.so'):(4,0,0x55),
 (4,'picodrive_libretro.so'):(2,0x3,0xa), # actual Mode 4 VDP map and SAT exterior
 (5,'picodrive_libretro.so'):(2,0x3,0xa), # actual LCD backing raster and VDP exterior
}
MAX_ROM=64*1024*1024
def require_dir(p):
 st=p.lstat()
 if not stat.S_ISDIR(st.st_mode) or stat.S_ISLNK(st.st_mode) or st.st_uid!=os.geteuid() or st.st_mode&0o077:
  raise ValueError(f'not a private directory: {p}')
def read_file(path,limit):
 fd=os.open(path,os.O_RDONLY|os.O_CLOEXEC|os.O_NOFOLLOW)
 try:
  st=os.fstat(fd)
  if not stat.S_ISREG(st.st_mode) or st.st_size>limit: raise ValueError('not a bounded regular file')
  with os.fdopen(fd,'rb',closefd=False) as f: return f.read(limit+1)
 finally:os.close(fd)
def rom_bytes(path,kind):
 if path.suffix.lower()=='.zip':
  with zipfile.ZipFile(path) as z:
   entries=[e for e in z.infolist() if not e.is_dir() and Path(e.filename).suffix.lower() in EXTS[kind]]
   if len(entries)!=1 or entries[0].file_size>MAX_ROM: raise ValueError('ambiguous or oversized ROM archive')
   return z.read(entries[0])
 if path.suffix.lower() not in EXTS[kind]: raise ValueError('unsupported content format')
 return read_file(path,MAX_ROM)
def clean(b):
 return ''.join(chr(c) if 32<=c<=126 else '?' for c in b.rstrip(b'\x00 '))[:80]
def identity(rom,kind):
 if kind==1:
  if len(rom)<16 or rom[:4]!=b'NES\x1a': raise ValueError('not an iNES cartridge')
  # NES has no standard internal title; include mapper and submapper, exact ROM revision via hash.
  native={'format':'iNES2' if rom[7]&12==8 else 'iNES','mapper':(rom[6]>>4)|(rom[7]&0xf0),'submapper':rom[8]>>4 if rom[7]&12==8 else None}
 elif kind==2:
  # SNES copier headers omitted only when identifying metadata. Full content hash still isolates exact input.
  view=rom[512:] if len(rom)%1024==512 else rom
  candidates=[]
  for i in (0x7fc0,0xffc0,0x40ffc0):
   if len(view)>=i+32:
    h=view[i:i+32]
    check,inv=int.from_bytes(h[30:32],'little'),int.from_bytes(h[28:30],'little')
    score=(3 if check^inv==0xffff else 0)+sum(32<=v<127 for v in h[:21])/21+(2 if h[21]&0xf in (0,1,2,3,5) else 0)
    candidates.append((score,h))
  if not candidates:raise ValueError('no SNES header')
  h=max(candidates,key=lambda x:x[0])[1]
  native={'title':clean(h[:21]),'mapper':h[21],'cartridge_type':h[22],'revision':h[27],'checksum':h[30:32].hex()}
 elif kind==3:
  if len(rom)<0x200 or b'SEGA' not in rom[0x100:0x110]:raise ValueError('not a linear Genesis cartridge')
  native={'title':clean(rom[0x150:0x180]),'product_id':clean(rom[0x180:0x18e]),'region':clean(rom[0x1f0:0x200])}
 else:
  h=next((rom[a:a+16] for a in (0x7ff0,0x3ff0,0x1ff0) if rom[a:a+8]==b'TMR SEGA'),b'')
  native={'format':'Sega 8-bit','product_id':h[12:15].hex() if h else None,'revision':h[14]&15 if h else None}
 # No filename-dependent fallback. The exact content hash prevents revision collision, also for mods.
 return hashlib.sha256(rom).hexdigest(),native
def sanitize(value,count,caps,defaults):
 if not isinstance(value,int):return defaults
 out=0
 for i in range(count):
  m=(value>>(i*2))&3
  if m==3 or (m==2 and not (caps>>i)&1):m=(defaults>>(2*i))&3
  out|=m<<(i*2)
 return out
def atomic(p,data):
 fd,tmp=tempfile.mkstemp(prefix='.new-',dir=p.parent)
 try:
  with os.fdopen(fd,'wb') as f:
   f.write(data);f.flush();os.fsync(f.fileno())
  os.replace(tmp,p)
 except BaseException:
  try:os.unlink(tmp)
  except FileNotFoundError:pass
  raise
def prepare(session,profiles,system,core,rom,core_root=Path('/usr/lib/libretro')):
 require_dir(session)
 k=KINDS.get(system)
 core=Path(core)
 if core.parent!=core_root or not core.is_file() or core.is_symlink():raise ValueError('unsupported core path')
 if (k,core.name) not in POLICY:raise ValueError('unsupported actual core')
 # Historical native expanded renderer has to be actually enabled.
 if core.name in ('fceumm_libretro.so','bananasnes_libretro.so','genesis_plus_gx_wide_libretro.so') and os.getenv('AZEEZ_EXPANDED_VIEWPORT')!='1':
  raise ValueError('expanded viewport not enabled for this launch')
 count,caps,defaults=POLICY[k,core.name]
 data=rom_bytes(Path(rom),k)
 digest,meta=identity(data,k)
 profiles.mkdir(mode=0o700,parents=True,exist_ok=True)
 require_dir(profiles)
 stem=f'{k}-{digest}'
 profile=profiles/(stem+'.profile')
 value=defaults
 try:
  raw=read_file(profile,16)
  if len(raw)==16:
   magic,version,kind,saved=struct.unpack('<4I',raw)
   if (magic,version,kind)==(MAGIC,VERSION,k):value=sanitize(saved,count,caps,defaults)
 except FileNotFoundError:pass
 except ValueError:pass
 # Identity and capabilities are independent of save paths. Metadata has no ROM bytes.
 atomic(profiles/(stem+'.json'),json.dumps({'sha256':digest,'hardware':k,'native':meta},ensure_ascii=True).encode()+b'\n')
 atomic(session/'control',struct.pack('<4I',MAGIC,VERSION,k,value))
 atomic(session/'meta',f'{k} {count} {caps} {defaults} {digest}\n'.encode())
 try:(session/'ready').unlink()
 except FileNotFoundError:pass
 return str(session/'control')
def main():
 try:
  session=Path(os.environ['MIKEOS_LAYER_SESSION_DIR']);profiles=Path(os.environ['MIKEOS_LAYER_PROFILE_ROOT'])
  if session.parent!=Path('/run/banana') or not session.name.startswith('classic-layers.'):raise ValueError('not an owned classic session')
  print(prepare(session,profiles,*sys.argv[1:4]))
 except (ValueError,KeyError,OSError,zipfile.BadZipFile) as e:
  print(f'Classic layers unavailable: {e}',file=sys.stderr)
  return 1
 return 0
if __name__=='__main__':raise SystemExit(main())
