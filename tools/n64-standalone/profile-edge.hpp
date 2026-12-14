#pragma once
#include "edge-policy.hpp"
#include <cstdio>
#include <cstdlib>

namespace edge {
inline Rect parseProfile(const char* env) {
    int l, t, r, b;
    char extra;
    if (!env || std::sscanf(env, "%d,%d,%d,%d%c", &l,&t,&r,&b,&extra) != 4 ||
        l<0 || t<0 || r>320 || b>240 || r-l<272 || b-t<176 ||
        (l==0 && t==0 && r==320 && b==240))
        return {};
    return {float(l),float(t),float(r),float(b)};
}
inline const Rect& profileRect() {
    static const Rect rect = parseProfile(std::getenv("AZEEZ_N64_PROFILE_RECT"));
    return rect;
}
constexpr bool equal(Rect a, Rect b) {
    return a.left==b.left && a.top==b.top && a.right==b.right && a.bottom==b.bottom;
}
inline bool profileMatches(Rect r) {
    const auto a=profileRect();
    return a.right>0 && equal(a,r);
}
inline bool profileOrigin(unsigned pixelOffset) {
    const auto a=profileRect();
    return a.right>0 && (pixelOffset/320 <= unsigned(a.top)) &&
           (pixelOffset%320 <= unsigned(a.left));
}
inline bool profileMatte(Rect r) {
    const auto a=profileRect();
    if (a.right <= 0 || r.left>=r.right || r.top>=r.bottom)
        return false;
    return (a.top>0 && equal(r,{0,0,320,a.top})) ||
           (a.bottom<240 && equal(r,{0,a.bottom,320,240})) ||
           (a.left>0 && (equal(r,{0,0,a.left,240}) || equal(r,{0,a.top,a.left,a.bottom}))) ||
           (a.right<320 && (equal(r,{a.right,0,320,240}) || equal(r,{a.right,a.top,320,a.bottom})));
}
struct ClipPlanes {
    float left=0, right=0, bottom=0, top=0;
    bool valid=false;
};
// Same mapping used by the GLideN64 shader; only the clipping extent changes.
// X,Y positions, W, depth and texture coordinates of interior vertices are
// unchanged. Signed shader Y scale makes asymmetric margins unambiguous.
constexpr ClipPlanes planes(float tx,float ty,float sx,float sy) {
    if (sx <= 0 || sy >= 0) return {};
    const float lx = -tx/sx, rx = (320-tx)/sx;
    const float by = (240-ty)/sy, uy = -ty/sy;
    return {lx,rx,by,uy,true};
}
constexpr float distance(ClipPlanes p,int side,float x,float y,float w) {
    switch(side) {
        case 1: return x-p.left*w;
        case 2: return p.right*w-x;
        case 3: return y-p.bottom*w;
        case 4: return p.top*w-y;
    }
    return 0;
}
constexpr float crossing(float a,float b) {return a/(a-b);}
inline thread_local ClipPlanes activeClip;
struct ScopedClip {
    ClipPlanes old;
    explicit ScopedClip(ClipPlanes p):old(activeClip) {activeClip=p;}
    ~ScopedClip(){activeClip=old;}
};
}
