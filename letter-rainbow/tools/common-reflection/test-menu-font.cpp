#include "global-menu-text.h"
#include <cassert>
#include <cstdio>
#include <set>
int main(int argc,char** argv){
    assert(argc==2);
    auto font=rnds::Font::load(argv[1]);assert(font);
    rnds::TextStyle st;st.font=font;st.size=22;
    auto l=rnds::layoutLine(U"MichaelAdvance 123",st);
    auto old=rnds::renderLine(l,st,1,font->ascent(st.size));
    auto now=mikeos_menu_text::render(l,st,1,font->ascent(st.size));
    assert(!now.bmp.empty()&&old.bmp.alpha&&!now.bmp.alpha&&old.bmp.w==now.bmp.w&&old.bmp.h==now.bmp.h);
    assert(old.padX==now.padX&&old.padY==now.padY);
    assert(now.bmp.px.size()==old.bmp.px.size()*4);
    std::set<unsigned> colors;bool outline=false,shadow=false;
    auto raw=[&](int x,int y)->unsigned{return x>=0&&y>=0&&x<old.bmp.w&&y<old.bmp.h?old.bmp.px[(size_t)y*old.bmp.w+x]:0;};
    for(size_t i=0;i<now.bmp.px.size();i+=4){
        auto* p=&now.bmp.px[i];if(p[3]>100)colors.insert((p[0]<<16)|(p[1]<<8)|p[2]);
        int x=(int)((i/4)%now.bmp.w),y=(int)((i/4)/now.bmp.w);unsigned near=0,offset=0;
        for(int dy=-2;dy<=2;++dy)for(int dx=-2;dx<=2;++dx)near=std::max(near,raw(x+dx,y+dy));
        for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)offset=std::max(offset,raw(x-3+dx,y-3+dy));
        bool black=!p[0]&&!p[1]&&!p[2]&&p[3]>20;
        outline|=black&&near>0&&raw(x,y)==0;
        shadow|=black&&near==0&&offset>0;
    }
    assert(colors.size()==8&&outline&&shadow);bool red=false,green=false,blue=false;for(auto c:colors){unsigned r=c>>16,g=(c>>8)&255,b=c&255;red|=r>220&&g<90&&b<90;green|=g>220&&r<90&&b<90;blue|=b>220&&r<90&&g<90;}assert(red&&green&&blue);
    auto letters=rnds::layoutLine(U"IIIIIII",st);std::vector<uint8_t> ink;
    auto base=rnds::renderLine(letters,st,1,font->ascent(st.size),0,0,&ink);
    auto solid=mikeos_menu_text::render(letters,st,1,font->ascent(st.size));unsigned seen=0;
    const unsigned palette[]={0xff3030,0x4055ff,0xffe51e,0x24ee40,0xff851e,0xc036ff,0x10dfff};
    for(size_t i=0;i<ink.size();i++)if(base.bmp.px[i]==255){auto p=&solid.bmp.px[4*i];assert(((p[0]<<16)|(p[1]<<8)|p[2])==palette[ink[i]]);seen|=1u<<ink[i];}assert(seen==127);
    auto again=mikeos_menu_text::render(l,st,1,font->ascent(st.size));
    assert(again.bmp.px==now.bmp.px);
    auto symbols=rnds::layoutLine(U"Wi-Fi @ 50%",st);
    auto plain=rnds::renderLine(symbols,st,1,font->ascent(st.size));
    auto withSymbols=mikeos_menu_text::render(symbols,st,1,font->ascent(st.size));
    assert(!withSymbols.bmp.empty()&&withSymbols.bmp.w==plain.bmp.w&&withSymbols.bmp.h==plain.bmp.h);
    const auto a=mikeos_menu_text::tint(rnds::Color(0.1f,0.5f,0.7f,.4f));assert(a.a==.4f&&a.r>=.84f);
    puts("PASS: cached static rainbow, shadow/outline, unchanged layout, symbol fallback and alpha");
}
