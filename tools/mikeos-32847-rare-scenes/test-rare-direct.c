#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include <mgba/internal/gba/gba.h>
#include "auto-scene.h"
#include "rare-direct-world.h"
int main(void){
 struct GBA g={0};azAutoSceneInit(&g);azAutoSceneEnable(true);rareReset();
 assert(azDirectExteriorMask(31)==31);
 g.romCrc32=0x936daab2u;g.memory.io[0]=0x1f00;g.memory.io[4]=0x1c00;g.memory.io[5]=0x1d01;g.memory.io[6]=0x3e02;g.memory.io[7]=0x3f03;
 assert(azDirectExteriorMask(31)==30);assert(azDirectExteriorMask(1)==0);assert(azDirectExteriorMask(16)==16);
 g.memory.io[5]^=1;assert(azDirectExteriorMask(31)==31);g.memory.io[5]^=1;
 azAutoSceneEnable(false);assert(azDirectExteriorMask(31)==31);azAutoSceneEnable(true);
 assert(rare2Index(0,-40,0,0,0)==-1);assert(rare3Index(0,0,0,0,0)==-1);
 assert(!rare2Prepare(&g));assert(!asDkc3MapPrepare(&g));
 rareReset();assert(!rare2Active&&!asDkc3Active&&!asDkc2LayerMask);
 puts("PASS Donald HUD exact gate, opt-out and inactive Rare fallback.");return 0;
}
