#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "companion-font.h"
static uint32_t p[480][640];
static int cover=0;
static void rect(unsigned x,unsigned y,unsigned w,unsigned h,uint32_t c)
{
    assert(x<=640 && y<=480 && w<=640-x && h<=480-y);
    for(unsigned j=y;j<y+h;j++)
        for(unsigned i=x;i<x+w;i++) p[j][i]=c;
}
static void label(unsigned x,unsigned y,const char *s,unsigned scale,uint32_t c)
{
    for(; *s && x+8*scale<=616; ++s,x+=8*scale) {
        unsigned char ch=(unsigned char)*s;
        if(ch<32||ch>126)ch='?';
        for(unsigned j=0;j<8;j++)
            for(unsigned i=0;i<8;i++)
                if(font8x8_basic[ch][j] & (1u<<i))
                    rect(x+i*scale,y+j*scale,scale,scale,c);
    }
}
static int gui_cover_available(void){return cover;}
static void gui_cover_blit(void){rect(0,0,640,480,0x182831);}
#include "n64-gui.inc"
int main(int argc,char **argv)
{
    gui_header("Michael64","Game Paused");
    static uint32_t old[480][640];
    memcpy(old,p,sizeof old);
    gui_header("Michael64","Game Paused");
    assert(memcmp(old,p,sizeof old)==0);
    /* No decorative character stage; right of the fixed text is plain header. */
    assert(p[32][560]==0x3b2945 && p[60][630]==0x3b2945);
    unsigned branded_pixels=0;
    for(unsigned y=13;y<68;y++)for(unsigned x=22;x<374;x++)
        branded_pixels+=p[y][x]!=0x21152b;
    assert(branded_pixels>1000);
    assert(p[90][2]==0x1d192a);
    cover=1;
    gui_header("Michael64","Game Paused");
    assert(p[90][2]==0x182831 && p[400][400]==0x182831);
    gui_row(100,"Resume Game",NULL,1,1);
    gui_row(138,"Render Resolution","240p",0,1);
    gui_row(176,"Display Style","LCD grid",0,1);
    gui_row(214,"Current Renderer","OpenGL ES",0,0);
    gui_row(252,"Profile","A long native value",0,1);
    gui_row(290,"Quit to Library",NULL,0,1);
    gui_row(390,"Bottom extent test",NULL,0,1);
    gui_footer("D-PAD: MOVE  A: SELECT", "B: BACK  MENU: RESUME");
    assert(p[137][100]==0x182831&&p[420][10]==0x182831);
    assert(p[103][17]==0xffd05b);
    assert(p[425][2]==0xb37b55);
    assert(p[476][2]==0x3d2a43);
    if(argc>1){
        FILE *o=fopen(argv[1],"wb");
        assert(o);fputs("P6\n640 480\n255\n",o);
        for(unsigned y=0;y<480;y++)for(unsigned x=0;x<640;x++)
            for(int shift=16;shift>=0;shift-=8)fputc((p[y][x]>>shift)&255,o);
        fclose(o);
    }
}
