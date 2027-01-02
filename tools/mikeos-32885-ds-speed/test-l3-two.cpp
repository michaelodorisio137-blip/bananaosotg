#include "az-l3-live.h"
#include <cassert>
#include <cstring>
#include <iostream>
int main(){
    using A=AzL3Action;
    AzL3Gesture g;
    assert(g.left(false,false)==A::Ignore);
    // Ordinary tap: no early action, duplicate/repeat suppressed; one cycle on release.
    for(int i=0;i<1000;i++){
        assert(g.left(true,false)==A::Ignore);
        assert(g.left(true,false)==A::Ignore);
        assert(g.left(false,false)==A::Cycle);
        assert(g.left(false,false)==A::Ignore);
    }
    // R3 before L3, L3 before R3, both release orders.
    for(bool first: {false,true}) for(bool release: {false,true}) {
        if(first){g.right(true); assert(g.left(true,false)==A::Ignore);}
        else {assert(g.left(true,false)==A::Ignore);g.right(true);}
        if(release){g.right(false);assert(g.left(false,false)==A::Ignore);}
        else {assert(g.left(false,false)==A::Ignore);g.right(false);}
    }
    // Explicit modifier preserves old mapping even when it is released first.
    assert(g.left(true,true)==A::LegacyDown);
    assert(g.left(true,true)==A::Ignore);
    assert(g.left(false,false)==A::LegacyUp);
    assert(g.left(false,false)==A::Ignore);
    // Opening/closing menu cancels an unfinished press.
    assert(g.left(true,false)==A::Ignore); g.reset();
    assert(g.left(false,false)==A::Ignore);
    int v=0;
    const int expected[]={1,0};
    for(int i=0;i<3000;i++){v=az_texture_next(v);assert(v==expected[i%2]);}
    for(int i=0;i<2;i++)assert(az_texture_index(az_texture_value(i))==i);
    assert(az_texture_mode(2)==0);
    assert(!strcmp(az_texture_label(1),"Bilinear"));
    assert(az_texture_mode(3)==1); assert(az_texture_next(3)==0); assert(!strcmp(az_texture_label(3),"Bilinear"));
    assert(!strcmp(az_texture_label(0),"Nearest"));
    std::cout<<"PASS 1000 held/repeated taps, four diagnostic chord orders, modifier remap, menu reset, 3000 filter cycles\n";
}
