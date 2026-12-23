#!/usr/bin/env python3
"""Select opposite source-row order for verified SNES on the RG DS.
No change to fade, HUD, output geometry, or any other producer."""
import re
from pathlib import Path
import sys

def variant(shader):
    old='vec2 p=vec2(uv.x,1.0-uv.y);'
    assert shader.count(old)==1
    return shader.replace(old,'vec2 p=uv;')

if sys.argv[1]=='--shader':
    Path(sys.argv[3]).write_text(variant(Path(sys.argv[2]).read_text()))
    sys.exit(0)

src=Path(sys.argv[1])
p=src/'water-source.h'
h=p.read_text()
assert 'mirrorWaterSnes' not in h
m=re.fullmatch(r'static const char mirrorWater\[\]=R"MIKEOS_WATER\((.*)\)MIKEOS_WATER";\n',h, re.S)
assert m
p.write_text(h+'static const char mirrorWaterSnes[]=R"MIKEOS_WATER('+variant(m.group(1))+')MIKEOS_WATER";\n')
p=src/'main.cpp'
s=p.read_text()
for a,b in [
    ('int mirrorFd)', 'int mirrorFd, bool snesSourceBottomUp, bool nesStartupGrace)'),
    ('nowMs(),mirrorWater,&disp.mirrorCookie)', 'nowMs(),snesSourceBottomUp?mirrorWaterSnes:mirrorWater,&disp.mirrorCookie)'),
    ('t-lastMirrorStart>1000', 't-lastMirrorStart>(nesStartupGrace?10000:1000)'),
    ('mirrorLink.takeOwner());', 'mirrorLink.takeOwner(),sd.id=="snes",sd.id=="nes");')
]:
    assert s.count(a)==1, (a,s.count(a))
    s=s.replace(a,b)
p.write_text(s)
print("SNES only: correct source-row orientation; preserve shared fade, HUD and original rendering.")
