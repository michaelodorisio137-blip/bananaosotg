#define MIKEOS_ASYNC_SCENE 1
#include <auto-scene.h>
#include <dkc-world.h>
#include <assert.h>
#include <stdio.h>
static uint32_t rng=0x1234;
static unsigned next(void){return rng=rng*1664525u+1013904223u;}
static void w16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void w32(uint8_t*p,unsigned n){w16(p,n);w16(p+2,n>>16);}
static uint8_t ew[AS_E],iw[AS_I],vr[0x18000],rom[256];
static struct GBA g;
static WSC scene[4];
static void raster(unsigned bg,int x,int y){
 WSC c=scene[bg];c.x=x;c.y=y;scene[bg]=c;
 g.memory.io[4+bg]=(c.sc/0x800)<<8|0xc000;g.memory.io[8+2*bg]=x&511;g.memory.io[9+2*bg]=y&511;
 for(int yy=0;yy<160;yy+=yy?8:8-(y&7))for(int xx=0;xx<240;xx+=xx?8:8-(x&7)){
  unsigned word;assert(wsWord(ew,c,x+xx,y+yy,&word));
  unsigned tx=((x+xx)&511)/8,ty=((y+yy)&511)/8;
  w16(vr+c.sc+((ty/32)*2+tx/32)*0x800+2*((ty&31)*32+(tx&31)),word);
 }
}
static int oracle(WSC c,int x,int y){
 x+=c.x;y+=c.y;if(x<0||y<0||x>=8*(int)c.w||y>=8*(int)c.h)return 0;
 unsigned p=c.offset+4+2*(y/8*c.w+x/8),w=ew[p]|ew[p+1]<<8;
 int px=(x&7)^((w&1024)?7:0),py=(y&7)^((w&2048)?7:0);
 int n=(vr[(w&1023)*32+py*4+px/2]>>(4*(px&1)))&15;
 return n?((w>>12)*16+n):0;
}
int main(void){assert(!SDL_Init(SDL_INIT_TIMER));
 g.memory.wram=(void*)ew;g.memory.iwram=(void*)iw;g.video.vram=(void*)vr;g.memory.rom=(void*)rom;g.memory.romSize=sizeof rom;
 g.memory.io[0]=0xf00;
 for(unsigned j=0;j<32*64;j++)vr[j]=(next()>>24)|0x11;
 for(unsigned bg=0;bg<4;bg++){
  WSC c={.offset=0x1000+0x5000*bg,.w=128,.h=64,.sc=0x8000+bg*0x2000,.ch=0,.sw=512,.sh=512,.bg=bg};
  scene[bg]=c;w16(ew+c.offset,c.w);w16(ew+c.offset+2,c.h);
  for(unsigned i=0;i<c.w*c.h;i++){unsigned z=next()>>16;w16(ew+c.offset+4+i*2,(z&0xfc00)|(1+(z&31)));}
  w32(iw+0x100+bg*4,0x02000000u+c.offset);
 }
 azAutoSceneInit(&g);azAutoSceneEnable(true);azDkcWorldInit(&g);
 unsigned found=0;
 for(unsigned f=0;f<600;f++){
  for(unsigned bg=0;bg<4;bg++)raster(bg,25+2*bg+(f%30),20+bg+(f/2%20));
  if(azDkcWorldPrepare())found++;SDL_Delay(2);
 }
 assert(found>450&&azAutoSceneLayer()==0);
 assert(wsExtraMask==14&&azTitleWorldMask()==14);
 unsigned samples=0;
 for(unsigned bg=1;bg<4;bg++){
  WSC c=scene[bg];
  for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){
   if(x>=0&&x<240&&y>=0&&y<160)assert(azTitleWorldIndex(bg,x,y,c.x,c.y)==-1);
   else {assert(azTitleWorldIndex(bg,x,y,c.x,c.y)==oracle(c,x,y));samples++;}
  }
  assert(azTitleWorldIndex(bg,-4,0,c.x+1,c.y)==-1);
 }
 /* A live tile mismatch invalidates only the affected auxiliary plane. */
 WSC c=scene[2];unsigned tx=(c.x&511)/8,ty=(c.y&511)/8;
 vr[c.sc+((ty/32)*2+tx/32)*0x800+2*((ty&31)*32+(tx&31))]^=1;
 assert(azDkcWorldPrepare());assert((azTitleWorldMask()&4)==0&&(azTitleWorldMask()&10)==10);
 /* The foreground map can be correct yet a remote tile has no live art
  * witness. Refuse even if its index fits VRAM. */
 c=scene[1];int wx=c.x+245,wy=c.y+2;
 w16(ew+c.offset+4+2*(wy/8*c.w+wx/8),0x03ff);
 assert(azDkcWorldPrepare());assert(!(azTitleWorldMask()&2));
 azAutoSceneEnable(false);assert(!azDkcWorldPrepare());assert(!azTitleWorldMask());azAutoSceneInit(NULL);SDL_Quit();
 printf("PASS universal four independent layers, %u oracle-matched exterior pixels, native center, scroll mismatch, unloaded art, live invalidation and opt-out\n",samples);
}
