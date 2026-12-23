#!/usr/bin/env python3
"""Apply post-raster streaming color. Text is cached as black + magenta coverage,
not as changing pixels. Color is evaluated only at final composition."""
import sys
from pathlib import Path
mode=sys.argv[1]
root=Path(sys.argv[2])
def edit(p,*pairs):
    s=p.read_text()
    for a,b in pairs:
        assert s.count(a)==1,(str(p),a,s.count(a))
        s=s.replace(a,b,1)
    p.write_text(s)
font_path='/usr/share/banana/banana/fonts/Anton-Regular.ttf'
impact='/usr/share/banana/banana/fonts/Impact.ttf'
def choose_c(path): return f'(access("{impact}",R_OK)==0?"{impact}":access("{font_path}",R_OK)==0?"{font_path}":"/usr/share/banana/banana/fonts/Inter-Medium.ttf")'
# GPU mode uses the same monotonic ambient phase, 220 output px per spatial period.
# Mark fill with equal red/blue and G=0; core outline is alpha255 black.
# Only the dedicated overlay is decoded, never game pixels.
glsl=lambda v: f'if({v}.g==0.&&{v}.r=={v}.b&&{v}.r>0.){{float h=gl_FragCoord.x/220.-ambient_phase;vec3 k=clamp(abs(fract(h+vec3(0.,.6666667,.3333333))*6.-3.)-1.,0.,1.);{v}.rgb={v}.r*(.24+.76*k*k*(3.-2.*k));}}'
if mode=='shared-header':
    edit(root,('bmp.alpha=false;bmp.px.assign','bmp.rainbow=true;bmp.alpha=false;bmp.px.assign'),
        ('for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)\n            paint(xx+dx,yy+dy,0,0,0,(uint8_t)(a*245/255));','for(int dy=-2;dy<=2;++dy)for(int dx=-2;dx<=2;++dx)\n            paint(xx+dx,yy+dy,0,0,0,255);'),
        ('d[0]=(uint8_t)(rgb>>16);d[1]=(uint8_t)(rgb>>8);d[2]=(uint8_t)rgb;d[3]=a;','d[0]=a;d[1]=0;d[2]=a;d[3]=255;'),
        ('const auto rgb=palette[ink[(size_t)yy*bmp.w+xx]%palette.size()];',''),
        ('constexpr std::array<uint32_t,7> palette={0xff3030,0x4055ff,0xffe51e,0x24ee40,0xff851e,0xc036ff,0x10dfff};',''))
