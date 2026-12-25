#!/usr/bin/env python3
from pathlib import Path
import struct,sys
from collections import Counter
root=Path(sys.argv[1]);total=0
for p in sorted(root.glob('mode-*.native')):
 _,ws,hs,cs=p.stem.split('-');w,h,c=map(int,(ws,hs,cs))
 raw=p.read_bytes();exp=p.with_suffix('.expanded').read_bytes()
 assert len(raw)==w*h*2 and len(exp)==640*480*2,(p,len(raw),len(exp))
 sx=2 if w<=320 else 1;sy=2 if h<=240 else 1
 x0=(640-w*sx)//2;y0=(480-h*sy)//2
 pix=lambda x,y:exp[2*(y*640+x):2*(y*640+x)+2]
 for y in range(h):
  for x in range(w):
   orig=raw[2*(y*w+x):2*(y*w+x)+2];cur=pix(x0+x*sx,y0+y*sy)
   assert orig==cur,(p,x,y,orig.hex(),cur.hex())
   for dy in range(sy):
    for dx in range(sx):assert cur==pix(x0+x*sx+dx,y0+y*sy+dy),(p,x,y)
 if x0:
  # Actual green data is exposed only when the GPU drawing rectangle
  # established it. Otherwise do not reveal neighboring VRAM.
  side=struct.unpack('<H',pix(0,y0))[0];assert side==(1984 if c else 0),(p,side)
 total+=w*h
 print(p.name,'native exact',w*h,'fringe',c)
assert total==2845184,total
for p in sorted(root.glob('texture-*.bilinear')):
 raw=p.with_suffix('').read_bytes();new=p.read_bytes();end=p.with_suffix('.nearest').read_bytes()
 assert raw==end,(p,'nearest restoration')
 changed=0
 for y in range(480):
  for x in range(640):
   i=2*(y*640+x)
   if raw[i:i+2]!=new[i:i+2]:
    changed+=1
    assert 80<=x<304 and 80<=y<304,(p,x,y,'outside triangle changed')
 assert changed>20000,(p,changed)
 print(p.name,'actual filtered pixels',changed,'nearest exact restore, sprite/HUD unaffected')
assert len(list(root.glob('texture-*.bilinear')))==3
