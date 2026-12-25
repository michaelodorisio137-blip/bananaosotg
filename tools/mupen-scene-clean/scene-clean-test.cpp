#include "AzeezEdge.h"
#include <cassert>
#include <cstdio>
#include <limits>

using namespace edge;

int main() {
    const int cases[][2]={{256,224},{292,216},{303,199},{303,217},{304,230},{320,220},{320,238},{291,215},{640,440},{640,237},{576,400},{448,216}};
    unsigned count=0;
    for(auto& d:cases) {
        auto c=d[0]==448?viCanvas(d[0],d[1],480,768,1024,false):canvas(d[0],d[1]);
        assert(c.valid);
        c.srcX=3; c.srcY=7;
        Rect source{float(c.srcX),float(c.srcY),float(c.srcX+c.width),float(c.srcY+c.height)};
        Rect broad{0,0,1024,1024};
        assert(blocksFringe(c,source,broad)); ++count;
        assert(blocksFringe(c,broad,source)); ++count;
        auto clipped=source; clipped.right-=1;
        assert(!blocksFringe(c,broad,clipped)); ++count;
        auto top=source;top.bottom=top.top+2;
        assert(blocksFringe(c,top,broad,true)); ++count;
        assert(!blocksFringe(c,top,broad)); ++count;
        auto outside=source;outside.bottom=outside.top;outside.top-=2;
        assert(!blocksFringe(c,outside,broad,true)); ++count;
        auto bottom=source;bottom.top=bottom.bottom-2;
        assert(blocksFringe(c,bottom,broad,true)); ++count;
        auto left=source;left.right=left.left+2;
        assert(blocksFringe(c,left,broad,true)); ++count;
        auto middle=source;middle.top+=1;middle.bottom-=1;
        assert(!blocksFringe(c,middle,broad,true)); ++count;
        auto hud=source;hud.right-=4;hud.bottom=hud.top+4;
        assert(!blocksFringe(c,hud,broad,true)); ++count;
        auto clippedTop=source;clippedTop.top+=1;
        assert(!blocksFringe(c,top,clippedTop,true)); ++count;
        auto broken=source;broken.left=std::numeric_limits<float>::quiet_NaN();
        assert(!blocksFringe(c,broken,broad,true)); ++count;

        ScreenPoint quad[]={{source.left,source.top},{source.right,source.top},{source.left,source.bottom},{source.right,source.bottom}};
        Rect r{};
        assert(exactScreenQuad(quad,4,true,r)&&equal(r,source)); ++count;
        ScreenPoint list[]={quad[0],quad[1],quad[2],quad[1],quad[3],quad[2]};
        assert(exactScreenQuad(list,6,false,r)&&equal(r,source)); ++count;
        ScreenPoint invalid[]={quad[0],quad[1],quad[2],quad[0],quad[3],quad[2]}; // shared vertical edge, not diagonal
        assert(!exactScreenQuad(invalid,6,false,r)); ++count;
        ScreenPoint nonquad[]={quad[0],quad[1],{source.left+1,source.bottom-1},quad[3]};
        assert(!exactScreenQuad(nonquad,4,true,r)); ++count;

        FringeEvidence e;
        // Nothing invented by a mere allocated/cleared atlas.
        assert(!e.fresh(8,8)); ++count;
        e.record(8);
        // Legitimate scene and repeated VI remain visible.
        assert(e.fresh(8,8)&&e.fresh(9,8)&&e.fresh(14,8)&&!e.fresh(15,8)); ++count;
        // Same-frame partial HUD leaves the exterior intact.
        assert(!oldFringeOnWrite(true,8,8)&&!blocksFringe(c,hud,broad)&&e.fresh(8,8)); ++count;
        // Same-frame fade/cover must invalidate, not flash an old fringe.
        if(blocksFringe(c,broad,source)) e.resetGeometry();
        assert(!e.fresh(8,8)); ++count;
        e.record(8);
        if(oldFringeOnWrite(true,9,8)) e.resetGeometry();
        assert(!e.fresh(9,8)); ++count;
        // New genuine geometry resets provenance, with no frame delay.
        e.record(9);assert(e.fresh(9,9)); ++count;
        // Reject same-frame conflicting views; never re-present either scene.
        e.reject(9); e.record(9);
        assert(e.blocked(9)&&!e.fresh(9,9)); ++count;
        e.record(10);
        assert(!e.blocked(10)&&e.fresh(10,10)); ++count;
        // Framebuffer-local: a second buffer cannot inherit this evidence.
        FringeEvidence another; assert(!another.fresh(10,10)); ++count;
    }
    FringeEvidence wrap;wrap.record(0xffffffffu);assert(wrap.fresh(0,0xffffffffu));
    ++count;
    std::printf("PASS %u exact geometry/provenance regression assertions\n",count);
}
