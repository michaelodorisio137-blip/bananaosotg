"""Source-anchored VI geometry and real GLES3 nearest resample, synthetic pixels only."""
from pathlib import Path
import tempfile, subprocess, sys
src=Path(sys.argv[1])/'GLideN64/src'
fb_source=(src/'FrameBuffer.cpp').read_text()
assert 'center.mask=blitMask::COLOR_BUFFER;' in fb_source
assert 'center.readBuffer=pBuffer->m_FBO; center.drawBuffer=pBuffer->m_canvasFBO;' in fb_source
assert 'center.dstX0=FrameBuffer::atlasX(c)+c.x; center.dstY0=c.y;' in fb_source
assert 'const int targetW=wideVI?nativeW:640/outScale,targetH=wideVI?240:480/outScale;' in fb_source
assert 'edge::viCanvas(' in (src/'GraphicsDrawer.cpp').read_text()
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'geometry.cpp';p.write_text(r'''#include "AzeezEdge.h"
#include <cstdio>
#include <cassert>
int main(){for(int w:{336,384,400,448,480,512,576,640}){
 unsigned xadd=(w*1024+320)/640;
 assert(edge::wideProgressive(w,240,xadd,1024,false));
 assert(!edge::viCanvas(w,240,w,xadd,1024,false).valid);
 auto c=edge::viCanvas(w-32,216,w,xadd,1024,false);
 assert(c.valid);std::printf("%d %d %d %d %d %d\n",c.width,c.height,c.x,c.y,c.targetWidth,c.targetHeight);
}}''');exe=Path(d)/'geometry'
 subprocess.run(['g++','-std=c++11','-I',str(src),str(p),'-o',str(exe)],check=True)
 modes=[list(map(int,l.split())) for l in subprocess.check_output([str(exe)],text=True).splitlines()]
fixture=Path(__file__).with_name('canvas-raster-test.py')
exec(fixture.read_text().split('for line in subprocess.check_output([sys.argv[1]],text=True).splitlines():')[0])
for w,h,x,y,tw,th in modes:
 nf,nt=fb(w,h); pf,pt=fb(tw,th); of,ot=fb(640,480)
 draw(nf,0,0,w,h);native=read(nf,w,h)
 draw(pf,x,y,w,h,tw,th);surround=read(pf,tw,th)
 # Like production: copy centre within logical atlas, then a single VI pass.
 blit(nf,pf,(0,0,w,h),(x,y,x+w,y+h));logical=read(pf,tw,th)
 assert read(nf,w,h)==native
 for r in range(th):
  for i in range(tw):
   inside=x<=i<x+w and y<=r<y+h
   off=((r-y)*w+i-x)*4 if inside else (r*tw+i)*4
   assert logical[(r*tw+i)*4:(r*tw+i)*4+4]==(native if inside else surround)[off:off+4]
 blit(pf,of,(0,0,tw,th),(0,480,640,0));out=read(of,640,480)
 # GL_NEAREST tie coordinates allow either immediately adjacent source sample.
 for r in range(480):
  sy=(479-r)//2
  for i in range(640):
   q=(2*i+1)*tw; sx=q//1280
   expected=logical[(sy*tw+sx)*4:(sy*tw+sx)*4+4]
   value=out[(r*640+i)*4:(r*640+i)*4+4]
   if value!=expected:
    assert q%1280==0 and sx>0 and value==logical[(sy*tw+sx-1)*4:(sy*tw+sx-1)*4+4],(tw,i,r,value,expected)
 assert all(out[i+2]!=0 for i in range(0,len(out),4))
 # Full native raster similarly fills 640x480 with every source column/row represented.
 full,ft=fb(tw,th); draw(full,0,0,tw,th); orig=read(full,tw,th)
 blit(full,of,(0,0,tw,th),(0,480,640,0));fullout=read(of,640,480)
 assert read(full,tw,th)==orig
 assert all(fullout[i+2]!=0 for i in range(0,len(fullout),4))
 print(f'{tw}x240: full 640x480 coverage, {w*h} centre samples exact in logical atlas, shared VI phase and real exterior; guest unchanged')
