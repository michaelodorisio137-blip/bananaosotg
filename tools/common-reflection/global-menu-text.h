/* SPDX-License-Identifier: GPL-3.0-or-later
 * MikeOS native menu font: cached 5x7 mixed-case raster and static rainbow.
 * No new per-frame work. Layout/ellipsis/wrap remain the established engine.
 * Unicode or very narrow glyphs retain the original readable mask.
 */
#pragma once
#include "mirror-hud.h"
#include "../rnds/RndsRaster.h"
#include <array>
#include <cmath>
#include <utility>

namespace mikeos_menu_text {
inline const unsigned char* bits(char32_t c){
    if(c<128) if(auto b=banana_mirror_hud::bitmap((unsigned char)c))return b;
    static constexpr unsigned char dot[]={0,0,0,0,0,0,4};
    static constexpr unsigned char colon[]={0,4,0,0,4,0,0};
    static constexpr unsigned char dash[]={0,0,0,31,0,0,0};
    static constexpr unsigned char slash[]={1,1,2,4,8,16,16};
    if(c==U'.')return dot;
    if(c==U':')return colon;
    if(c==U'-')return dash;
    if(c==U'/')return slash;
    return nullptr;
}
inline rnds::TextBitmap render(const rnds::TextLine& line,const rnds::TextStyle& st,float scale,float baseline,float fx=0,float fy=0){
    // Same text layout/padding as the current fonts. This runs only on a
    // new cache entry, not each redraw. Keep original glyph mask as fallback
    // where the compact Latin bitmap cannot preserve the existing layout.
    auto tb=rnds::renderLine(line,st,scale,baseline,fx,fy);
    if(tb.bmp.empty()||!tb.bmp.alpha||(size_t)tb.bmp.w*tb.bmp.h>1024u*1024u)return tb;
    auto& bmp=tb.bmp;
    std::vector<uint8_t> mask=std::move(bmp.px);
    // Keep antialiased native glyphs; add one soft pixel of weight at cache miss.
    auto raw=mask;int left=bmp.w,right=-1,top=bmp.h,bottom=-1;
    auto at=[&](int x,int y)->uint8_t{return x>=0&&y>=0&&x<bmp.w&&y<bmp.h?raw[(size_t)y*bmp.w+x]:0;};
    for(int y=0;y<bmp.h;++y)for(int x=0;x<bmp.w;++x){
        unsigned near=std::max({at(x-1,y),at(x+1,y),at(x,y-1),at(x,y+1)});
        auto& v=mask[(size_t)y*bmp.w+x];v=std::max(v,(uint8_t)(near*115/255));
        if(v){left=std::min(left,x);right=std::max(right,x);top=std::min(top,y);bottom=std::max(bottom,y);}
    }
    auto hue=[&](int x,int y){
        float phase=6.f*float(x-left)/std::max(1,right-left+1),f=phase-std::floor(phase);
        const float v=1,p=.035f,q=1-.965f*f,z=.035f+.965f*f;
        std::array<float,3> c{};
        switch((int)phase){case 0:c={v,z,p};break;case 1:c={q,v,p};break;case 2:c={p,v,z};break;case 3:c={p,q,v};break;case 4:c={z,p,v};break;default:c={v,p,q};}
        float hi=.14f*std::max(0.f,1.f-float(y-top)/std::max(1,bottom-top)*2.8f);
        std::array<uint8_t,3> out{};for(unsigned i=0;i<3;++i)out[i]=(uint8_t)std::lround(255.f*(c[i]+(1.f-c[i])*hi));return out;
    };
    bmp.alpha=false;bmp.px.assign((size_t)bmp.w*bmp.h*4,0);
    auto paint=[&](int x,int y,uint8_t r,uint8_t g,uint8_t b,uint8_t a){
        if(x<0||y<0||x>=bmp.w||y>=bmp.h)return;
        auto* d=&bmp.px[((size_t)y*bmp.w+x)*4];
        if(a>=d[3]){d[0]=r;d[1]=g;d[2]=b;d[3]=a;}
    };
    for(int pass=0;pass<3;++pass)for(int yy=0;yy<bmp.h;++yy)for(int xx=0;xx<bmp.w;++xx){
        uint8_t a=mask[(size_t)yy*bmp.w+xx];if(!a)continue;
        if(pass==0)paint(xx+3,yy+3,0,0,0,(uint8_t)(a*205/255));
        else if(pass==1){for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)
            paint(xx+dx,yy+dy,0,0,0,(uint8_t)(a*245/255));}
        else{
            const auto rgb=hue(xx,yy);
            auto* d=&bmp.px[((size_t)yy*bmp.w+xx)*4];
            d[0]=rgb[0];d[1]=rgb[1];d[2]=rgb[2];d[3]=a;
        }
    }
    return tb;
}
// Existing text colors distinguish selected/disabled/status labels; retain
// their alpha and a bounded tint (never make the rainbow unreadably dark).
// Explicit offset-shadow calls stay dark. Non-text icons are untouched.
inline rnds::Color tint(const rnds::Color& c){
    if(c.r<.02f&&c.g<.02f&&c.b<.02f&&c.a<.75f)return c;
    return rnds::Color(.96f+.04f*c.r,.96f+.04f*c.g,.96f+.04f*c.b,c.a);
}
}
