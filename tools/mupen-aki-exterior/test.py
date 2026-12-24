"""Source-anchored renderer gate + real GLES disjoint-margin smoke on 480x240."""
from pathlib import Path
import tempfile, subprocess, sys
root=Path(sys.argv[1]); src=root/'GLideN64/src'
drawer=(src/'GraphicsDrawer.cpp').read_text()
fb_source=(src/'FrameBuffer.cpp').read_text()
gate=drawer[drawer.index('    const bool useExteriorOnly='):drawer.index('    if(edge::gateActive && prototype && canvas.valid && !usePhysical)')]
strips=drawer[drawer.index('const int strips[4][4]='):drawer.index(';',drawer.index('const int strips[4][4]='))+1]
# Exact gate expression, source-backed real measured rectangle.
test=r'''
#include <cassert>
#include <cstdio>
#include <vector>
#include "AzeezEdge.h"
struct FrameBuffer {
 bool m_pDepthBuffer=false, m_physicalActive=false, m_canvasTexture=true;
 edge::Canvas m_canvas;
};
struct Context {static bool BlitFramebuffer;};bool Context::BlitFramebuffer=true;
static bool allowed(edge::Canvas canvas,FrameBuffer* paddedTarget,
 bool prototype=true,int atlas=640,bool usePhysical=false,bool haveExterior=true){
 const std::vector<int> exterior=haveExterior?std::vector<int>{0,1,2}:std::vector<int>{};
'''+gate+r'''
 return useExteriorOnly;
}
int main(){
 auto canvas=edge::canvas(480,240);assert(canvas.valid&&canvas.x==80&&canvas.y==120&&canvas.scale==1);
 FrameBuffer f;f.m_canvas=canvas;
 assert(allowed(canvas,&f));
 f.m_pDepthBuffer=true;assert(!allowed(canvas,&f));f.m_pDepthBuffer=false;
 f.m_physicalActive=true;assert(!allowed(canvas,&f));f.m_physicalActive=false;
 f.m_canvasTexture=false;assert(!allowed(canvas,&f));f.m_canvasTexture=true;
 f.m_canvas=edge::canvas(480,239);assert(!allowed(canvas,&f));f.m_canvas=canvas;
 assert(!allowed(canvas,&f,false));assert(!allowed(canvas,&f,true,0));
 assert(!allowed(canvas,&f,true,640,true));assert(!allowed(canvas,&f,true,640,false,false));
 Context::BlitFramebuffer=false;assert(!allowed(canvas,&f));Context::BlitFramebuffer=true;
 assert(!allowed(edge::Canvas{},&f));
'''+strips+r'''
 for(auto &s:strips) std::printf("%d %d %d %d\n",s[0],s[1],s[2],s[3]);
}
'''
assert drawer.index('if(usePhysical) glBindFramebuffer')<drawer.index('if (usePhysical || useExteriorOnly)')
assert 'if(useExteriorOnly) frameBufferList().setCurrentDrawBuffer();' in drawer
assert 'renderAndDrawTriangles(triangles.vertices.data(),selected[k].data(),selected[k].size(),m_bFlatColors,ignored,true);' in drawer
assert 'if(!m_physicalActive) return;' in fb_source
with tempfile.TemporaryDirectory() as d:
 f=Path(d)/'t.cpp';f.write_text(test);o=Path(d)/'t'
 subprocess.run(['g++','-std=c++11','-I',str(src),str(f),'-o',str(o)],check=True)
 scissor=[list(map(int,l.split())) for l in subprocess.check_output([str(o)],text=True).splitlines()]
assert scissor==[[0,0,640,120],[0,360,640,120],[0,120,80,240],[560,120,80,240]]
# Reuse real GLES fixtures; render source-derived scissor strips, never write
# anything back from private exterior to original guest FBO.
fixture=Path(__file__).resolve().parents[1]/'mupen-adaptive-viewport/disjoint-atlas-raster-test.py'
exec(fixture.read_text().split('for line in subprocess.check_output([sys.argv[1]],text=True).splitlines():')[0])
w,h,storage_h,x,y,tw,th,ax=480,240,480,80,120,640,480,640
native,nt=fb(w,storage_h) # Intentionally NO depth attachment.
atlas,at=fb(ax+tw,th);ad=attach_depth(atlas,ax+tw,th)
# Native pass writes the complete native target using original FBO and origin.
g("UseProgram",None,U)(program)
draw(native,0,0,w,storage_h)
expected=read(native,w,storage_h)
# Exterior-only route cannot read or write native pixels. Draw only the four
# true margin strips, private depth texture, no native atlas/copy.
bind(atlas);g("Disable",None,U)(0x0C11);g("ClearColor",None,F,F,F,F)(0,0,0,1)
g("ClearDepthf",None,F)(1);g("DepthMask",None,U)(1);g("Clear",None,U)(0x4000|0x0100)
g("UseProgram",None,U)(program);g("Enable",None,U)(0x0C11)
g("Viewport",None,I,I,I,I)(ax,0,tw,th);g("Uniform2i",None,I,I,I)(loc,ax+x,y)
for sx,sy,sw,sh in scissor:
 g("Scissor",None,I,I,I,I)(ax+sx,sy,sw,sh);g("DrawArrays",None,U,I,I)(4,0,3)
g("Disable",None,U)(0x0C11)
actual=read(native,w,storage_h)
assert actual==expected
atlas_base=read(atlas,ax+tw,th)
for j in range(th):
 for i in range(ax):
  pix=atlas_base[4*(j*(ax+tw)+i):4*(j*(ax+tw)+i)+4]
  assert pix[:3]==bytes(3)
# No scaling, edge imagery sourced exclusively from outside guest camera.
final,ft=fb(640,480);blit(atlas,final,(ax,0,ax+tw,th),(0,0,640,480));blit(native,final,(0,0,w,h),(x,y,x+w,y+h))
image=read(final,640,480);n=e=0
for j in range(480):
 for i in range(640):
  color=image[4*(j*640+i):4*(j*640+i)+4];assert color[:3]!=bytes(3)
  if x<=i<x+w and y<=j<y+h:
   p=4*((j-y)*w+i-x);assert color==expected[p:p+4];n+=1
  else:e+=1
assert n==115200 and e==192000
print(f'PASS no native depth: all {w*storage_h} storage pixels and all {n} original center pixels exact; {e} rasterized real exterior pixels, 640x480 1x; all disjoint native atlas pixels untouched')
