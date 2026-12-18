"""Compile the production sprite target gate; exclude offscreen and split-screen."""
from pathlib import Path
import os, subprocess, sys, tempfile
src=Path(sys.argv[1])/'src'
cpp=(src/'GraphicsDrawer.cpp').read_text()
gate=cpp[cpp.index('static FrameBuffer* spriteEdgeBuffer()'):cpp.index('void GraphicsDrawer::drawScreenSpaceTriangle')]
fn=cpp[cpp.index('void GraphicsDrawer::drawScreenSpaceTriangle'):cpp.index('void GraphicsDrawer::drawDMATriangles')]
assert fn.index('setScissor(0,0') < fn.index('drawTriangles(triParams)') < fn.index('updateScissor(spriteTarget)') < fn.index('renderScreenSpaceTriangles(')
test=r'''
#include "AzeezEdge.h"
#include <cassert>
struct {bool LLE=false;} RSP;
struct {bool PAL=false,interlaced=false;unsigned width=320;} VI;
struct {struct {unsigned mode=0;} scissor;struct {unsigned depthUpdate=0;} otherMode;} gDP;
struct Window {bool adjust=false;bool isAdjustScreen(){return adjust;}unsigned getBuffersSwapCount(){return 1;}} w;
Window& dwnd(){return w;}
struct T {unsigned width=320,height=240;} texture;
struct FrameBuffer {bool m_isMainBuffer=true,m_cfb=false,m_isDepthBuffer=false;T* m_pTexture=&texture;
 unsigned m_originX=0,m_originY=0,m_width=320;float m_scale=1;} f;
struct List {FrameBuffer* getCurrent(){return &f;}} l;
List& frameBufferList(){return l;}
edge::Rect rect{8,20,311,219};
edge::Rect currentBounds(){return rect;}
''' + gate + r'''
int main(){
  assert(spriteEdgeBuffer()==&f);
  f.m_scale=2; texture.width=640;texture.height=480;assert(spriteEdgeBuffer()==&f);
  texture.height=478;assert(!spriteEdgeBuffer());texture.height=480;
  gDP.otherMode.depthUpdate=1;assert(!spriteEdgeBuffer());gDP.otherMode.depthUpdate=0;
  f.m_isMainBuffer=false;assert(!spriteEdgeBuffer());f.m_isMainBuffer=true;
  VI.interlaced=true;assert(!spriteEdgeBuffer());VI.interlaced=false;
  rect={8,20,160,110};assert(!spriteEdgeBuffer());
}
'''
with tempfile.TemporaryDirectory() as td:
  cpp=Path(td)/'fixture.cpp';exe=Path(td)/'fixture'
  cpp.write_text(test)
  subprocess.run(['g++','-std=c++17','-Wall','-Wextra','-Werror','-I',src,cpp,'-o',exe],check=True)
  subprocess.run([exe],env={**os.environ,'AZEEZ_N64_EDGE_PASS':'1','AZEEZ_N64_PROFILE_RECT':'8,20,311,219'},check=True)
print('S2DEX scissor widens only around eligible sprite draws and restores before native rendering.')