elif mode=='shared-ui':
    edit(root/'rnds/RndsRaster.h',('std::vector<uint8_t> px;\n\t\tbool empty() const', 'std::vector<uint8_t> px;\n        bool rainbow = false;\n\t\tbool empty() const'))
    edit(root/'rnds/RndsRaster.cpp',('#include "RndsRaster.h"','#include "RndsRaster.h"\n#include <cstdlib>'),('FILE* f = nullptr;\n        if (path.find("PixelifySans-Regular.ttf") != std::string::npos ||\n            path.find("PixelifySans-Medium.ttf") != std::string::npos)\n            f = fopen("/usr/share/banana/banana/fonts/Inter-Medium.ttf", "rb");\n        if (!f) f = fopen(path.c_str(), "rb");\n\t\tif (!f)\n\t\t\treturn nullptr;\n\t\tstd::shared_ptr<Font> font(new Font());',f'''const bool menuFace=path.find("PixelifySans-")!=std::string::npos||path.find("/Inter-")!=std::string::npos;
        FILE* f = nullptr;
        if(menuFace){{const char* custom=std::getenv("MIKEOS_MENU_FONT");if(custom)f=fopen(custom,"rb");if(!f)f=fopen("{impact}","rb");if(!f)f=fopen("{font_path}","rb");}}
        if(!f)f=fopen(path.c_str(),"rb");\n        if(!f)return nullptr;\n        std::shared_ptr<Font> font(new Font());'''))
    edit(root/'src/soft.h',('bool smooth = false;', 'bool smooth = false;\n        bool rainbow = false;'),
        ('std::vector<Clip> tiles;', 'std::vector<uint32_t> rainbowColors;\n        std::vector<Clip> tiles;'))
    edit(root/'src/soft.cpp',
        ('t->alpha = b.alpha; t->smooth = smooth;', 't->alpha = b.alpha; t->smooth = smooth; t->rainbow=b.rainbow;'),
        ('size_t stable = p;', '''size_t stable = p;
        for(size_t i=0;i<stable;++i)if(items[i].c.op==Cmd::DRAW&&static_cast<SoftTex*>(items[i].c.tex.get())->rainbow){stable=i;break;}'''),
        ('resolve();\n\t\tstd::vector<Item>& old', '''resolve();
        // One palette per physical column, per frame. No glyph reraster or texture re-upload.
        rainbowColors.resize(W);
        const auto millis=std::chrono::duration_cast<std::chrono::milliseconds>(t0.time_since_epoch()).count();
        const float phase=(millis%4000)/4000.f;
        for(int x=0;x<W;++x){uint32_t c=0xff000000u;for(int i=0;i<3;++i){float h=(x+.5f)/220.f-phase+(i==0?0.f:i==1?.6666667f:.3333333f);h-=std::floor(h);float k=std::clamp(std::fabs(h*6.f-3.f)-1.f,0.f,1.f);unsigned q=(unsigned)std::lround(255.f*(.24f+.76f*k*k*(3.f-2.f*k)));c|=q<<(16-i*8);}rainbowColors[x]=c;}
        std::vector<Item>& old'''),
        ('for (uint8_t d : dirty) any |= d;', '''for(const auto& it:items)if(it.c.op==Cmd::DRAW&&static_cast<SoftTex*>(it.c.tex.get())->rainbow)addDirty(it.box);
            for (uint8_t d : dirty) any |= d;'''),
        ('if (plain && kind == SoftTex::SOLID) memcpy(d + (bx0 + a), s + a, (size_t)(e - a) * 4);', '''if(t->rainbow){
                        if(!ta)continue;
                        for(int i=a;i<e;++i){const auto q=s[i];const auto fill=mul255(rainbowColors[bx0+i],(q>>16)&255u)&0x00ffffffu;d[bx0+i]=over((q&0xff000000u)|fill,d[bx0+i]);}
                    } else if (plain && kind == SoftTex::SOLID) memcpy(d + (bx0 + a), s + a, (size_t)(e - a) * 4);'''),
        ('st->w = key.bw; st->h = key.bh; st->alpha = t->alpha;', 'st->w = key.bw; st->h = key.bh; st->alpha = t->alpha; st->rainbow=t->rainbow;'),
        ('uint32_t s = row[colA[i]]; if (!plain) s = tinted(s, tr, tg, tb, ta); d[i] = over(s, d[i]);','uint32_t s = row[colA[i]]; if(t->rainbow)s=(ta?s&0xff000000u:0u)|(mul255(rainbowColors[x0+i],ta?(s>>16)&255u:0u)&0x00ffffffu);else if (!plain) s = tinted(s, tr, tg, tb, ta); d[i] = over(s, d[i]);'),
        ('if (!plain) s = tinted(s, tr, tg, tb, ta);\n\t\t\t\td[i] = over(s, d[i]);','if(t->rainbow)s=(ta?s&0xff000000u:0u)|(mul255(rainbowColors[x0+i],ta?(s>>16)&255u:0u)&0x00ffffffu);else if (!plain) s = tinted(s, tr, tg, tb, ta);\n\t\t\t\td[i] = over(s, d[i]);'))
    # Main launcher only: game HUD is independently dirty-only and rendered by the existing GPU water worker.
    edit(root/'src/main.cpp',('want = dirty || (settingsView.isOpen() ? settingsView.animating() : (ui->animating() || ui->nextWake() == 0));','want = true; // rainbow animation, existing page-flip paced launcher loop'))
elif mode=='shared-water':
    edit(root,('scene=mix(scene,overlay.rgb,overlay.a);',glsl('overlay')+'\n        scene=mix(scene,overlay.rgb,overlay.a);'))
