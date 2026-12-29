#include <stdio.h>
#include <assert.h>
#include <time.h>
#include "auto-scene.h"
#include "dkc-world.h"
int azGbaAffineFilter;
static uint32_t rng=123456789;
static uint32_t rand32(void){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;}
static uint64_t ns(void){struct timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;}
static volatile unsigned sink;
int main(void){
 struct GBA *g=calloc(1,sizeof *g);assert(g);
 g->memory.iwram=calloc(1,0x8000);g->video.vram=calloc(1,0x18000);assert(g->memory.iwram&&g->video.vram);
 dkOwner=g;dkTitle=1;dkRejectClear();assert(!dkRejectHit());dkRejectStore();assert(dkRejectHit());
 g->memory.io[4]^=1;assert(!dkRejectHit());g->memory.io[4]^=1;assert(dkRejectHit());
 g->memory.iwram[0x1a8/4]^=1;assert(!dkRejectHit());g->memory.iwram[0x1a8/4]^=1;assert(dkRejectHit());
 g->video.vram[0x7fff]^=1;assert(!dkRejectHit());g->video.vram[0x7fff]^=1;assert(dkRejectHit());
 g->memory.io[0x4c/2]^=1;assert(!dkRejectHit());g->memory.io[0x4c/2]^=1;assert(dkRejectHit());
 dkRejectClear();assert(!dkRejectHit());dkOwner=NULL;free(g->memory.iwram);free(g->video.vram);free(g);
 unsigned comparisons=0;
 for(unsigned r=0;r<100;r++){dmReset();dmCount=r%DM_MAX+1;
  for(unsigned j=0;j<dmCount;j++)dmStages[j].mt=rand32()%64;
  for(unsigned q=0;q<64;q++){unsigned n=dmIndexFirst(q);
   for(unsigned j=0;j<dmCount;j++)if(dmStages[j].mt==q){assert(n<dmIndexCount);assert(dmIndex[n++]==j);comparisons++;}
   assert(n==dmIndexCount||dmStages[dmIndex[n]].mt!=q);
  }
 }
 dmReset();dmCount=128;for(unsigned i=0;i<128;i++)dmStages[i].mt=rand32()%4096;
 static unsigned query[8192];for(unsigned i=0;i<8192;i++)query[i]=rand32()%4096;
 unsigned linear=0,indexed=0;uint64_t t=ns();
 for(unsigned i=0;i<200;i++)for(unsigned q=0;q<8192;q++)for(unsigned j=0;j<dmCount;j++)if(dmStages[j].mt==query[q])linear+=j+1;
 uint64_t a=ns()-t;t=ns();for(unsigned i=0;i<200;i++)for(unsigned q=0;q<8192;q++)for(unsigned n=dmIndexFirst(query[q]);n<dmIndexCount&&dmStages[dmIndex[n]].mt==query[q];++n)indexed+=dmIndex[n]+1;
 uint64_t b=ns()-t;assert(linear==indexed);sink=linear+indexed;
 printf("descriptor matches %u; lookup digest %u; linear %.3f ms vs indexed %.3f ms; exact negative cache key invalidation passed\n",comparisons,linear,a/1e6,b/1e6);
 return 0;
}
