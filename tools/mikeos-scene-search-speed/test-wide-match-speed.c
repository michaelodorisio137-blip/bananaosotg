#define main original_wide_fixture_main
#include "test-wide-scene.c"
#undef main
#include <time.h>
static uint64_t ns(void){struct timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;}
int main(void){
 struct GBA g={0};g.memory.iwram=calloc(1,AS_I);g.memory.wram=calloc(1,AS_E);g.video.vram=calloc(1,0x18000);assert(g.memory.iwram&&g.memory.wram&&g.video.vram);
 uint8_t*e=(uint8_t*)g.memory.wram,*v=(uint8_t*)g.video.vram;
 WSC c={.offset=0x2000,.w=131,.h=53,.sw=512,.sh=512,.sc=0xc000,.ch=0,.x=503,.y=103};
 w16(e+c.offset,c.w);w16(e+c.offset+2,c.h);
 for(unsigned j=0;j<c.w*c.h;j++)w16(e+c.offset+4+2*j,((next()>>16)&0xfcff)|1);
 for(unsigned j=0;j<0x8000;j++)v[j]=(unsigned char)(next()>>24);
 raster(&g,c);unsigned sx,sy;WSC geom={0};assert(wsGeometry(&g,0,&sx,&sy,&geom));
 unsigned good=0;uint64_t start=ns();
 for(unsigned j=0;j<30000;j++){unsigned budget=2000;good+=wsMatch(&g,c,sx,sy,&budget);}
 uint64_t duration=ns()-start;assert(good==30000);
 unsigned tx=(sx&(c.sw-1))/8,ty=(sy&(c.sh-1))/8;
 v[c.sc+((ty/32)*(c.sw/256)+tx/32)*0x800+2*((ty&31)*32+(tx&31))]^=1;
 unsigned budget=2000;assert(!wsMatch(&g,c,sx,sy,&budget));
 printf("PASS %u direct proofs, %.3f us/proof, mismatch rejected\n",good,duration/30000e3);
 free(g.memory.iwram);free(g.memory.wram);free(g.video.vram);
}
