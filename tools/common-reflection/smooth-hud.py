#!/usr/bin/env python3
"""Apply after banana-ui-owner.py and global-menu-style.py."""
from pathlib import Path
import shutil,sys
root=Path(sys.argv[1]);here=Path(__file__).resolve().parent
shutil.copyfile(here/'hud-compose.h',root/'hud-compose.h')
def edit(path,pairs):
    p=root/path;s=p.read_text()
    for old,new in pairs:
        if s.count(old)!=1:raise RuntimeError(f'{path}: expected exactly one {old!r}')
        s=s.replace(old,new,1)
    p.write_text(s)
edit('reflection-owner.h',[('bool dirty,const uint32_t* pixels);','bool dirty,const uint32_t* pixels,const uint32_t* text);')])
edit('native-session.c',[
    ('#include <stdlib.h>','#include <stdlib.h>\n#include "hud-compose.h"'),
    ('bool busy,bool dirty,const uint32_t* pixels){','bool busy,bool dirty,const uint32_t* pixels,const uint32_t* text){'),
    ('s->hud_staging[rf_hud_scanout_index(i)]=rf_hud_rgba(v,s->hud_rainbow[i%s->w]);','uint32_t base=rf_hud_rgba(v,s->hud_rainbow[i%s->w]);\n            s->hud_staging[rf_hud_scanout_index(i)]=text?rf_hud_over(base,text[i]):base;')
])
edit('settings.h',[
    ('bool mirrorHudStyle = false; // true only within the isolated HUD draw','''bool mirrorHudStyle = false; // true only within the isolated HUD draw
        unsigned mirrorTextW=0,mirrorTextH=0;
        std::vector<uint32_t> mirrorText;
        void mirrorHudReset(unsigned w,unsigned h){
            mirrorTextW=w;mirrorTextH=h;
            mirrorText.assign((size_t)w*h,0);
        }
        const uint32_t* mirrorHudPixels()const{return mirrorText.empty()?nullptr:mirrorText.data();}'''),
    ('struct Cached { rnds::TexPtr tex;','struct Cached { rnds::Bitmap hudRaw; rnds::TexPtr tex;')
])
p=root/'settings.cpp';s=p.read_text()
a=s.index('        if (mirrorHudStyle && t.find_first_not_of(')
b=s.index('rnds::TextStyle st;',a)
b=s.rfind('\n',a,b)+1
# The original mirror patch preserves a tab-indented st anchor instead.
s=s[:a]+s[b:]
p.write_text('#include "hud-compose.h"\n'+s)
edit('settings.cpp',[
    ('+ (rawText ? "|raw" : "");','+ (rawText ? "|raw" : "") + (mirrorHudStyle ? "|hudrgba" : "");'),
    ('if (!tb.bmp.empty()) cc.tex = be->upload(tb.bmp, true);','if (!tb.bmp.empty()) { if(mirrorHudStyle) cc.hudRaw=tb.bmp; else cc.tex=be->upload(tb.bmp,true); }'),
    ('if (!measureOnly && cc.tex)\n','''if (!measureOnly && mirrorHudStyle && !cc.hudRaw.empty() && !cc.hudRaw.alpha) {
            const int left=(int)std::floor(X(x))-cc.ox, top0=(int)std::floor(X(top))-cc.oy;
            for(int yy=0;yy<cc.hudRaw.h;++yy)for(int xx=0;xx<cc.hudRaw.w;++xx){
                int sx=left+xx,sy=top0+yy;
                if(sx<0||sy<0||sx>=(int)mirrorTextW||sy>=(int)mirrorTextH)continue;
                const uint8_t* rgba=&cc.hudRaw.px[((size_t)yy*cc.hudRaw.w+xx)*4];
                uint32_t src=(uint32_t)rgba[0]|((uint32_t)rgba[1]<<8)|((uint32_t)rgba[2]<<16)|((uint32_t)rgba[3]<<24);
                auto& dst=mirrorText[(size_t)sy*mirrorTextW+sx];dst=rf_hud_over(dst,src);
            }
        } else if (!measureOnly && cc.tex)
'''),
    ('if(kind=="screen")fill(xx,yy,ww,hh,banana_mirror_hud::transparent);','''// A later opaque panel hides earlier text in the same rectangle.
            for(int row=std::max(0,yy);row<std::min((int)mirrorTextH,yy+hh);++row)
                for(int col=std::max(0,xx);col<std::min((int)mirrorTextW,xx+ww);++col)
                    mirrorText[(size_t)row*mirrorTextW+col]=0;
            if(kind=="screen")fill(xx,yy,ww,hh,banana_mirror_hud::transparent);''')
])
edit('main.cpp',[
    ('if (changed) { settingsView.mirrorHudStyle=true; settingsView.gameRender(); settingsView.mirrorHudStyle=false; }','if (changed) { settingsView.mirrorHudReset(disp.width(),disp.height()); settingsView.mirrorHudStyle=true; settingsView.gameRender(); settingsView.mirrorHudStyle=false; }'),
    ('changed,be.pixels(panelScreen));','changed,be.pixels(panelScreen),settingsView.mirrorHudPixels());')
])
print('Alpha-aware smooth native HUD text: independent RGBA cache and dirty-only composition')
