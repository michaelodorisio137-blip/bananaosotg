#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <mgba/internal/gba/gba.h>
#include "mario-world.h"
int main(void){
 struct GBA*g=calloc(1,sizeof *g);assert(g);
 uint16_t *o=(uint16_t*)&g->video.oam;
 for(unsigned j=0;j<128;j++)o[j*4]=0x0200;
 assert(ma3TimerProof(g)<0);
 for(unsigned k=0;k<5;k++)for(unsigned a=0;a<3;a++)o[(23+k)*4+a]=ma3Timer[k][a];
 assert(ma3TimerProof(g)==23);
 ma3TimerSlot=23;maActive=true;maFamily=3;maLayerMask=15;maPresentationMask=31;
 int dx,dy;
 for(unsigned k=0;k<5;k++){assert(azMario3HudShift(23+k,ma3Timer[k][0],ma3Timer[k][1],ma3Timer[k][2],&dx,&dy));assert(dx==32&&dy==-40);}
 assert(!azMario3HudShift(22,ma3Timer[0][0],ma3Timer[0][1],ma3Timer[0][2],&dx,&dy));
 assert(!azMario3HudShift(23,ma3Timer[0][0],ma3Timer[0][1],ma3Timer[0][2]+1,&dx,&dy));
 maPresentationMask=15;assert(!azMario3HudReady());maPresentationMask=31;maLayerMask=7;assert(!azMario3HudReady());maLayerMask=15;
 for(unsigned k=0;k<5;k++)for(unsigned a=0;a<3;a++)o[(50+k)*4+a]=ma3Timer[k][a];
 assert(ma3TimerProof(g)<0);o[50*4]=0x0200;
 o[(23+1)*4+2]^=1;assert(ma3TimerProof(g)<0);free(g);puts("PASS SMA3 unique timer proof, no partial/ambiguous groups, layer toggle");return 0;
}
