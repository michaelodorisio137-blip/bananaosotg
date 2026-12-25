#include "mikeos-nes-auto.h"
#include <assert.h>
#include <stdio.h>
static struct nes_auto_raster history;
static uint8_t p0[1024],p1[1024],p2[1024],p3[1024];
static uint8_t texture(int x,int y) {return (uint8_t)((x*17+(x>>3)*3+y)%63);}
static void pixels(uint8_t*p,int x,int y){for(int i=0;i<256;i++)p[i]=texture((x+i)&511,y);}
int main(void) {
 const uint8_t *hm[4]={p0,p0,p1,p1},*vm[4]={p0,p1,p0,p1},*fm[4]={p0,p1,p2,p3};
 for(int x=0;x<512;x++)for(int dx=-32;dx<288;dx++)if(dx<0||dx>=256){
    int w=(x+dx)&511;
    assert(nes_auto_alias(w,x,0,hm));
    assert(!nes_auto_alias(w,x,0,vm));
    assert(!nes_auto_alias(w,x,0,fm));
 }
 uint8_t row[256],recovered;
 nes_auto_frame(&history);
 for(int y=0;y<240;y++){pixels(row,250,y);nes_auto_store(&history,y,250,y,99,row,NULL);}
 nes_auto_frame(&history);pixels(row,258,30);
 const struct nes_auto_row*old=nes_auto_previous(&history,30,258,30,99,row,NULL);
 assert(old&&nes_auto_recover(old,258,-8,&recovered)&&recovered==texture(250,30));
 assert(nes_auto_recover(old,258,-1,&recovered)&&recovered==texture(257,30));
 assert(!nes_auto_recover(old,258,-9,&recovered));
 assert(!nes_auto_recover(old,258,256,&recovered));
 pixels(row,242,30);old=nes_auto_previous(&history,30,242,30,99,row,NULL);
 assert(old&&nes_auto_recover(old,242,256,&recovered)&&recovered==texture(498,30));
 pixels(row,258,38);assert(nes_auto_previous(&history,30,258,38,99,row,NULL));
 pixels(row,258,30); row[12]^=1;
 assert(!nes_auto_previous(&history,30,258,30,99,row,NULL));
 assert(!nes_auto_previous(&history,30,258,30,100,row,NULL));
 pixels(row,350,30);assert(!nes_auto_previous(&history,30,350,30,99,row,NULL));
 nes_auto_reset(&history);nes_auto_frame(&history);
 assert(!nes_auto_previous(&history,30,258,30,99,row,NULL));
 puts("PASS: 32,768 horizontal/vertical/four-screen mirroring scenarios; exact observed recovery, scroll/scene/palette/reset rejection");
}
