#!/usr/bin/env python3
"""Reject a component whose ELF architecture, dependencies or symbol versions exceed live RG DS."""
from pathlib import Path
import re,subprocess,sys
core=Path(sys.argv[1]); root=Path(sys.argv[2])
def elf(p,*args):return subprocess.check_output(['readelf','-W',*args,str(p)],text=True)
assert 'AArch64' in elf(core,'-h')
def resolve(n):
 for d in ('lib','usr/lib'):
  p=root/d/n
  if p.is_file():return p
 raise AssertionError('missing RG DS dependency: '+n)
deps=re.findall(r'Shared library: \[([^\]]+)\]',elf(core,'-d'))
for dep in deps:
 p=resolve(dep);assert 'AArch64' in elf(p,'-h');print('RG DS dependency',dep,p)
need=elf(core,'-V'); needs=need.split("Version needs section",1)[1]; active=None; checks=0
for line in needs.splitlines():
 match=re.search(r'File: (\S+)',line)
 if match:active=match.group(1); allowed=set(re.findall(r'Name: (\S+)',elf(resolve(active),'-V').split('Version needs section',1)[0]))
 else:
  match=re.search(r'Name: (\S+)',line)
  if match:
   assert active and match.group(1) in allowed,(active,match.group(1),sorted(allowed))
   checks+=1
assert checks
print('PASS: all',len(deps),'AArch64 dependencies and',checks,'versioned symbol requirements accepted by exact 28.13 rootfs')

