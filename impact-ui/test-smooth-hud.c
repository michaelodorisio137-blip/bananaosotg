#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "smooth-hud.h"
int main(void){
 assert(gopen());assert(gt(18,20,3,"MichaelAdvance smooth rainbow"));
 int fill=0,black=0,shadow=0;
 for(int y=0;y<480;y++)for(int x=0;x<640;x++){
 unsigned char*p=ghud[y][x];if(p[0]||p[1]||p[2]){assert(p[0]==p[2]&&p[1]==0&&p[3]==255);fill++;}
 else if(p[3]==255)black++;else if(p[3])shadow++;
 }
 assert(fill>30&&black>30&&shadow>0);
 static unsigned char copy[sizeof ghud];memcpy(copy,ghud,sizeof ghud);memset(ghud,0,sizeof ghud);gt(18,20,3,"MichaelAdvance smooth rainbow");assert(!memcmp(copy,ghud,sizeof ghud));
 puts("PASS: GBA immutable fill mask, opaque black outline, dirty-only raster");
}
