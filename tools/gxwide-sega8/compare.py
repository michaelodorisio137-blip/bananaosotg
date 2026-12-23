#!/usr/bin/env python3
import struct,sys
from pathlib import Path
p=Path(sys.argv[1])
def read(name):
 raw=(p/name).read_bytes();w,h=struct.unpack('<2I',raw[:8]);d=raw[8:]
 assert len(d)==2*w*h
 return (w,h,lambda x,y:d[2*(y*w+x):2*(y*w+x+1)],d)
for kind,nw,nh in [('sms',256,192),('gg',160,144)]:
 w,h,native,d=read(kind+'-native.raw');assert (w,h)==(nw,nh)
 W,H,ext,e=read(kind+'-expanded.raw');assert (W,H)==(320,240)
 W,H,all_,a=read(kind+'-layers.raw');assert (W,H)==(320,240)
 _,_,native_layers,b=read(kind+'-layers-native.raw')
 _,_,off,c=read(kind+'-layers-off.raw')
 _,_,bg,d_=read(kind+'-layers-bg.raw')
 x0=(320-nw)//2;y0=(240-nh)//2
 assert all(native(x,y)==ext(x+x0,y+y0)==all_(x+x0,y+y0)==native_layers(x+x0,y+y0)
            for y in range(nh) for x in range(nw)),(kind,'native center changed')
 assert e==a,(kind,'missing layer session changes default pixels')
 assert all_(160,120)!=off(160,120),(kind,'background off ineffective')
 assert all_(0,100)!=native_layers(0,100),(kind,'native bg mode does not restrict exterior')
 edge=262 if kind=='gg' else 289
 assert all_(edge,88)!=bg(edge,88),(kind,'OBJ exterior absent')
 print('PASS',kind,'exact full center',nw*nh,'pixels, default without map, real outer BG/OBJ and native layer masks')
assert (p/'md-native-old.raw').read_bytes()==(p/'md-native.raw').read_bytes(),'Genesis native output changed'
assert (p/'md-expanded-old.raw').read_bytes()==(p/'md-expanded.raw').read_bytes(),'Genesis expanded output changed'
print('PASS Genesis old/new outputs byte identical.')
