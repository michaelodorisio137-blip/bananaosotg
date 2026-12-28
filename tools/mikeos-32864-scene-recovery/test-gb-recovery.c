#include <assert.h>
#include <stdio.h>
#include "Core/gb.h"
#include "exterior.h"
#include "auto-scene-runtime.h"
unsigned azgb_hide_flags;
void azgb_invalidate_observation(void){}
void azgb_capture_line(GB_gameboy_t*g,unsigned y){(void)g;(void)y;}
bool azgb_camera_tile(GB_gameboy_t*g,uint16_t a,uint8_t*p){(void)g;(void)a;(void)p;return false;}
static uint32_t rng=12345;
static unsigned rnd(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static uint8_t ram[32768],sram[32768],rom[65536],vram[16384];
static uint32_t tag[32768],stamp[32768],zero[32768];
static struct adtrack tr[AD_MAX];
static void render(unsigned base,unsigned map,unsigned stride,unsigned w,unsigned h,int sx,int sy,bool cgb){
 memset(vram,0,sizeof vram);
 for(int j=0;j<32;j++)for(int i=0;i<32;i++){
   int x=i+((sx/8-i+32)&~31),y=j+((sy/8-j+32)&~31);
   if(x>=sx/8+32)x-=32;if(y>=sy/8+32)y-=32;
   if(x<0||y<0||x/2>=w||y/2>=h)continue;
   unsigned id=ram[map+(y/2)*stride+x/2],q=2*(y&1)+(x&1),p=0x1800+j*32+i;
   vram[p]=rom[base+id*(cgb?8:4)+q*(cgb?2:1)+(cgb?1:0)];
   if(cgb)vram[p+8192]=rom[base+id*8+q*2];
 }
}

int main(void){
 unsigned base=3129,map=7017,stride=80,w=64,h=28,fmt=8;
 for(unsigned i=0;i<sizeof rom;i++)rom[i]=rnd();
 for(unsigned i=0;i<256*fmt;i++)rom[base+i]=rnd();
 for(unsigned i=0;i<256*fmt;i+=2)rom[base+i]&=0xef;
 for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){unsigned i=map+y*stride+x;ram[i]=(rnd()%16)*17;tag[i]=2345;stamp[i]=9;}
 struct admem m[3]={{ram,sizeof ram},{sram,sizeof sram},{rom,sizeof rom}};
 struct adtags t[2]={{tag,stamp,32768},{zero,zero,32768}};
 unsigned n=0;int sx=80,sy=64;render(base,map,stride,w,h,sx,sy,true);
 assert(ad_discover_all(tr,&n,m,t,vram,0x91,sx,sy,true));assert(n&&n<=8);
 for(int frame=1;frame<=3;frame++){
  int x=sx+frame*16;render(base,map,stride,w,h,x,sy,true);
  unsigned keep=0;for(unsigned k=0;k<n;k++){struct adgrid gr;ad_grid(&gr,vram,0x91,x,sy,8,tr[k].h.px,tr[k].h.py);if(ad_track_frame(&tr[k],&gr,m,true,frame*16,0))tr[keep++]=tr[k];}n=keep;assert(n);
 }
 static GB_gameboy_t g;
 g.ram=ram;g.ram_size=sizeof ram;g.mbc_ram=sram;g.mbc_ram_size=sizeof sram;g.vram=vram;g.vram_size=sizeof vram;g.rom=rom;g.rom_size=sizeof rom;g.cgb_mode=true;
 g.io_registers[GB_IO_SCX]=128;g.io_registers[GB_IO_SCY]=64;g.io_registers[GB_IO_LCDC]=0x91;
 ad_enabled=true;ad_nlive=n;memcpy(ad_live,tr,n*sizeof *tr);memcpy(ad_tags_mem[0],tag,sizeof tag);memcpy(ad_times_mem[0],stamp,sizeof stamp);
 ad_have_scroll=true;ad_ax=48;ad_ay=0;ad_lastx=128;ad_lasty=64;
 ad_prepare(&g);assert(ad_cache.ready);struct adcache prior=ad_cache;
 memset(vram,0,sizeof vram);ad_prepare(&g);assert(!ad_cache.ready&&ad_nlive==n&&ad_misses==1&&!ad_pending);
 render(base,map,stride,w,h,128,64,true);ad_prepare(&g);assert(ad_cache.ready&&!ad_misses&&!ad_pending);assert(!memcmp(prior.q,ad_cache.q,sizeof prior.q));
 memset(vram,0,sizeof vram);for(unsigned i=0;i<8;i++){ad_prepare(&g);assert(!ad_cache.ready);}assert(!ad_nlive&&!ad_pending);
 static uint8_t chunk[200000],needle[]={7,4,8,2,1};
 memcpy(chunk+65534,needle,5);memcpy(chunk+131071,needle,5);memcpy(chunk+199995,needle,5);int hits[4];
 assert(ad_find((struct admem){chunk,sizeof chunk},needle,5,hits,4)==3);assert(hits[0]==65534&&hits[1]==131071&&hits[2]==199995);
 assert(!ad_find((struct admem){chunk,sizeof chunk},needle,5,hits,2));
 puts("PASS transient loss restores exact scene cache; permanent loss fails closed; chunked search preserves boundary matches");
 return 0;
}
