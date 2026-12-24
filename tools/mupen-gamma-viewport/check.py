from pathlib import Path
import subprocess,sys,tempfile
root=Path(sys.argv[1])/'GLideN64/src'
drawer=(root/'GraphicsDrawer.cpp').read_text()
fb=(root/'FrameBuffer.cpp').read_text()
padded=drawer[drawer.index('static unsigned matrixPerspectiveFlags()'):drawer.index('namespace edge {\nthread_local bool gateActive')]
gates=fb[fb.index('    const auto c=pBuffer->m_canvas;'):fb.index('\n\tconst bool exactEdge =')].replace('    const auto c=pBuffer->m_canvas;','    const auto c=pBuffer->m_canvas;')
src=r'''
#include <cassert>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include "AzeezEdge.h"
struct Texture { unsigned width=320,height=240; };
struct FrameBuffer {
 unsigned m_width=320,m_height=240,m_originX=0,m_originY=0;
 bool m_cfb=false,m_isDepthBuffer=false,m_isMainBuffer=true,m_canvasDrawn=false;
 float m_scale=1; Texture *m_pTexture, *m_canvasTexture=nullptr;
 edge::Canvas m_canvas={}; unsigned m_canvasSwap=3;
};
struct { bool LLE=false; } RSP;
struct { bool PAL=false,interlaced=false; unsigned width=320; } VI;
struct Config { static constexpr int dcDisable=0;
 struct { int multisampling=0; } video;
 struct { int N64DepthCompare=0,copyDepthToMainDepthBuffer=0,enableOverscan=0; } frameBufferEmulation;
} config;
struct Window { bool adjust=false; unsigned getBuffersSwapCount(){return 4;} bool isAdjustScreen(){return adjust;} } wnd;
Window &dwnd(){return wnd;}
struct { struct { int mode=0; } scissor; } gDP;
constexpr unsigned CHANGED_MATRIX=1;
struct { unsigned changed=0; struct { float projection[4][4] ={},combined[4][4] ={};bool billboard=false; } matrix; struct { float vtrans[2]={160,120}, vscale[2]={136,102}; } viewport; } gSP;
edge::Rect bounds={24,18,296,222};
edge::Rect currentBounds(){return bounds;}
'''
src+=padded
src+=r'''
struct { bool vi_ispal=false; } rdpRes;
struct { int w=640,h=480; int getBufferWidth(){return w;} int getBufferHeight(){return h;} } m_overscan;
struct Processor {
 bool gamma=false;
 int shader=1;
 int* getGammaPresentationShader() {return gamma?&shader:nullptr;}
} postProcessor;
void scan(FrameBuffer* pBuffer, bool expectedPadded, bool expectedNative, FrameBuffer* filtered=nullptr) {
 auto pFilteredBuffer=filtered?filtered:pBuffer; FrameBuffer* pNextBuffer=nullptr;
 auto pBufferTexture=pFilteredBuffer->m_pTexture;
 const unsigned addrOffset=0;
 const int srcY0=0, XoffsetLeft=0,XoffsetRight=0,hOffset=0,vOffset=0;
'''
src+=gates
src+=r'''
 assert(paddedEdge==expectedPadded);
 assert(nativeRaster==expectedNative);
 printf("scan %dx%d output=%dx%d atlas=%d native=%d\n",nativeW,nativeH,m_overscan.w,m_overscan.h,paddedEdge,nativeRaster);
}
int main(){
 setenv("AZEEZ_EXPANDED_VIEWPORT","1",1);
 Texture t; FrameBuffer f; f.m_pTexture=&t;
 gSP.matrix.projection[2][3]=1;
 auto c=paddedCanvas(&f);
 assert(c.valid && c.width==272 && c.height==204 && c.srcX==24 && c.srcY==18 && c.x==24 && c.y==18 && c.scale==2);
 auto planes=edge::canvasPlanes(c,160,120,136,-102);
 assert(planes.valid && planes.left<-1 && planes.right>1 && planes.bottom<-1 && planes.top>1);
 printf("center %d,%d %dx%d exact output %d,%d..%d,%d, planes %.5f %.5f %.5f %.5f\n",c.srcX,c.srcY,c.width,c.height,c.x*2,c.y*2,(c.x+c.width)*2,(c.y+c.height)*2,planes.left,planes.right,planes.bottom,planes.top);
 f.m_canvas=c;f.m_canvasDrawn=true; f.m_canvasTexture=&t;
 scan(&f,true,true);
 // Real Buck Bumble telemetry: scissor 10,16..310,224, native 320x240,
 // 640x480 output, a drawn 300x208 canvas, and distinct filtered buffer.
 bounds={10,16,310,224};gSP.viewport.vtrans[0]=160;gSP.viewport.vtrans[1]=120;
 gSP.viewport.vscale[0]=150;gSP.viewport.vscale[1]=104;
 auto buck=paddedCanvas(&f);assert(buck.valid&&buck.width==300&&buck.height==208);
 f.m_canvas=buck;
 FrameBuffer post;Texture postTex;post.m_pTexture=&postTex;
 postProcessor.gamma=true;
 scan(&f,true,true,&post);
 postTex.width=319;scan(&f,false,false,&post);postTex.width=320;
 post.m_scale=2;scan(&f,false,false,&post);post.m_scale=1;
 postProcessor.gamma=false;scan(&f,false,false,&post);
 f.m_canvas=c;bounds={24,18,296,222};gSP.viewport.vscale[0]=136;gSP.viewport.vscale[1]=102;
 m_overscan.w=320;m_overscan.h=240;scan(&f,false,false);
 m_overscan.w=640;m_overscan.h=480;
 config.frameBufferEmulation.N64DepthCompare=1; assert(!paddedCanvas(&f).valid);
 config.frameBufferEmulation.N64DepthCompare=0;
 VI.PAL=true; assert(!paddedCanvas(&f).valid);VI.PAL=false;
 gSP.matrix.projection[2][3]=0; assert(!paddedCanvas(&f).valid);gSP.matrix.projection[2][3]=1;
 dwnd().adjust=true;assert(!paddedCanvas(&f).valid);dwnd().adjust=false;
 gSP.viewport.vscale[0]=100;assert(!paddedCanvas(&f).valid);gSP.viewport.vscale[0]=136;
 bounds={23,18,296,221};gSP.viewport.vtrans[0]=159.5;gSP.viewport.vtrans[1]=119.5;gSP.viewport.vscale[0]=136.5;gSP.viewport.vscale[1]=101.5;
 gSP.matrix.projection[2][3]=0;gSP.matrix.combined[2][3]=1;gSP.matrix.combined[3][3]=15;
 unsigned gate=0;auto duck=paddedCanvas(&f,&gate);assert(duck.valid && gate==0 && duck.width==273 && duck.height==203 && duck.srcX==23 && duck.srcY==18 && duck.x==23 && duck.y==18);
 auto duckp=edge::canvasPlanes(duck,159.5,119.5,136.5,-101.5);assert(duckp.valid && duckp.left<-1 && duckp.right>1);
 gSP.changed=CHANGED_MATRIX;assert(!paddedCanvas(&f,&gate).valid && gate==8);gSP.changed=0;
 gSP.matrix.billboard=true;assert(!paddedCanvas(&f,&gate).valid && gate==8);gSP.matrix.billboard=false;
 gSP.matrix.combined[2][3]=0;assert(!paddedCanvas(&f,&gate).valid && gate==8);
 gSP.matrix.combined[0][3]=1;assert(paddedCanvas(&f,&gate).valid&&gate==0);
 bounds={0,0,160,240};assert(!paddedCanvas(&f).valid);
 bounds={0,0,320,240};assert(!paddedCanvas(&f).valid);
 gSP.matrix.combined[0][3]=0;gSP.matrix.projection[2][3]=1;gSP.viewport.vscale[0]=136;gSP.viewport.vscale[1]=102;
 puts("PASS exact live 273x203 centered scissor with directly loaded variable-W combined, rejects pending/recombined, affine, billboard and split-screen");
 f.m_canvasDrawn=false;scan(&f,false,true);
 f.m_width=272; f.m_height=204; VI.width=272;t.width=272;t.height=204;
 bounds={0,0,272,204};gSP.viewport.vtrans[0]=136;gSP.viewport.vtrans[1]=102;
 c=paddedCanvas(&f);assert(c.valid&&c.x==24&&c.y==18&&c.srcX==0&&c.srcY==0);
 f.m_canvas=c; f.m_canvasDrawn=true; scan(&f,true,true);
 puts("all source-extracted gate scenarios passed");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'fixture.cpp';p.write_text(src)
 o=p.with_suffix('')
 subprocess.run(['g++','-std=c++17','-I'+str(root),str(p),'-o',str(o)],check=True)
 subprocess.run([str(o)],check=True)
