"""Exercise the exact patched function with a destructive, deterministic clipper."""
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(sys.argv[1])
source = (root / "src/SoftwareRender.cpp").read_text()
body = source[source.index("f32 renderAndDrawTriangles("):]
assert body.strip().endswith("}")
preamble = r"""
#include <algorithm>
#include <cassert>
#include <vector>
#include <cstdint>
#include "AzeezEdge.h"
using u32 = uint32_t;
using u16 = uint16_t;
using f32 = float;
constexpr u32 CLIP_W=16, MODIFY_XY=1, MODIFY_Z=2;
struct SPVertex { float x=0, y=0, z=0, bc0=0, bc1=0; unsigned clip=0, modify=0, HWLight=0; };
struct vertexclip { float x,y,z; };
struct vertexi { int x,y,z; };
struct { struct { float ulx=0,uly=0,lrx=320,lry=240; } scissor; struct { bool depthUpdate=true; } otherMode; } gDP;
struct Config { static constexpr int cdSoftwareRender=2; struct { int copyDepthToRDRAM=2; } frameBufferEmulation; } config;
struct Depth { void* getCurrent() { return this; } } depth;
Depth& depthBufferList() { return depth; }
struct GraphicsDrawer { struct Statistics { int drawnTris=10, culledTris=0, clippedTris=0; }; };
auto currentCombiner() { return 0; }
std::vector<int> depthWrites;
unsigned nativePasses=0, colorPasses=0;
void Rasterize(vertexi* v, int n, int) {for(int i=0;i<n;++i) depthWrites.push_back(v[i].x);}
int calcDzDx(const vertexclip*) {return 0;}
int floatToFixed16(float x) {return static_cast<int>(x*65536);}
bool calcScreenCoordinates(const SPVertex** v, vertexclip* out, unsigned n, bool& cw) {
   cw=true; for(unsigned i=0;i<n;++i) out[i]={v[i]->x,v[i]->y,v[i]->z}; return true;
}
bool calcScreenCoordinates(const SPVertex* v, vertexclip* out, size_t n, bool, bool& cw) {
   cw=true; for(size_t i=0;i<n;++i) out[i]={v[i].x,v[i].y,v[i].z}; return true;
}
void clipInHomogeneousSpace(SPVertex* v,std::vector<SPVertex>& out) {
   if(edge::activeClip.valid)++colorPasses; else ++nativePasses;
   auto limit=edge::activeClip.valid?320.0f:304.0f;
   for(int i=0;i<3;++i) {v[i].x=std::min(v[i].x,limit); out.push_back(v[i]);}
}
namespace graphics { namespace drawmode { enum { TRIANGLES }; } }
namespace graphics { struct Context { struct DrawTriangleParameters {
  int mode=0; bool flatColors=false; int combiner=0; u32 verticesCount=0; SPVertex* vertices=nullptr;
}; }; }
struct Gfx {
   std::vector<float> color;
   void drawTriangles(const graphics::Context::DrawTriangleParameters& p) {
     for(u32 i=0;i<p.verticesCount;++i) color.push_back(p.vertices[i].x);
   }
} gfxContext;
"""
tests = r"""
int main() {
  SPVertex input[6]{};
  input[0].x=260; input[1].x=310; input[1].clip=2; input[2].x=290;
  input[3].x=250; input[4].x=255; input[5].x=245;
  GraphicsDrawer::Statistics stats;
  renderAndDrawTriangles(input,nullptr,6,false,stats);
  const auto expected=depthWrites;
  assert(expected.size()==6 && expected[1]==304*65536);
  assert(gfxContext.color[1]==304);
  depthWrites.clear(); gfxContext.color.clear();
  {
      edge::ScopedClip wider(edge::planes(160,120,152,-100));
      assert(edge::activeClip.valid);
      renderAndDrawTriangles(input,nullptr,6,false,stats);
      assert(edge::activeClip.valid);
      assert(depthWrites==expected && gfxContext.color[1]==310);
  }
  assert(!edge::activeClip.valid);
  {
      SPVertex margin[3]{};
      for(unsigned i=0;i<3;++i) { margin[i].x=306+i; margin[i].clip=2; }
      depthWrites.clear(); gfxContext.color.clear(); nativePasses=colorPasses=0;
      edge::ScopedClip wider(edge::planes(160,120,152,-100));
      renderAndDrawTriangles(margin,nullptr,3,false,stats);
      assert(depthWrites.empty() && nativePasses==0 && "outside-only wrote native depth");
      assert(colorPasses==1 && gfxContext.color.size()==3 && gfxContext.color[0]==306);
  }
  depthWrites.clear(); gfxContext.color.clear();
  gDP.otherMode.depthUpdate=false;
  {
      edge::ScopedClip wider(edge::planes(160,120,152,-100));
      renderAndDrawTriangles(input,nullptr,6,false,stats);
      assert(depthWrites.empty() && gfxContext.color[1]==310);
  }
}
"""
with tempfile.TemporaryDirectory() as work:
    cpp=Path(work)/"test.cpp"
    cpp.write_text(preamble+body+tests)
    exe=Path(work)/"test"
    subprocess.run(["g++","-std=c++17","-Wall","-Wextra","-Werror","-I",str(root/"src"),str(cpp),"-o",str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
print("Native depth preserved; expanded color retained; no-depth mode unchanged.")
