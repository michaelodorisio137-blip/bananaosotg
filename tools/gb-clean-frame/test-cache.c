#include "world-cache.h"
#include <assert.h>
#include <stdio.h>
static struct wc_cache c;
int main(void){uint32_t p=0;
 assert(wc_frame(&c,250,40,0));
 for(int y=0;y<144;y++)for(int x=0;x<160;x++)wc_put(&c,x,y,0xff000000u|(x<<8)|y);
 assert(!wc_get(&c,-1,0,&p));assert(!wc_get(&c,160,0,&p));
 assert(!wc_frame(&c,2,40,0));assert(c.wx==258);assert(wc_get(&c,-8,0,&p)&&p==0xff000000);assert(wc_get(&c,151,143,&p)&&p==(0xff000000u|(159<<8)|143));assert(!wc_get(&c,152,143,&p));
 for(int i=0;i<15;i++)assert(!wc_frame(&c,(c.sx+16)&255,c.sy,0));
 assert(c.wx==498); assert(!wc_get(&c,8,0,&p)); /* old modulo-256 cell not aliased */
 for(int i=0;i<15;i++)assert(!wc_frame(&c,(c.sx-16)&255,c.sy,0));
 assert(wc_get(&c,-8,0,&p)&&p==0xff000000);
 assert(wc_frame(&c,2,40,1));assert(!wc_get(&c,0,0,&p));
 wc_put(&c,0,0,0xff00ff00);assert(wc_frame(&c,70,40,1));assert(!wc_get(&c,0,0,&p));
 wc_put(&c,0,0,123);wc_flush(&c);assert(!wc_get(&c,0,0,&p));
 assert(wc_scene_changed(2,30));assert(!wc_scene_changed(30,2));assert(!wc_scene_changed(0,1));
 puts("PASS: authentic streamed scenery, 8-bit scroll wrap, no VRAM aliasing, map/jump/scene invalidation");}
