#!/usr/bin/env python3
# Visual-only styling for the existing paused MichaelDS menu.
from pathlib import Path
import sys
p=Path(sys.argv[1])/'bananads/src/menu.c'
s=p.read_text()
def replace(a,b):
 global s
 assert s.count(a)==1,(a[:100],s.count(a))
 s=s.replace(a,b,1)
replace('static int clip_x0 = -1, clip_x1 = -1;', '''static int mike_pause_style;
static uint32_t mike_rainbow(int x, int width) {
    static const uint32_t rgb[]={0xff3030,0xffa500,0xffff20,0x29ff45,0x009aff,0xb030ff,0xff3030};
    unsigned q=(unsigned)(x<0?0:x)*1536u/(unsigned)(width>0?width:1);
    if(q>=1536) q=1535;
    unsigned k=q>>8,f=q&255,z=0;
    for(unsigned sh=0;sh<=16;sh+=8) {
       unsigned a=(rgb[k]>>sh)&255u, b=(rgb[k+1]>>sh)&255u;
       z|=((a*(256-f)+b*f+128)>>8)<<sh;
    }
    return z;
}
static uint32_t mike_plate(uint32_t c) {
    if(c==C_RED || c==C_REDDIM || c==C_REDL) return c;
    if(c==C_BLUE) return 0x267dcc;
    if(c==C_EMPTY0 || c==C_EMPTY1) return 0x162a48;
    return 0x153a72;
}
static int clip_x0 = -1, clip_x1 = -1;''')
replace('    fill(c, x0, y0, x1, y1, bg, 1.0f);\n    int step = S(6)', '''    if(mike_pause_style && bg==C_BG) { bg=0x101e36; dot=0x192e50; }
    fill(c, x0, y0, x1, y1, bg, 1.0f);
    int step = S(6)''')
replace('    rrect(c, x0, y0, x1, y1, rad, border, 1.0f);\n    rrect(c, x0 + bw, y0 + bw, x1 - bw, y1 - bw, fmaxf(rad - bw, 1.0f), inside, 1.0f);','''    if(mike_pause_style) {
        int d=S(3)>0?S(3):1;
        rrect(c,x0+d,y0+d,x1+d,y1+d,rad,0x061022,0.48f);
        rrect(c,x0,y0,x1,y1,rad,0x08152b,0.68f);
        rrect(c,x0+bw,y0+bw,x1-bw,y1-bw,fmaxf(rad-bw,1.0f),mike_plate(inside),0.84f);
        // Leave the original focus/destructive border semantically distinct.
        uint32_t edge=(border==C_REDL||border==C_REDDIM)?border:
            (border==C_LIGHT||border==C_CYAN?0x99d9ff:0x40618b);
        for(int yy=y0;yy<y1;yy++) for(int xx=x0;xx<x1;xx++) {
            float a=rr_cov(xx+.5f,yy+.5f,x0,y0,x1,y1,rad)-
                    rr_cov(xx+.5f,yy+.5f,x0+bw,y0+bw,x1-bw,y1-bw,fmaxf(rad-bw,1.0f));
            if(a>0) blendpx(c,xx,yy,edge,a*.85f);
        }
        return;
    }
    rrect(c, x0, y0, x1, y1, rad, border, 1.0f);
    rrect(c, x0 + bw, y0 + bw, x1 - bw, y1 - bw, fmaxf(rad - bw, 1.0f), inside, 1.0f);''')
replace('    for (int r = 0; r < n; r++) for (int col = 0; rows[r][col]; col++)\n        if (rows[r][col] == \'#\') fill(c, x + col * k, y + r * k, x + (col + 1) * k, y + (r + 1) * k, rgb, 1.0f);','''    if(mike_pause_style) {
        for(int r=0;r<n;r++) for(int col=0;rows[r][col];col++) if(rows[r][col]=='#') {
            int px=x+col*k, py=y+r*k;
            fill(c,px+2,py+2,px+k+2,py+k+2,0x050d20,.65f);
            fill(c,px-1,py-1,px+k+1,py+k+1,0x061126,1.0f);
        }
        if(rgb==C_ONSEL || rgb==C_DARK) rgb=0xc3e9ff;
    }
    for (int r = 0; r < n; r++) for (int col = 0; rows[r][col]; col++)
        if (rows[r][col] == '#') fill(c, x + col * k, y + r * k, x + (col + 1) * k, y + (r + 1) * k, rgb, 1.0f);''')
replace('static font *glyph_font(font *F, int cp, float px, float *sc) {','''static font *glyph_font(font *F, int cp, float px, float *sc) {
    if(mike_pause_style) {
        static font smooth; static int tried, ready;
        if(!tried){ const char *paths[]={"/usr/share/banana/banana/fonts/Inter-Medium.ttf"}; tried=1; ready=font_load(&smooth,paths,1); }
        if(ready) F=&smooth;
        px=fmaxf(9.0f,floorf(px*.87f+.5f));
    }''')
replace('        float sc; font *g = glyph_font(F, cp, px, &sc);\n        int cjk = g == &F_CJK;', '''        float sc; font *g = glyph_font(F, cp, px, &sc);
        int cjk = g == &F_CJK;''')
replace('            int ox = (int)floorf(pen) + x0, oy = base + y0;\n            for (int yy = 0; yy < gh; yy++)', '''            int ox = (int)floorf(pen) + x0, oy = base + y0;
            if(mike_pause_style) {
                for(int yy=0;yy<gh;yy++) for(int xx=0;xx<gw;xx++) if(gb[yy*gw+xx]) {
                    float a=gb[yy*gw+xx]/255.0f;
                    blendpx(c,ox+xx+3,oy+yy+3,0x000000,a*.82f);
                    for(int dy=-1;dy<=1;dy++) for(int dx=-1;dx<=1;dx++)
                        blendpx(c,ox+xx+dx,oy+yy+dy,0x000000,a*.96f);
                }
                for(int yy=0;yy<gh;yy++) for(int xx=0;xx<gw;xx++) if(gb[yy*gw+xx]) {
                    float a=gb[yy*gw+xx]/255.0f;
                    uint32_t rgb=mike_rainbow(ox+xx,c->w),z=0;
                    unsigned hi=(unsigned)(36*fmaxf(0.f,1.f-3.f*yy/(gh?gh:1)));
                    for(unsigned sh=0;sh<=16;sh+=8){unsigned v=(rgb>>sh)&255;z|=(v+(255-v)*hi/255)<<sh;}
                    blendpx(c,ox+xx,oy+yy,z,a);
                }
                pen += adv * sc; prev=cp; pf=g;
                continue;
            }
            for (int yy = 0; yy < gh; yy++)''')
replace('static void redraw(void) {','''static void redraw(void) {
    // Only this paused-menu draw path enables styling. FPS, notifications and gameplay keep original rendering.
    mike_pause_style=1;''')
replace('    if (dirty_bot) { mq_moving = 0; mq_wake_at = 0; draw_bottom(); show(1); dirty_bot = 0; }\n}', '''    if (dirty_bot) { mq_moving = 0; mq_wake_at = 0; draw_bottom(); show(1); dirty_bot = 0; }
    mike_pause_style=0;
}''')
# Existing translation keys retained. Literal non-translation uppercase label only when language inactive.
replace('const char *paused = lang_active() ? "Paused" : "PAUSED";','const char *paused = "Paused";')
p.write_text(s)
