"""Compile the real HLE culling gates and exercise all four directions."""
from pathlib import Path
import subprocess, sys, tempfile
src=Path(sys.argv[1])/"src"
def body(name, begin, end):
    s=(src/name).read_text()
    return s[s.index(begin):s.index(end,s.index(begin))]
preamble=r'''
#include "AzeezEdge.h"
#include <algorithm>
#include <cassert>
using u32 = unsigned;
constexpr u32 MODIFY_XY=1, CLIP_ALL=31, CLIP_W=16, VERTBUFF_SIZE=8;
struct V { float x,y,w; unsigned clip,modify; };
struct GraphicsDrawer {
    struct { V vertices[8]{}; } triangles;
    struct { mutable unsigned clippedTris=0; } m_statistics;
    const V& getVertex(unsigned i) {return triangles.vertices[i];}
    bool isClipped(u32,u32,u32)const;
} d;
struct Window { GraphicsDrawer& getDrawer(){return d;} } win;
Window& dwnd(){return win;}
struct Config { static constexpr int cdSoftwareRender=2; struct { int copyDepthToRDRAM=2; } frameBufferEmulation; } config;
bool eligible=true;
bool profiledCandidate(){return eligible;}
edge::ClipPlanes scenePlanes(){return edge::planes(160,120,151.5f,-99.5f);}
'''
tri=body("GraphicsDrawer.cpp","bool GraphicsDrawer::isClipped","bool GraphicsDrawer::isRejected")
scene=body("GraphicsDrawer.cpp","edge::ClipPlanes azN64SceneClip()","static FrameBuffer* beginEdgeDraw")
lst=body("gSP.cpp","bool gSPCullVertices(","void gSPCullDisplayList(")
test=r'''
int main(){
  const V cases[]={{-1.025f,0,1,1,0},{1.025f,0,1,2,0},{0,-1.1f,1,4,0},{0,1.1f,1,8,0}};
  for (V a:cases){
    for (int i=0;i<3;i++){V v=a; if(a.x) v.y+=(i-1)*0.01f;else v.x+=(i-1)*0.01f;d.triangles.vertices[i]=v;}
    eligible=false;
    assert(d.isClipped(0,1,2) && gSPCullVertices(0,2));
    eligible=true;
    assert(!d.isClipped(0,1,2) && !gSPCullVertices(0,2));
    for (int i=0;i<3;i++)d.triangles.vertices[i].modify=MODIFY_XY;
    assert(d.isClipped(0,1,2) && gSPCullVertices(0,2));
    for (int i=0;i<3;i++){V v=a; v.x*=1.5f;v.y*=1.5f;d.triangles.vertices[i]=v;}
    assert(d.isClipped(0,1,2) && gSPCullVertices(0,2));
  }
}
'''
with tempfile.TemporaryDirectory() as td:
  cpp=Path(td)/"check.cpp"; exe=Path(td)/"check"
  cpp.write_text(preamble+scene+tri+lst+test)
  subprocess.run(["g++","-std=c++17","-Wall","-Wextra","-Werror","-I",src,cpp,"-o",exe],check=True)
  subprocess.run([exe],check=True)
print("Early triangle and display-list culling admits all four margins in native-depth mode.")
