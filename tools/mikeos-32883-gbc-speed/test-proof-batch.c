#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <time.h>
#include "auto-scene-discovery.h"
#include "auto-scene-cache.h"
static bool ad_track_frame_ref(struct adtrack*s,const struct adgrid*g,const struct admem m[3],bool cgb,int accx,int accy){
 int dx=g->x0+accx-s->h.x0,dy=g->y0+accy-s->h.y0;if(dx%16||dy%16)return false;int ox=dx/16,oy=dy/16;
 unsigned hit=ad_fullgrade(s->h,g,m,ox,oy,cgb),total=g->w*g->h;if(total<56||hit*100<total*93)return false;
 if(s->h.total>100000000){s->h.hit/=2;s->h.total/=2;}
 s->h.hit+=hit;s->h.total+=total;if(s->frames<UINT32_MAX)s->frames++;
 for(unsigned y=0;y<g->h;y++)for(unsigned x=0;x<g->w;x++){
  uint8_t q[8],id;const uint8_t*actual=g->q[y*10+x];
  if(ad_match(s->h,m,x+ox,y+oy,cgb,actual,q,&id)){
   ad_mark(s->known,id);int i=ad_seenidx(x+ox,y+oy);if(i>=0)ad_mark(s->seen,i);
   if(cgb&&s->h.attr_base==AD_OBS_ATTR)for(unsigned j=0;j<4;j++){
    unsigned k=4u*id+j;uint8_t value=actual[2*j];
    if(ad_bit(s->attr_conflict,k))continue;
    if(s->attr_count[k]&&s->attr_value[k]!=value){ad_mark(s->attr_conflict,k);continue;}
    s->attr_value[k]=value;
    if(i>=0){if(!s->attr_first_cell[k])s->attr_first_cell[k]=i+1;else if(s->attr_first_cell[k]!=i+1)ad_mark(s->attr_multi,k);}
    if(s->attr_last[k]!=s->frames){s->attr_last[k]=s->frames;if(s->attr_count[k]<3)s->attr_count[k]++;}
   }
  }
 }
 return true;
}
static bool ad_track_checked(struct adtrack*s,const struct adgrid*g,const struct admem m[3],bool cgb,int ax,int ay){
 struct adtrack old=*s;bool want=ad_track_frame_ref(&old,g,m,cgb,ax,ay),got=ad_track_frame(s,g,m,cgb,ax,ay);
 assert(want==got&&!memcmp(&old,s,sizeof old));return got;
}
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
static void run(bool cgb,unsigned base,unsigned map){
 unsigned stride=80,w=64,h=28,fmt=cgb?8:4;
 memset(ram,0,sizeof ram);memset(tag,0,sizeof tag);memset(stamp,0,sizeof stamp);
 for(unsigned i=0;i<sizeof rom;i++)rom[i]=rnd();
 for(unsigned i=0;i<256*fmt;i++)rom[base+i]=rnd();
 if(cgb)for(unsigned i=0;i<256*fmt;i+=2)rom[base+i]&=0xef;
 for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
  unsigned i=map+y*stride+x;ram[i]=(rnd()%16)*17;tag[i]=2345;stamp[i]=9;
 }
 struct admem m[3]={{ram,sizeof ram},{sram,sizeof sram},{rom,sizeof rom}};
 struct adtags t[2]={{tag,stamp,32768},{zero,zero,32768}};
 unsigned n=0;int sx=80,sy=64;render(base,map,stride,w,h,sx,sy,cgb);
 assert(adfind_prepare(m,false));
 assert(ad_discover_all(tr,&n,m,t,vram,0x91,sx,sy,cgb));assert(n&&n<=8);adfind_finish(false);
 if(cgb){struct adgrid g;ad_grid(&g,vram,0x91,sx,sy,fmt,tr[0].h.px,tr[0].h.py);
 struct adtrack a=tr[0],b=tr[0];clock_t t0=clock();for(int i=0;i<20000;i++)assert(ad_track_frame_ref(&a,&g,m,cgb,0,0));double original=(double)(clock()-t0)/CLOCKS_PER_SEC;
 t0=clock();for(int i=0;i<20000;i++)assert(ad_track_frame(&b,&g,m,cgb,0,0));double faster=(double)(clock()-t0)/CLOCKS_PER_SEC;
 assert(!memcmp(&a,&b,sizeof a));printf("BAR original %.5f batched %.5f ratio %.2fx\n",original,faster,original/faster);}

 for(int frame=1;frame<=3;frame++){
  int x=sx+frame*16;render(base,map,stride,w,h,x,sy,cgb);
  unsigned keep=0;for(unsigned k=0;k<n;k++){struct adgrid g;ad_grid(&g,vram,0x91,x,sy,fmt,tr[k].h.px,tr[k].h.py);if(ad_track_checked(&tr[k],&g,m,cgb,frame*16,0))tr[keep++]=tr[k];}n=keep;assert(n);
 }
 struct adcache c;ad_cached(&c,tr,n,m,t,cgb,48,0,128,64,0x91,5);unsigned accepted=0;
 for(int y=-48;y<192;y++)for(int x=-80;x<240;x++){if(x>=0&&x<160&&y>=0&&y<144)continue;uint8_t tile,attr;if(!ad_cached_q(&c,5,128,64,0x91,cgb,x,y,&tile,&attr))continue;
  unsigned xx=(x+128)/8,yy=(y+64)/8,id=ram[map+(yy/2)*stride+xx/2],q=2*(yy&1)+(xx&1);
  assert(tile==rom[base+id*fmt+q*(cgb?2:1)+(cgb?1:0)]);assert(attr==(cgb?rom[base+id*fmt+q*2]:0));accepted++;
 }
 printf("PASS %s randomized relocated room: %u exact exterior pixels, hypotheses %u\n",cgb?"CGB":"DMG",accepted,n);assert(accepted>1000);
 uint8_t a,b;assert(!ad_cached_q(&c,6,128,64,0x91,cgb,-16,0,&a,&b));assert(!ad_cached_q(&c,5,129,64,0x91,cgb,-16,0,&a,&b));assert(ad_write_hits(tr,n,0,map+6*stride+8));
 memset(vram,0,sizeof vram);for(unsigned k=0;k<n;k++){struct adgrid g;ad_grid(&g,vram,0x91,128,64,fmt,tr[k].h.px,tr[k].h.py);assert(!ad_track_checked(&tr[k],&g,m,cgb,48,0));}
}
/* Simulate a DX conversion: a DMG-format map and metatile table remain
 * intact, but the guest assigns CGB tile attributes algorithmically.
 * The reference function is not stored in any discoverable table. */
