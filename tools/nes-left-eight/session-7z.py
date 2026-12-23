#!/usr/bin/env python3
"""Patch exact shipped classic-layer session to cover single-ROM 7z NES archives."""
from pathlib import Path
import sys
p=Path(sys.argv[1]);s=p.read_text()
a='import hashlib, json, os, stat, struct, sys, tempfile, zipfile'
assert s.count(a)==1
s=s.replace(a,a+'\nimport selectors, subprocess, time',1)
a='def rom_bytes(path,kind):\n'
b='''def bounded_7zz(args,limit,timeout=15):
 # Native 7zz is already shipped on RG DS. No output files are created.
 # Cap both listing and content; kill and reap on error/timeout.
 cmd=['/usr/bin/7zz',*args]
 if not Path(cmd[0]).is_file():raise ValueError('7z decoder unavailable')
 deadline=time.monotonic()+timeout
 with subprocess.Popen(cmd,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,stdin=subprocess.DEVNULL) as proc:
  try:
   out=bytearray()
   with selectors.DefaultSelector() as sel:
    sel.register(proc.stdout,selectors.EVENT_READ)
    while True:
     left=deadline-time.monotonic()
     if left<=0 or not sel.select(left):raise ValueError('7z decoder timeout')
     data=os.read(proc.stdout.fileno(),min(65536,limit+1-len(out)))
     if not data:break
     out.extend(data)
     if len(out)>limit:raise ValueError('7z decoded data exceeds limit')
   if proc.wait(timeout=max(0.1,deadline-time.monotonic())):raise ValueError('7z decoder failed')
   return bytes(out)
  except (ValueError,OSError,subprocess.TimeoutExpired):
   if proc.poll() is None:proc.kill()
   proc.wait()
   raise ValueError('7z read failed')
def nes_7z_bytes(path):
 path=str(path.absolute())
 raw=bounded_7zz(['l','-slt','-ba','-sccUTF-8','--',path],1024*1024)
 try:listing=raw.decode('utf-8','strict').replace('\\r\\n','\\n')
 except UnicodeDecodeError:raise ValueError('invalid 7z listing')
 entries=[]
 for block in listing.split('\\n\\n'):
  fields={}
  for line in block.splitlines():
   if ' = ' in line:
    k,v=line.split(' = ',1)
    if k in fields:raise ValueError('ambiguous 7z listing')
    fields[k]=v
  name=fields.get('Path','')
  if not name or Path(name).suffix.lower()!='.nes':continue
  if fields.get('Folder')=='+' or fields.get('Attributes','').startswith('D'):continue
  if any(ord(c)<32 for c in name) or fields.get('Encrypted')=='+':raise ValueError('unsupported archive entry')
  if not fields.get('Size','').isdecimal():raise ValueError('invalid archive size')
  size=int(fields['Size'])
  if size<16 or size>MAX_ROM:raise ValueError('invalid archive ROM size')
  entries.append((name,size))
 if len(entries)!=1:raise ValueError('ambiguous 7z ROM archive')
 name,size=entries[0]
 data=bounded_7zz(['x','-so','-spd','-y','-bso0','-bsp0','--',path,name],size)
 if len(data)!=size:raise ValueError('7z ROM size mismatch')
 return data
def rom_bytes(path,kind):
 if kind==1 and path.suffix.lower()=='.7z':return nes_7z_bytes(path)
'''
assert s.count(a)==1;s=s.replace(a,b,1);p.write_text(s)
