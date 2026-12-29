#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include "dimps-world.h"
static uint32_t prng=0xc4d0a10f;
static uint32_t rnd(void){prng^=prng<<13;prng^=prng>>17;prng^=prng<<5;return prng;}
static uint8_t v[65536];
static bool reference(unsigned bc,unsigned sw,unsigned sh,unsigned cx,unsigned cy){
 bool seen[1024]={0};unsigned unique=0,samples=0;
 for(unsigned y=cy/8;y<=(cy+159)/8;y++)for(unsigned x=cx/8;x<=(cx+239)/8;x++){
  unsigned t=dmHw(v,bc,sw,sh,x,y)&1023;
  if(t){samples++;if(!seen[t]){seen[t]=true;unique++;}}
 }
 return unique>=24&&samples>=100;
}
int main(void){
 unsigned yes=0,no=0;for(unsigned i=0;i<10000;i++){
  unsigned sw=32u<<(rnd()&1),sh=32u<<(rnd()&1);
  unsigned bc=((rnd()%(33-sw*sh/1024))<<8),sx=rnd()%(sw*8),sy=rnd()%(sh*8),types=1+rnd()%80,rate=rnd()%1024;
  unsigned sc=(bc>>8)*2048,words=sw*sh;
  for(unsigned j=0;j<words;j++){unsigned w=(rnd()%1024<rate?rnd()%types:0)|(rnd()&0xfc00);v[sc+2*j]=w;v[sc+2*j+1]=w>>8;}
  bool expected=reference(bc,sw,sh,sx,sy),actual=dmSearchPossible(v,bc,sw,sh,sx,sy);
  assert(expected==actual);yes+=actual;no+=!actual;
  for(unsigned j=0;j<8;j++){
   unsigned cx=sx+(rnd()%8)*sw*8,cy=sy+(rnd()%8)*sh*8;
   assert(reference(bc,sw,sh,cx,cy)==actual);
  }
 }
 assert(yes&&no);printf("10,000 live rectangles + 80,000 congruent camera aliases; %u possible, %u impossible; exact\n",yes,no);
 return 0;
}
