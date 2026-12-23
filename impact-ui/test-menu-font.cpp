#include "global-menu-text.h"
#include <cassert>
#include <cstdio>
int main(int argc,char**argv) {
 assert(argc==2);auto f=rnds::Font::load(argv[1]);assert(f);
 rnds::TextStyle st;st.font=f;st.size=22;
 auto line=rnds::layoutLine(U"MichaelAdvance 123",st);
 auto base=rnds::renderLine(line,st,1,f->ascent(st.size));
 auto glyph=mikeos_menu_text::render(line,st,1,f->ascent(st.size));
 assert(!glyph.bmp.empty()&&base.bmp.alpha&&!glyph.bmp.alpha&&glyph.bmp.rainbow);
 assert(base.bmp.w==glyph.bmp.w&&base.bmp.h==glyph.bmp.h&&base.padX==glyph.padX&&base.padY==glyph.padY);
 unsigned fill=0,outline=0,partial=0;
 for(size_t i=0;i<base.bmp.px.size();++i){auto*p=&glyph.bmp.px[i*4];
   if(p[0]||p[1]||p[2]){assert(p[0]==p[2]&&p[1]==0&&p[3]==255);fill++;}
   else if(p[3]==255)outline++;
   else if(p[3])partial++;
 }
 assert(fill>30&&outline>30&&partial>0);
 assert(glyph.bmp.px==mikeos_menu_text::render(line,st,1,f->ascent(st.size)).bmp.px);
 puts("PASS: immutable glyph coverage, opaque black stroke, partial shadow, unchanged font layout");
}