elif mode=='gba-header':
    edit(root,('#include FT_SYNTHESIS_H','#include FT_SYNTHESIS_H\n#include <unistd.h>'),
        ('p?p:"/usr/share/banana/banana/fonts/Inter-Medium.ttf"',f'p?p:{choose_c(root)}'),
        ('FT_GlyphSlot_Embolden(gface->glyph);','/* Impact/Anton are already heavy faces. */'),
        ('gp(xx,y+yy-4,0,a);','gp(xx,y+yy-4,0,a?255:0);'),
        ('gp(xx,y+yy-4,rainbow(ink[yy][xx]),mask[yy][xx]);','if(mask[yy][xx])gp(xx,y+yy-4,mask[yy][xx]*0x010001u,255);'))
elif mode=='gba-water':
    old='c=mix(c,o.rgb,o.a);';data=root.read_text();a=data.index('static const char* water_fast_fs=');b=data.index(';\n',a)+2;part=data[a:b];assert part.count(old)==1;root.write_text(data[:a]+part.replace(old,glsl('o')+old)+data[b:])
elif mode=='gb-header':
    edit(root,('hud_over(d,0,0,0,outline*245/255);','hud_over(d,0,0,0,outline?255:0);'),
        ('unsigned c=hud_rainbow(ink[y*HUD_LABEL_W+x]);hud_over(d,c>>16,c>>8,c,a);','if(a)hud_over(d,a,0,a,255);'))
elif mode=='gb-water':
    edit(root,('#include "hud-font.h"','#include "hud-font.h"\n#include <unistd.h>'),
        ('hud_font_open(&w->font,"/usr/share/banana/banana/fonts/Inter-Medium.ttf")',f'hud_font_open(&w->font,{choose_c(root)})'),
        ('c=mix(c,o.rgb,o.a);',glsl('o')+'c=mix(c,o.rgb,o.a);'))
elif mode=='ds':
    edit(root,
        ('static uint32_t mike_rainbow(unsigned letter) {\n    static const uint32_t rgb[]={0xff3030,0x4055ff,0xffe51e,0x24ee40,0xff851e,0xc036ff,0x10dfff};\n    return rgb[letter%7];\n}', """static float mike_phase;
static uint32_t mike_columns[2048];
static uint32_t mike_color(unsigned x) {
    uint32_t c=0;
    for(int i=0;i<3;i++){float h=(x+.5f)/220.f-mike_phase+(i==0?0.f:i==1?.6666667f:.3333333f);h-=floorf(h);float k=fmaxf(0.f,fminf(1.f,fabsf(h*6.f-3.f)-1.f));c|=((uint32_t)lroundf(255.f*(.24f+.76f*k*k*(3.f-2.f*k))))<<(16-i*8);}
    return c;
}
static void mike_palette(void){for(unsigned x=0;x<2048;++x)mike_columns[x]=mike_color(x);}
static uint32_t mike_rainbow(unsigned x){return mike_columns[x%2048];}"""),
        ('const char *paths[]={"/usr/share/banana/banana/fonts/Inter-Medium.ttf"}; tried=1; ready=font_load(&smooth,paths,1);',f'const char *custom=getenv("MIKEOS_MENU_FONT");const char *paths[]={{custom?custom:"{impact}","{font_path}","/usr/share/banana/banana/fonts/Inter-Medium.ttf"}}; tried=1; ready=font_load(&smooth,paths,3);'),
        ('    unsigned mike_letter=0;',''),
        ('        unsigned mike_ink=mike_letter;\n        if(cp!=\' \')mike_letter++;',''),
        ('blendpx(c,ox+xx+dx,oy+yy+dy,0x000000,a*.96f);','blendpx(c,ox+xx+dx,oy+yy+dy,0x000000,1.f);'),
        ('mike_rainbow(mike_ink)','mike_rainbow((unsigned)(ox+xx))'),
        ('mike_pause_style=1;\n    if (!dirty_bot','mike_pause_style=1;\n    static long long next_rainbow;long long t=now_ms();if(t>=next_rainbow){mike_phase=(t%4000)/4000.f;mike_palette();dirty_top=dirty_bot=1;next_rainbow=t+33;}\n    if (!dirty_bot'))
else:raise ValueError(mode)
