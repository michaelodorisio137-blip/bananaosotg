/* Randomized synthetic guest memory fixture; no retail game bytes. */
#include <auto-scene.h>
#include <stdio.h>
#include <assert.h>
static unsigned rng=1;
static unsigned next(void){rng=1664525*rng+1013904223;return rng;}
static void w16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void w32(uint8_t*p,unsigned n){w16(p,n);w16(p+2,n>>16);}
static void draw_native(struct GBA*g,ASC c){
 uint8_t *v=(uint8_t*)g->video.vram;const uint8_t*e=(uint8_t*)g->memory.wram;
 memset(v,0,0x18000);memcpy(v,e+c.gfx,32*(c.max+1));g->memory.io[0]=0x100;g->memory.io[4]=0x1f01;g->memory.io[8]=c.x&255;g->memory.io[9]=c.y&255;
 for(int y=0;y<160;y+=y?8:8-(c.y&7))for(int x=0;x<240;x+=x?8:8-(c.x&7)){
  unsigned t,a;assert(asTile(e,c,c.x+x,c.y+y,&t,&a));unsigned p=((c.y+y)&255)/8*32+((c.x+x)&255)/8;w16(v+0xf800+2*p,t|(a<<8));
 }
}
static void set_obj(struct GBA*g,unsigned slot,unsigned x){uint8_t*a=(uint8_t*)&g->video.oam;for(unsigned j=0;j<128;j++)w16(a+j*8,0x200);w16(a+slot*8,20);w16(a+slot*8+2,x);w16(a+slot*8+4,3);}
static void test(unsigned trial,unsigned span){
 struct GBA g={0};g.memory.iwram=calloc(1,0x8000);g.memory.wram=calloc(1,0x40000);g.video.vram=calloc(1,0x18000);assert(g.memory.iwram&&g.memory.wram&&g.video.vram);
 uint8_t*i=(uint8_t*)g.memory.iwram,*e=(uint8_t*)g.memory.wram;
 ASC c={.map=0x2400+trial*0x130,.tab=0x8600+trial*0x260,.gfx=0x12000+trial*0x820,.w=40,.h=30,.n=64,.max=127,.x=120,.y=60,.span=span};
 w16(e+c.map,c.w);w16(e+c.map+2,c.h);for(unsigned j=0;j<c.w*c.h;j++)w16(e+c.map+4+2*j,(next()>>16)%64);
 w16(e+c.tab,c.n);for(unsigned j=0;j<span*span*c.n;j++){w16(e+c.tab+2+2*j,(next()>>16)%128);e[c.tab+2+2*span*span*c.n+j]=((next()>>16)&63)<<2;}
 for(unsigned j=0;j<32*128;j++)e[c.gfx+j]=(unsigned char)(next()>>24);
 for(unsigned j=0;j<32;j++)i[0x1F00+j]=(unsigned char)(next()>>24);
 unsigned cluster=0x310+trial*0x30;w32(i+cluster,0x02000000+c.map);w32(i+cluster+8,0x02000000+c.tab);w32(i+cluster+20,0x02000000+c.gfx);
 draw_native(&g,c);set_obj(&g,4,238);azAutoSceneInit(&g);azAutoSceneEnable(true);
 unsigned x,y,sc,ch;ASC found={0};assert(asGeometry(&g,&x,&y,&sc,&ch));assert(asDiscover(&g,x,y,sc,ch,&found));assert(asSame(c,found)&&found.x==c.x&&found.y==c.y);
 assert(!azAutoScenePrepare());assert(!azAutoScenePrepare());assert(!azAutoScenePrepare());assert(asConfirm==3&&!asMoved);
 c.x-=8;draw_native(&g,c);set_obj(&g,9,246);assert(azAutoScenePrepare());assert(asCandidate.x==c.x&&asCandidate.y==c.y);assert(azAutoSceneSideObj(9,20,246,3));assert(!azAutoSceneSideObj(4,20,246,3));assert(!azAutoSceneSideObj(9,20,240,3));
 const uint8_t *pic=azAutoSceneImage();assert(pic);for(int yy=-40;yy<200;yy++)for(int xx=-40;xx<280;xx++)assert(pic[(yy+40)*320+xx+40]==azAutoSceneIndex(xx,yy));
 ((uint8_t*)g.video.vram)[0xf800+2*((c.y&255)/8*32+(c.x&255)/8)]^=1;assert(!azAutoScenePrepare()&&!azAutoSceneActive());
 azAutoSceneEnable(false);assert(!azAutoScenePrepare());free(g.memory.iwram);free(g.memory.wram);free(g.video.vram);azAutoSceneInit(NULL);
 printf("PASS %ux%u metatile fixture, motion lock, OAM slot migration, invalidation and opt-out\n",span*8,span*8);
}
int main(void){test(0,2);test(1,3);test(2,4);return 0;}
