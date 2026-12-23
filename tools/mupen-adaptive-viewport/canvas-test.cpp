#include "AzeezEdge.h"
#include <cassert>
#include <cstdio>
int main(){
  const int modes[][2]={{256,224},{292,216},{303,199},{303,217},{304,230},{320,220},{320,238},{291,215},{640,440},{640,237},{576,400},{641,240}};
  for(auto &m:modes) {
    const auto c=edge::canvas(m[0],m[1]); if(m[0]>640){assert(!c.valid);continue;} assert(c.valid);
    const auto p=edge::canvasPlanes(c,float(m[0])/2,float(m[1])/2,float(m[0])/2,-float(m[1])/2);
    assert(p.valid && p.left<=-1 && p.right>=1 && p.bottom<=-1 && p.top>=1);
    assert(c.x*2+c.width<=c.targetWidth && c.y*2+c.height<=c.targetHeight);
    assert(c.targetWidth-(c.x*2+c.width)<2 && c.targetHeight-(c.y*2+c.height)<2);
    assert(!edge::sameCanvas(c,edge::canvas(c.width-1,c.height)));
    std::printf("%d %d %d %d %d %d %d\n",c.width,c.height,c.x,c.y,c.targetWidth,c.targetHeight,c.scale);
  }
  assert(!edge::canvas(320,240).valid);
  assert(!edge::canvas(576,48).valid && !edge::canvas(640,480).valid);
  assert(!edge::canvas(0,0).valid && !edge::canvas(160,100).valid);
  auto full=edge::canvas(640,440);
  assert(edge::completeFieldStorage(full,true,440,0));
  assert(edge::completeFieldStorage(full,true,440,640));
  assert(!edge::completeFieldStorage(full,true,220,0));
  assert(!edge::completeFieldStorage(full,true,440,641));
  assert(!edge::completeFieldStorage(edge::canvas(640,237),true,237,0));
  assert(!edge::completeFieldStorage(edge::canvas(292,216),true,216,0));
  auto inset=edge::canvas(303,199);
  inset.srcX=8; inset.srcY=20; inset.storageWidth=320;
  assert(edge::sameCanvas(inset,inset));
  assert(!edge::sameCanvas(inset,edge::canvas(303,199)));
  auto planes=edge::canvasPlanes(inset,159.5f,119.5f,151.5f,-99.5f);
  assert(planes.valid);
}
