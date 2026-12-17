/* Michael64 bottom-panel skin. Nintendo-published N64 and Banjo-Kazooie art.
 * Include after the existing 640x480 rect() and label() primitives.
 * All draws happen only on a menu update, not on the gameplay frame path. */
#ifndef MICHAEL64_N64_GUI_INC
#define MICHAEL64_N64_GUI_INC
#include <stddef.h>
#include <stdint.h>

static void gui_text(unsigned x,unsigned y,const char *text,unsigned scale,uint32_t color,unsigned limit)
{
    char fitted[79];
    unsigned n=0;
    if(!text)return;
    if(limit>sizeof fitted-1)limit=sizeof fitted-1;
    for(; n<limit && text[n]; ++n) {
        unsigned char ch=(unsigned char)text[n];
        fitted[n]=(char)((ch>='a' && ch<='z') ? ch-('a'-'A') : ch);
    }
    if(n==limit && n>=4 && text[n]) {
        fitted[n-3]='.';fitted[n-2]='.';fitted[n-1]='.';
    }
    fitted[n]='\0';
    label(x,y,fitted,scale,color);
}

/* The two actual period-authored images are native RGB pixel spans.
 * Animation only moves the original Banjo/Kazooie raster, at integer pixels. */
#include "n64-official-art.inc"
static unsigned gui_tick;
static inline void gui_set_tick(unsigned tick) {gui_tick=tick;}
static void gui_art(unsigned x,unsigned y,const struct gui_span *span,size_t n,const uint32_t *colors)
{
    for(size_t i=0;i<n;i++)rect(x+span[i].x,y+span[i].y,span[i].n,1,colors[span[i].index]);
}
static inline void gui_animate_header(void)
{
    /* Short entry, then a slow four-pixel bob on the dedicated artwork stage. */
    const unsigned t=gui_tick%32;
    const unsigned bob=(t<16?t:31-t)/4;
    const unsigned enter=gui_tick<7 ? 7-gui_tick : 0;
    rect(547,7,74,67,0x3b2945);
    rect(621,7,14,67,0x34253b);
    gui_art(550,14+bob+enter,banjo_runs,sizeof banjo_runs/sizeof banjo_runs[0],banjo_colors);
}

/* Provided by the host after preparing the current game's image once. */
static int gui_cover_available(void);
static void gui_cover_blit(void);
static void gui_header(const char *title,const char *subtitle)
{
    if(gui_cover_available())gui_cover_blit();
    else rect(0,0,640,480,0x1d192a);
    /* Layered frame and chapter strip evoke a colorful adventure-game menu.
     * The imagery in the frame is sourced, rather than an imitation. */
    rect(0,0,640,84,0x3b2945);
    rect(0,0,640,3,0x886140);
    rect(0,77,640,7,0x2b1a31);
    rect(14,8,367,65,0x21152b);
    rect(15,8,366,1,0x9f7450);
    rect(381,10,2,64,0x62464d);
    gui_art(22,13,wordmark_runs,sizeof wordmark_runs/sizeof wordmark_runs[0],wordmark_colors);
    gui_text(393,18,title,2,0xffe2a0,9);
    gui_text(393,48,subtitle,1,0xf0d6bf,18);
    gui_animate_header();
    rect(0,84,640,2,0xc0814b);
}

static void gui_row(unsigned y,const char *primary,const char *value,int selected,int editable)
{
    if(y<92 || y>390)return;
    const uint32_t face=selected?0x68475a:0x35283c;
    const uint32_t lip=selected?0xeab96e:0x604453;
    const uint32_t slot=editable?(selected?0x372538:0x22182d):0x241b2d;
    const uint32_t ink=selected?0xffffff:0xf1e6df;
    const uint32_t value_ink=editable?(selected?0xffdc79:0xe2bddf):0xd7c3c6;
    rect(15,y+3,610,32,0x130f1b); /* inset cartridge shadow */
    rect(17,y,606,34,face);rect(17,y,606,2,lip);rect(17,y+31,606,3,0x201724);
    if(selected){
        rect(17,y+2,4,29,0xffd05b);
        /* Analog directional marker only on the focused row. */
        rect(28,y+11,3,12,0xffd05b);rect(31,y+13,3,8,0xffd05b);rect(34,y+15,3,4,0xffd05b);
    } else {
        rect(28,y+14,6,6,editable?0xa47ec0:0x8e7487);
    }
    gui_text(44,y+9,primary,2,ink,value && value[0]?23:35);
    if(value && value[0]){
        rect(413,y+4,199,25,slot);
        rect(413,y+4,199,1,selected?0xd8a467:0x604453);
        size_t n=0; while(n<12 && value[n])n++;
        gui_text(424,y+(n<12?9:13),value,n<12?2:1,value_ink,n<12?11:23);
    }
}

static void gui_footer(const char *a,const char *b)
{
    /* Controller-gray foot with small colored face-button pips. */
    rect(0,424,640,56,0x3d2a43);
    rect(0,424,640,2,0xb37b55);
    const uint32_t button[2]={0x557dec,0x54ad66};
    for(unsigned i=0;i<2;i++){
        const unsigned y=436+i*19;
        rect(22,y+1,10,10,button[i]);rect(21,y+3,12,6,button[i]);
        rect(24,y+2,5,2,0xe5ebfa);
    }
    gui_text(42,437,a,1,0xf7f7fa,70);
    gui_text(42,456,b,1,0xc9d1e0,70);
}
#endif
