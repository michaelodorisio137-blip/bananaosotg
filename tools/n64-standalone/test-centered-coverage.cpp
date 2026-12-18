#include "AzeezEdge.h"
#include <cassert>
#include <cstdio>
int main(){
    const edge::Rect main[]={{28,35,292,205},{12,42,308,198},{44,18,276,222},
                             {8,20,311,219},{0,8,320,232},{60,46,259,194}};
    for(auto r:main){
        assert(edge::outer(r,r));
        char code[40];
        std::snprintf(code,sizeof code,"%d,%d,%d,%d",int(r.left),int(r.top),int(r.right),int(r.bottom));
        assert(edge::equal(edge::parseProfile(code),r));
        edge::LiveBounds s;
        assert(!s.observe(r,1) && !s.observe(r,2) && !s.observe(r,3) && s.observe(r,4));
        assert(s.observe(r,4));
    }
    const edge::Rect ignore[]={{0,0,160,240},{160,0,320,240},{0,0,320,120},{0,120,320,240},
        {0,0,160,120},{20,20,200,200},{80,60,240,180},{0,0,320,240},{-1,12,320,228}};
    for(auto r:ignore){
        assert(!edge::outer(r,r));
        edge::LiveBounds s;
        for(unsigned f=1;f<8;f++)assert(!s.observe(r,f));
    }
    edge::LiveBounds s;
    for(unsigned f=1;f<8;f++){
        assert(!s.observe(main[0],f));
        assert(!s.observe(main[1],f));
    }
    std::printf("28 35 292 205\n0 0 320 240\n");
}
