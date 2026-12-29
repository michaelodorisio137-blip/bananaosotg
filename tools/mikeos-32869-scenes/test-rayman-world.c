/* Synthetic-only safety and source plane segregation tests. */
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <mgba/internal/gba/gba.h>
#include "rayman-advance-world.h"
static uint8_t tiles[96],words[2*4*5],pal[4*5],over[32];
int main(void){
 uint8_t out[8]={0};
 const uint8_t good[]={0x10,4,0,0,0,1,2,3,4};
 const uint8_t bad[]={0x10,4,0,0,0x80,0,0};
 assert(raLz(good,sizeof good,out,sizeof out)==4);
 assert(out[0]==1&&out[3]==4);
 assert(!raLz(good,sizeof good-1,out,sizeof out));
 assert(!raLz(good,sizeof good,out,3));
 assert(!raLz(bad,sizeof bad,out,sizeof out));
 raBgW=4;raBgH=5;raBgCut[0]=2;raBgCut[1]=4;
 raBgWords=words;raBgPal=pal;raBgTile=tiles;
 memset(tiles+32,0x11,32);memset(over,0x22,32);
 for(unsigned i=0;i<20;i++){words[i*2]=1;pal[i]=i%6;}
 unsigned p;
 assert(raBgArt(3,0,0,&p)==tiles+32&&p==10);
 assert(raBgArt(2,0,0,&p)==raBlank);
 assert(raBgArt(1,0,0,&p)==raBlank);
 assert(raBgArt(2,4,2,&p)==tiles+32&&p==12);
 assert(raBgArt(1,-1,4,&p)==tiles+32&&p==11);
 assert(raBgArt(3,0,-1,&p)==raBlank);
 assert(raBgArt(1,0,5,&p)==raBlank);
 raOverlay[0][64+1]=(RAOverlay){over,13};
 assert(raBgArt(2,1,1,&p)==over&&p==13);
 raOverlay[1][3*64+2]=(RAOverlay){over,15};
 assert(raBgArt(1,2,3,&p)==over&&p==15);
 raActive=raBgActive=true;raBgX[1]=raBgY[1]=0;
 assert(raIndex(1,8,8,0,0)==-1);
 assert(raIndex(1,0,-1,0,0)==0);
 assert(raIndex(1,-1,32,0,0)==11*16+1);
 assert(raIndex(1,-1,32,1,0)==-1);
 raReset();assert(!raActive&&!raBgActive);
 puts("Rayman synthetic: bounded LZ, distinct planes, column overlap, signed wrapping, native center and scroll rejection");
 return 0;
}
