#include "profile-edge.hpp"
#include <cassert>
#include <cmath>
#include <initializer_list>

int main(){
    using namespace edge;
    assert(equal(parseProfile("8,20,311,219"),{8,20,311,219}));
    assert(equal(parseProfile("0,8,320,232"),{0,8,320,232}));
    for (const auto invalid : {"", "8,20,311,219\n", "-1,20,311,219",
                               "8,20,311,115", "0,0,320,240", "20,20,320,241"})
        assert(parseProfile(invalid).right==0);
    assert(setenv("AZEEZ_N64_PROFILE_RECT","8,20,311,219",1)==0);
    assert(profileMatches({8,20,311,219}));
    assert(!profileMatches({8,12,311,229}));
    assert(profileOrigin(0) && profileOrigin(20*320+8));
    assert(!profileOrigin(21*320) && !profileOrigin(8*320+9));
    assert(profileMatte({0,0,320,20}));
    assert(profileMatte({0,219,320,240}));
    assert(profileMatte({311,20,320,219}));
    assert(!profileMatte({0,0,320,240}));
    assert(!profileMatte({0,0,320,24}));
    constexpr float cx=159.5f,cy=119.5f,sx=151.5f,sy=-99.5f;
    const auto p=planes(cx,cy,sx,sy);
    assert(p.valid && p.left<-1 && p.right>1 && p.bottom<-1 && p.top>1);
    assert(!activeClip.valid);
    {
        const ScopedClip active(p);
        assert(activeClip.valid);
        auto xy=[&](float x,float y,float w) {
            const float ax=(x-cx)*w/sx, ay=(y-cy)*w/sy;
            for (int edge=1;edge<=4;edge++) if (distance(activeClip,edge,ax,ay,w)<0) return false;
            return true;
        };
        assert(xy(1,1,1.3f) && xy(319,239,2.f));
        assert(!xy(-1,5,1.f) && !xy(321,200,1.f));
        assert(!xy(50,-1,1.f) && !xy(50,241,1.f));
        assert(xy(160,100,0.9f));
        const auto a=distance(p,1,-1.5f,0,1), b=distance(p,1,0,0,2);
        const float t=crossing(a,b);
        assert(t>0 && t<1);
        assert(std::abs(distance(p,1,-1.5f+1.5f*t,0,1+t))<0.00001f);
    }
    assert(!activeClip.valid);
}
