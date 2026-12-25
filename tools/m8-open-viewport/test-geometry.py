from pathlib import Path
s=Path('frontend/src/main.c').read_text()
a=s.index('static uint32_t kiosk_pixels')
b=s.index('static bool kiosk_draw',a)
frag=s[a:b]
pre='''#include <assert.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include "libretro.h"
static struct { int fmt; } g_core;
#define bf_log(...) ((void)0)
'''
post='''int main(void){
    static uint32_t native[512*240];
    for(unsigned i=0;i<512*240;i++)native[i]=(i*1234567u)&0xffffffu;
    g_core.fmt=RETRO_PIXEL_FORMAT_XRGB8888;kiosk_m8=true;
    assert(kiosk_frame(native,320,240,320*4));
    assert(kiosk_width==320&&kiosk_height==240);
    for(unsigned i=0;i<320*240;i++)assert(kiosk_pixels[i]==native[i]);
    assert(kiosk_frame(native,256,240,256*4));
    for(unsigned y=0;y<240;y++)for(unsigned x=0;x<320;x++)assert(kiosk_pixels[y*320+x]==((x>=32&&x<288)?native[y*256+x-32]:0));
    kiosk_m8=false;kiosk_sdisc=true;
    assert(kiosk_frame(native,512,224,512*4));
    for(unsigned y=0;y<480;y++)for(unsigned x=0;x<640;x++)assert(kiosk_pixels[y*640+x]==((x>=64&&x<576&&y>=16&&y<464)?native[((y-16)/2)*512+x-64]:0));
    assert(kiosk_frame(native,256,224,256*4));
    for(unsigned y=0;y<240;y++)for(unsigned x=0;x<320;x++)assert(kiosk_pixels[y*320+x]==((x>=32&&x<288&&y>=8&&y<232)?native[(y-8)*256+x-32]:0));
    assert(!kiosk_frame(native,320,240,320*4)&&kiosk_bad_frame);
    puts("PASS M8 native 320x240 direct input, original 256 fallback, unchanged Super Disc geometry");
}'''
Path('geometry.c').write_text(pre+frag+post)
