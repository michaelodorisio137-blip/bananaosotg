#pragma once
#include <array>
#include <cstdint>
#include <algorithm>
#include <cstring>
namespace azn64 {
constexpr unsigned panel_w=640,panel_h=480;
struct RomId {
    uint32_t crc1=0,crc2=0;
    std::array<char,21> title{};
    std::array<char,5> id{}; // 0x3b..0x3e: media, cartridge, country
    uint8_t revision=0;
    bool valid=false;
};
inline RomId identify(const uint8_t* p,size_t len) {
    RomId r;
    if(!p||len<64)return r;
    unsigned mask;
    if(p[0]==0x80&&p[1]==0x37&&p[2]==0x12&&p[3]==0x40)mask=0;
    else if(p[0]==0x37&&p[1]==0x80&&p[2]==0x40&&p[3]==0x12)mask=1;
    else if(p[0]==0x40&&p[1]==0x12&&p[2]==0x37&&p[3]==0x80)mask=3;
    else return r;
    auto byte=[&](unsigned x){return p[x^mask];};
    auto word=[&](unsigned x){return uint32_t(byte(x))<<24|uint32_t(byte(x+1))<<16|uint32_t(byte(x+2))<<8|byte(x+3);};
    r.crc1=word(0x10);r.crc2=word(0x14);
    for(unsigned i=0;i<20;++i)r.title[i]=char(byte(0x20+i));
    for(unsigned i=0;i<4;++i)r.id[i]=char(byte(0x3b+i));
    r.revision=byte(0x3f);r.valid=true;return r;
}
struct VI {
    uint32_t control,origin,stride,h_start,v_start,x_scale,y_scale,v_sync;
};
enum class Mode { Blank,Progressive,Interlaced,Fractional,Invalid,TooLarge };
struct Geometry {
    Mode mode=Mode::Invalid;
    unsigned w=0,h=0,stride=0;
    bool pal=false;
};
inline Geometry classify(VI v) {
    Geometry g;
    g.pal=(v.v_sync&0x3ff)>550;g.stride=v.stride&0xfff;
    if((v.control&3)<2||!(v.origin&0xffffff)){g.mode=Mode::Blank;return g;}
    const unsigned hs=(v.h_start>>16)&0x3ff,he=v.h_start&0x3ff;
    const unsigned vs=(v.v_start>>16)&0x3ff,ve=v.v_start&0x3ff;
    const unsigned xs=v.x_scale&0xfff,ys=v.y_scale&0xfff;
    if(he<=hs||ve<=vs||!xs||!ys||!g.stride)return g;
    const uint64_t wx=uint64_t(he-hs)*xs,hy=uint64_t(ve-vs)*ys;
    g.w=unsigned(wx/1024);g.h=unsigned(hy/2048);
    if(!g.w||!g.h||g.w>g.stride)return g;
    // Interlaced field geometry is not the complete frame. Do not guess.
    if(v.control&0x40){g.mode=Mode::Interlaced;return g;}
    if(wx%1024||hy%2048){g.mode=Mode::Fractional;return g;}
    if(g.w>panel_w||g.h>panel_h){g.mode=Mode::TooLarge;return g;}
    g.mode=Mode::Progressive;return g;
}
struct Canvas {
    bool valid=false;
    unsigned scale=0,w=0,h=0,left=0,top=0,right=0,bottom=0;
    unsigned output_w=panel_w,output_h=panel_h;
};
inline Canvas plan(unsigned native_w,unsigned native_h) {
    Canvas c;
    if(!native_w||!native_h||native_w>panel_w||native_h>panel_h)return c;
    // Low-res games use a 320x240 logical canvas. Higher modes use 640x480.
    // Never use a fractional native-pixel origin or asymmetric centering.
    for(unsigned k:{2u,1u}) {
        if(native_w>panel_w/k||native_h>panel_h/k)continue;
        unsigned w=panel_w/k,h=panel_h/k;
        if((w-native_w)%2||(h-native_h)%2)continue;
        c.valid=true;c.scale=k;c.w=w;c.h=h;
        c.left=c.right=(w-native_w)/2;c.top=c.bottom=(h-native_h)/2;
        return c;
    }
    return c;
}
inline Canvas plan(const Geometry& g) {return g.mode==Mode::Progressive?plan(g.w,g.h):Canvas{};}
// Canvas is a geometry contract only. A nonzero margin REQUIRES actual expanded
// renderer pixels before a game can be classified as validated. No black-fill,
// edge duplication, unsafe VRAM reads or postprocess stretching qualify.
struct Presentation {
    bool valid=false;
    unsigned renderer_factor=0, output_w=0, output_h=0, panel_scale=0;
};
inline Presentation presentation(Canvas c,unsigned lines){
    if(!c.valid||!(lines==240||lines==480)||(lines==240&&c.scale!=2))return {};
    const unsigned factor=(lines==480&&c.scale==2)?2:1;
    return {true,factor,c.w*factor,c.h*factor,c.scale/factor};
}
inline bool needs_expansion(const Canvas& c) {return c.valid&&(c.left||c.top||c.right||c.bottom);}
}
