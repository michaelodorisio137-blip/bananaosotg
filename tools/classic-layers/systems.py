#!/usr/bin/env python3
from pathlib import Path
import re,sys
p=Path(sys.argv[1]);s=p.read_text()
for id in ('mastersystem','sms','gamegear','gg'):
 if re.search(r'^\['+id+r'\]$',s,re.M):raise RuntimeError('Sega 8-bit descriptor already exists: '+id)
anchor='[c64]'
if s.count(anchor)!=1:raise RuntimeError('expected route anchor')
insert='''[mastersystem]
name = Sega Master System
maker = Sega
folder = mastersystem
ext = sms zip
run = /usr/libexec/banana/run-retroarch picodrive %ROM%
perf = powersave
aliases = sms, sega master system, master system

[gamegear]
name = Sega Game Gear
maker = Sega
folder = gamegear
ext = gg zip
run = /usr/libexec/banana/run-retroarch picodrive %ROM%
perf = powersave
aliases = gg, sega game gear, game gear

'''
p.write_text(s.replace(anchor,insert+anchor,1))
print('Added Master System and Game Gear library descriptors for actual PicoDrive core')
