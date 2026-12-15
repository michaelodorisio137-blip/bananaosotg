#pragma once
#include "profile-edge.hpp"
#include <array>
#include <cstdint>

namespace edge {
struct LiveBounds {
    Rect previous{};
    Rect candidate{};
    uint32_t frame=0;
    unsigned streak=0;
    bool seen=false, conflict=false;

    bool observe(Rect bounds,uint32_t swap) {
        // Accept integral bounds without rounding fractional viewport coordinates.
        const auto whole=[](float v) {return v>=0 && v<=320 && v==float(unsigned(v));};
        if (!whole(bounds.left)||!whole(bounds.top)||!whole(bounds.right)||!whole(bounds.bottom)||
            bounds.right-bounds.left<272 || bounds.bottom-bounds.top<176 ||
            bounds.bottom>240 || absf(bounds.left+bounds.right-320)>3 ||
            absf(bounds.top+bounds.bottom-240)>3 ||
            equal(bounds,{0,0,320,240}))
            return false;
        if (!seen || swap!=frame) {
            streak = (seen && swap-frame==1 && !conflict && equal(bounds,candidate)) ? streak+1 : 1;
            if (streak>4) streak=4;
            previous=candidate;
            candidate=bounds;
            frame=swap;
            seen=true;
            conflict=false;
        } else if (!equal(candidate,bounds)) {
            conflict=true;
            streak=0;
        }
        // Wait for three completed consistent presents, then recheck the live
        // bounds on the current draw. Never trust a match from another run.
        return streak>=4 && !conflict && equal(previous,bounds);
    }
};
inline bool liveEnabled() {
    static const bool enabled=[] {
        const auto* s=std::getenv("AZEEZ_N64_LIVE_GEOMETRY");
        return s && s[0]=='1' && !s[1];
    }();
    return enabled;
}
inline bool originWithin(Rect a,unsigned pixelOffset) {
    return a.right>0 && pixelOffset/320<=unsigned(a.top) && pixelOffset%320<=unsigned(a.left);
}
inline void recordScanout(Rect bounds) {
    static const auto* path=std::getenv("AZEEZ_N64_GEOMETRY_TRACE");
    static std::array<Rect,32> recorded{};
    static unsigned used=0;
    if (!path || !*path || used==recorded.size()) return;
    for (unsigned i=0;i<used;++i) if (equal(recorded[i],bounds)) return;
    // An isolated launcher-owned path. At most 32 unique scanouts per process.
    recorded[used++]=bounds;
    if (auto* f=std::fopen(path,"a")) {
        std::fprintf(f,"%u,%u,%u,%u\n",unsigned(bounds.left),unsigned(bounds.top),
                     unsigned(bounds.right),unsigned(bounds.bottom));
        std::fclose(f);
    }
}
}
