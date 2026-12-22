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
        auto* p=&now.bmp.px[i];if(p[3]==255)colors.insert((p[0]<<16)|(p[1]<<8)|p[2]);
        outline|=p[0]==11&&p[1]==16&&p[2]==32&&p[3]>0;
        shadow|=p[0]==5&&p[1]==6&&p[2]==13&&p[3]>0;
    }
    assert(colors.size()>8&&outline&&shadow);
    auto one=rnds::layoutLine(U"A",st);
    auto compact=mikeos_menu_text::render(one,st,1,font->ascent(st.size));
    const int room=(int)std::floor(one.width),px=std::min(2,room/5);
    assert(px>=1);
    const int x=compact.padX+(room-5*px)/2,y=compact.padY+(int)std::lround(font->ascent(st.size))-7*px;
    auto alpha=[&](int xx,int yy){return compact.bmp.px[((size_t)yy*compact.bmp.w+xx)*4+3];};
    assert(alpha(x+px,y)==255&&alpha(x+3*px,y)==255&&alpha(x,y)<255);
    assert(alpha(x,y+3*px)==255&&alpha(x+4*px,y+3*px)==255);
    auto again=mikeos_menu_text::render(l,st,1,font->ascent(st.size));
    assert(again.bmp.px==now.bmp.px);
    auto symbols=rnds::layoutLine(U"Wi-Fi @ 50%",st);
    auto plain=rnds::renderLine(symbols,st,1,font->ascent(st.size));
    auto withSymbols=mikeos_menu_text::render(symbols,st,1,font->ascent(st.size));
    assert(!withSymbols.bmp.empty()&&withSymbols.bmp.w==plain.bmp.w&&withSymbols.bmp.h==plain.bmp.h);
    const auto a=mikeos_menu_text::tint(rnds::Color(0.1f,0.5f,0.7f,.4f));assert(a.a==.4f&&a.r>=.84f);
    puts("PASS: cached static rainbow, shadow/outline, unchanged layout, symbol fallback and alpha");
}
