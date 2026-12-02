#!/usr/bin/env python3
"""Generate derivative theme layers using only the immutable canonical artwork."""
from pathlib import Path
import sys, random, subprocess, xml.etree.ElementTree as E
theme,splash=map(Path,sys.argv[1:3])
ns='{http://www.w3.org/2000/svg}'
E.register_namespace('',ns[1:-1])
root=E.parse(Path(__file__).resolve().parent.parent/'assets/dungeon_o_badge_preview.svg').getroot()
badge=root.find(ns+'svg')
g=next(g for g in badge.findall(ns+'g') if g.get('clip-path')=='url(#badge)')
words=g.findall(ns+'g')
assert len(words)==2
colors=list(dict.fromkeys(r.get('fill') for r in g.findall(ns+'rect')))
blue=['#4061B1','#4FA9D5']
rainbow=[c for c in colors if c not in blue]
assert len(rainbow)>=5
def svg(w,h,body,view=None):
    return f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="{view or f"0 0 {w} {h}"}">{body}</svg>'
def png(path,data):
    subprocess.run(['rsvg-convert','-o',str(path)],input=data.encode(),check=True)
for name,word,view,w,h in [('dungeon-word',words[0],'710 7360 2440 355',488,71),('azeez-word',words[1],'730 7690 2760 275',552,55)]:
    png(theme/(name+'.png'),svg(w,h,E.tostring(word,encoding='unicode'),view))
def rect(x,y,w,h,c):
    return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="{c}"/>'
def grid():
    return rect(0,0,640,480,'#203743')+''.join(rect(x+1,y+1,19,19,blue[(x//20+y//20)%2]) for y in range(0,480,20) for x in range(0,640,20))
rng=random.Random(138)
# Tetromino pairs tile 4x2 bands, with independent palette choices.
shapes=[([(0,0),(1,0),(2,0),(1,1)],[(3,0),(0,1),(2,1),(3,1)]), ([(0,0),(1,0),(0,1),(1,1)],[(2,0),(3,0),(2,1),(3,1)]), ([(0,0),(1,0),(2,0),(0,1)],[(3,0),(1,1),(2,1),(3,1)])]
# Use connected pairs only: O/O and L/J; horizontal I/I.
shapes=[shapes[1],shapes[2], ([(0,0),(1,0),(2,0),(3,0)],[(0,1),(1,1),(2,1),(3,1)])]
def frame(x,y,w,h):
    body=[]
    for yy in range(y-8,y+h+8,16):
        for xx in range(x-8,x+w+8,32):
            if xx>=x and xx+32<=x+w and yy>=y and yy+16<=y+h: continue
            for shape in rng.choice(shapes):
                c=rng.choice(rainbow)
                for dx,dy in shape:
                    body.append(rect(xx+dx*8,yy+dy*8,8,8,c))
    return ''.join(body)
top=[(16,64,360,402),(396,64,228,218),(396,290,228,177)]
bottom=[(24,12,592,45),(24,70,592,348),(24,434,300,29)]
for name,boxes in [('top',top),('bottom',bottom)]:
    body=grid()+''.join(frame(*box) for box in boxes)
    png(theme/('stack-grid-'+name+'.png'),svg(640,480,body))
    png(splash/('stack-grid-'+name+'.png'),svg(640,480,body))
# A full-field loading mosaic, in connected tetromino pairs, bottom to top.
body=[]
for y in range(0,480,40):
    for x in range(0,640,80):
        for shape in rng.choice(shapes):
            c=rng.choice(colors)
            for dx,dy in shape: body.append(rect(x+dx*20+1,y+dy*20+1,19,19,c))
png(splash/'stack-load.png',svg(640,480,rect(0,0,640,480,'#000')+''.join(body)))
# Full-size transparent destination images for the boot transition.
for name,word,view,w,h,x,y in [('top',words[0],'710 7360 2440 355',320,47,10,3),('bottom',words[1],'730 7690 2760 275',240,24,390,451)]:
    inner=svg(w,h,E.tostring(word,encoding='unicode'),view).replace('<svg ','<svg x="'+str(x)+'" y="'+str(y)+'" ',1)
    png(splash/('stack-word-'+name+'.png'),svg(640,480,inner))
