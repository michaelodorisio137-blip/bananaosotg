#define MIKEOS_ASYNC_SCENE 1
#include <auto-scene.h>
#include <assert.h>
#include <stdio.h>
static uint32_t rng=99;
static uint32_t next(void){rng=rng*1664525u+1013904223u;return rng;}
static void w16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void w32(uint8_t*p,unsigned n){w16(p,n);w16(p+2,n>>16);}
static void raster(struct GBA*g,WSC c){
 uint8_t*v=(uint8_t*)g->video.vram,*e=(uint8_t*)g->memory.wram;
 unsigned sx=c.x&(c.sw-1),sy=c.y&(c.sh-1);
 g->memory.io[0]=0x1100;g->memory.io[4]=((c.sc/0x800)<<8)|((c.ch/0x4000)<<2)|(c.sw==512?0x4000:0)|(c.sh==512?0x8000:0);
 g->memory.io[8]=sx;g->memory.io[9]=sy;
 for(int y=0;y<160;y+=y?8:8-(sy&7))for(int x=0;x<240;x+=x?8:8-(sx&7)){
  unsigned word;assert(wsWord(e,c,c.x+x,c.y+y,&word));unsigned tx=((sx+x)&(c.sw-1))/8,ty=((sy+y)&(c.sh-1))/8;
  unsigned block=ty/32*(c.sw/256)+tx/32;w16(v+c.sc+block*0x800+2*((ty&31)*32+(tx&31)),word);
 }
}
static unsigned oracle(const uint8_t*e,const uint8_t*v,WSC c,int x,int y){
 x+=c.x;y+=c.y;if(x<0||y<0||x>=(int)c.w*8||y>=(int)c.h*8)return 0;
 unsigned index=(unsigned)y/8*c.w+(unsigned)x/8,word=e[c.offset+4+index*2]|(unsigned)e[c.offset+5+index*2]<<8;
 unsigned a=x%8,b=y%8;if(word&0x400)a=7-a;if(word&0x800)b=7-b;
 unsigned p=v[c.ch+(word%1024)*32+b*4+a/2];p=a%2?p/16:p%16;
 return p?p+(word/4096)*16:0;
}
static void test(unsigned k){
 struct GBA g={0};g.memory.iwram=calloc(1,AS_I);g.memory.wram=calloc(1,AS_E);g.video.vram=calloc(1,0x18000);assert(g.memory.iwram&&g.memory.wram&&g.video.vram);
 uint8_t*i=(uint8_t*)g.memory.iwram,*e=(uint8_t*)g.memory.wram,*v=(uint8_t*)g.video.vram;
 WSC c={.offset=0x2000+k*0x800,.w=131,.h=53,.sw=k&1?512:256,.sh=k&2?512:256,.sc=0xc000,.ch=0,.x=503,.y=103};
 w16(e+c.offset,c.w);w16(e+c.offset+2,c.h);
 for(unsigned j=0;j<c.w*c.h;j++)w16(e+c.offset+4+2*j,((next()>>16)&0xfcff)|1);
 for(unsigned j=0;j<0x8000;j++)v[j]=(unsigned char)(next()>>24);
 w32(i+0x700+k*20,0x02000000+c.offset);
 raster(&g,c);azAutoSceneInit(&g);assert(!azAutoSceneEnabled()||k);azAutoSceneEnable(true);
 unsigned tries=0;uint64_t maxMain=0,freq=SDL_GetPerformanceFrequency();
 while(wsConfirm<2&&tries++<2000){uint64_t t=SDL_GetPerformanceCounter();assert(!azAutoScenePrepare());uint64_t dt=SDL_GetPerformanceCounter()-t;if(dt>maxMain)maxMain=dt;SDL_Delay(1);}
 assert(wsConfirm>=2);
 c.x+=9;c.y+=3;raster(&g,c);assert(azAutoScenePrepare());assert(wsActive&&wsCandidate.x==c.x&&wsCandidate.y==c.y);
 unsigned count=0;
 const uint8_t *img=azAutoSceneImage();assert(img);
 for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){assert(img[(y+40)*320+x+40]==oracle(e,v,c,x,y));count++;}
 /* Native mismatch and transition must drop provider immediately. */
 unsigned tx=((unsigned)c.x&(c.sw-1))/8,ty=((unsigned)c.y&(c.sh-1))/8,block=ty/32*(c.sw/256)+tx/32;
 v[c.sc+block*0x800+2*((ty&31)*32+(tx&31))]^=1;
 assert(!azAutoScenePrepare());assert(!azAutoSceneActive());
 raster(&g,c);assert(azAutoScenePrepare());assert(wsActive);azAutoSceneEnable(false);assert(!azAutoScenePrepare());assert(!azAutoSceneImage());
 /* Indistinguishable larger maps must be rejected rather than guessed. */
 memcpy(e+0x10000,e+c.offset,4+2*c.w*c.h);w32(i+0x780,0x02010000);azAutoSceneEnable(true);
 for(unsigned j=0;j<180;j++){assert(!azAutoScenePrepare());assert(!wsConfirm);SDL_Delay(1);}
 azAutoSceneInit(NULL);
 printf("max foreground search call %.3f ms; ",1000.0*maxMain/freq);
 free(g.memory.iwram);free(g.memory.wram);free(g.video.vram);azAutoSceneInit(NULL);
 printf("PASS %ux%u hardware ring, %u exact independently decoded pixels, movement, ambiguity and opt-out\n",c.sw,c.sh,count);
}
int main(void){assert(!SDL_Init(SDL_INIT_TIMER));for(unsigned k=0;k<4;k++)test(k);SDL_Quit();return 0;}
