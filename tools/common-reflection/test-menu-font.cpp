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
    for(size_t i=0;i<now.bmp.px.size();i+=4){
        auto* p=&now.bmp.px[i];if(p[3]>100)colors.insert((p[0]<<16)|(p[1]<<8)|p[2]);
        outline|=!p[0]&&!p[1]&&!p[2]&&p[3]>150;
        shadow|=!p[0]&&!p[1]&&!p[2]&&p[3]>20&&p[3]<235;
    }
    assert(colors.size()>8&&outline&&shadow);bool red=false,green=false,blue=false;for(auto c:colors){unsigned r=c>>16,g=(c>>8)&255,b=c&255;red|=r>220&&g<90&&b<90;green|=g>220&&r<90&&b<90;blue|=b>220&&r<90&&g<90;}assert(red&&green&&blue);
    auto again=mikeos_menu_text::render(l,st,1,font->ascent(st.size));
    assert(again.bmp.px==now.bmp.px);
    auto symbols=rnds::layoutLine(U"Wi-Fi @ 50%",st);
    auto plain=rnds::renderLine(symbols,st,1,font->ascent(st.size));
    auto withSymbols=mikeos_menu_text::render(symbols,st,1,font->ascent(st.size));
    assert(!withSymbols.bmp.empty()&&withSymbols.bmp.w==plain.bmp.w&&withSymbols.bmp.h==plain.bmp.h);
    const auto a=mikeos_menu_text::tint(rnds::Color(0.1f,0.5f,0.7f,.4f));assert(a.a==.4f&&a.r>=.84f);
    puts("PASS: cached static rainbow, shadow/outline, unchanged layout, symbol fallback and alpha");
}