static uint8_t dx_attr(unsigned id,unsigned q){return ((id*37u+q*59u+17u)^(id>>1))&0xef;}
static void render_dx(unsigned base,unsigned map,unsigned stride,unsigned w,unsigned h,int sx,int sy){
 render(base,map,stride,w,h,sx,sy,false);
 for(int j=0;j<32;j++)for(int i=0;i<32;i++){
   int x=i+((sx/8-i+32)&~31),y=j+((sy/8-j+32)&~31);
   if(x>=sx/8+32)x-=32;if(y>=sy/8+32)y-=32;
   if(x<0||y<0||x/2>=w||y/2>=h)continue;
   unsigned id=ram[map+(y/2)*stride+x/2],q=2*(y&1)+(x&1),p=0x1800+j*32+i;
   vram[p+8192]=dx_attr(id,q);
 }
}
static void run_dx(void){
 unsigned base=4929,map=8137,stride=80,w=64,h=28;
 memset(ram,0,sizeof ram);memset(sram,0,sizeof sram);memset(tag,0,sizeof tag);memset(stamp,0,sizeof stamp);
 for(unsigned i=0;i<sizeof rom;i++)rom[i]=rnd();
 for(unsigned i=0;i<256*4;i++)rom[base+i]=rnd();
 for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
  unsigned i=map+y*stride+x;ram[i]=(rnd()%16)*17;tag[i]=5678;stamp[i]=13;
 }
 struct admem m[3]={{ram,sizeof ram},{sram,sizeof sram},{rom,sizeof rom}};
 struct adtags t[2]={{tag,stamp,32768},{zero,zero,32768}};
 unsigned n=0;int sx=80,sy=64;
 render_dx(base,map,stride,w,h,sx,sy);
 assert(adfind_prepare(m,false));
 assert(ad_discover_all(tr,&n,m,t,vram,0x91,sx,sy,true));assert(n&&n<=8);adfind_finish(false);
 for(unsigned k=0;k<n;k++)assert(tr[k].h.attr_base==AD_OBS_ATTR);
 for(int frame=1;frame<=3;frame++){
  int x=sx+frame*16;render_dx(base,map,stride,w,h,x,sy);
  unsigned keep=0;for(unsigned k=0;k<n;k++){struct adgrid g;ad_grid(&g,vram,0x91,x,sy,8,tr[k].h.px,tr[k].h.py);if(ad_track_checked(&tr[k],&g,m,true,frame*16,0))tr[keep++]=tr[k];}n=keep;assert(n);
 }
 struct adcache c;ad_cached(&c,tr,n,m,t,true,48,0,128,64,0x91,5);unsigned accepted=0;
 for(int y=-48;y<192;y++)for(int x=-80;x<240;x++){
  if(x>=0&&x<160&&y>=0&&y<144)continue;uint8_t tile,attr;if(!ad_cached_q(&c,5,128,64,0x91,true,x,y,&tile,&attr))continue;
  unsigned xx=(x+128)/8,yy=(y+64)/8,id=ram[map+(yy/2)*stride+xx/2],q=2*(yy&1)+(xx&1);
  assert(tile==rom[base+id*4+q]);assert(attr==dx_attr(id,q));accepted++;
 }
 assert(accepted>1000);printf("PASS DX computed attributes: %u exact exterior pixels, %u hypotheses\n",accepted,n);
 /* If the guest assigns a different attribute to even one occurrence,
  * do not silently reuse the formerly inferred palette/flip/bank. */
 unsigned id=ram[map+(64/16)*stride+(128/16)],conflict_q=0,p=0x1800+((64/8)&31)*32+((128/8)&31);
 vram[8192+p]^=1;
 for(unsigned k=0;k<n;k++){struct adgrid g;ad_grid(&g,vram,0x91,128,64,8,tr[k].h.px,tr[k].h.py);assert(ad_track_checked(&tr[k],&g,m,true,48,0));}
 ad_cached(&c,tr,n,m,t,true,48,0,128,64,0x91,5);
 unsigned dropped=0;
 for(int y=-48;y<192;y+=8)for(int x=-80;x<240;x+=8){
  if(x>=0&&x<160&&y>=0&&y<144)continue;
  unsigned xx=(x+128)/8,yy=(y+64)/8,cell=ram[map+(yy/2)*stride+xx/2],q=2*(yy&1)+(xx&1);
  if(cell!=id||q!=conflict_q)continue;
  uint8_t tile,attr;assert(!ad_cached_q(&c,5,128,64,0x91,true,x,y,&tile,&attr));dropped++;
 }
 assert(dropped>0);printf("PASS DX conflict rejection: %u exterior tile samples withheld\n",dropped);
}
static bool stop(void){return true;}
int main(void){run(false,2129,3017);run(true,3129,7017);run_dx();struct admem m[3]={{ram,sizeof ram},{sram,sizeof sram},{rom,sizeof rom}};struct adtags t[2]={{tag,stamp,32768},{zero,zero,32768}};unsigned n=0;assert(!ad_discover_all(tr,&n,m,t,vram,0x91,0,0,false));ad_cancelled=stop;assert(!ad_discover_all(tr,&n,m,t,vram,0x91,0,0,false));puts("PASS unknown scene, cancellation, cache epoch, scroll and write invalidation");}
