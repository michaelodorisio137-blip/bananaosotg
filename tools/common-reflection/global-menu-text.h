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
    struct Glyph{const unsigned char* bits;int x,y,px,left,right;};
    std::vector<Glyph> glyphs;glyphs.reserve(line.text.size());
    bool compact=true;
    const int y=tb.padY+(int)std::lround(fy+baseline*scale);
    const int ideal=std::max(1,(int)std::floor(st.size*scale*.70f/7.f));
    for(size_t i=0;i<line.text.size();++i){
        if(line.text[i]==U' ')continue;
        const auto* b=bits(line.text[i]);if(!b){compact=false;break;}
        int left=5,right=-1;
        for(int j=0;j<5;++j)for(int r=0;r<7;++r)if(b[r]&(16>>j)){left=std::min(left,j);right=std::max(right,j);}
        if(left>right)continue;
        const float advance=(i+1<line.text.size()?line.x[i+1]:line.width)-line.x[i];
        int room=std::max(1,(int)std::floor(advance*scale));
        // Stay within original CSS advance so grid, overflow, selections and
        // all hit targets continue to match the original text metrics.
        int px=std::min(ideal,room/(right-left+1));
        if(px<1){compact=false;break;}
        const int width=(right-left+1)*px;
        int x=tb.padX+(int)std::lround(fx+line.x[i]*scale)+(room-width)/2;
        glyphs.push_back({b,x,y-7*px,px,left,right});
    }
    if(compact){
        std::fill(mask.begin(),mask.end(),0);
        for(const auto& g:glyphs)for(int ry=0;ry<7;++ry)for(int j=g.left;j<=g.right;++j)if(g.bits[ry]&(16>>j))
            for(int dy=0;dy<g.px;++dy)for(int dx=0;dx<g.px;++dx){
                int xx=g.x+(j-g.left)*g.px+dx,yy=g.y+ry*g.px+dy;
                if(xx>=0&&xx<bmp.w&&yy>=0&&yy<bmp.h)mask[(size_t)yy*bmp.w+xx]=255;
            }
    }
    // Fourier phase from MichaelAdvance's static rainbow is precomputed once.
    // All pixels are then cached in the same existing bounded text caches.
    static const auto hues=[]{
        std::array<std::array<uint8_t,3>,449> colors{};
        for(size_t x=0;x<colors.size();++x)for(unsigned c=0;c<3;++c)
            colors[x][c]=(uint8_t)std::lround(255.f*(.70f+.30f*std::cos((x+.5f)*.014f+c*2.0944f)));
        return colors;
    }();
    bmp.alpha=false;bmp.px.assign((size_t)bmp.w*bmp.h*4,0);
    auto paint=[&](int x,int y,uint8_t r,uint8_t g,uint8_t b,uint8_t a){
        if(x<0||y<0||x>=bmp.w||y>=bmp.h)return;
        auto* d=&bmp.px[((size_t)y*bmp.w+x)*4];
        if(a>=d[3]){d[0]=r;d[1]=g;d[2]=b;d[3]=a;}
    };
    for(int pass=0;pass<3;++pass)for(int yy=0;yy<bmp.h;++yy)for(int xx=0;xx<bmp.w;++xx){
        uint8_t a=mask[(size_t)yy*bmp.w+xx];if(!a)continue;
        if(pass==0)paint(xx+2,yy+3,5,6,13,(uint8_t)(a*160/255));
        else if(pass==1){for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)
            paint(xx+dx,yy+dy,11,16,32,(uint8_t)(a*224/255));}
        else{
            const auto& hue=hues[(unsigned)xx%hues.size()];
            auto* d=&bmp.px[((size_t)yy*bmp.w+xx)*4];
            d[0]=hue[0];d[1]=hue[1];d[2]=hue[2];d[3]=a;
        }
    }
    return tb;
}
// Existing text colors distinguish selected/disabled/status labels; retain
// their alpha and a bounded tint (never make the rainbow unreadably dark).
// Explicit offset-shadow calls stay dark. Non-text icons are untouched.
inline rnds::Color tint(const rnds::Color& c){
    if(c.r<.02f&&c.g<.02f&&c.b<.02f&&c.a<.75f)return c;
    return rnds::Color(.84f+.16f*c.r,.84f+.16f*c.g,.84f+.16f*c.b,c.a);
}
}
