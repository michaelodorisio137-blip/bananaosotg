#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "smooth-hud.h"
int main(void){
 assert(gopen());assert(gt(18,20,3,"MichaelAdvance smooth rainbow"));
 int opaque=0,partial=0,black=0,r=0,g=0,b=0;
 for(int y=0;y<480;y++)for(int x=0;x<640;x++){
 unsigned char *p=ghud[y][x];if(p[3]&&p[3]<255)partial++;if(p[3]>230){opaque++;if(p[0]<8&&p[1]<8&&p[2]<8)black++;if(p[0]>180&&p[1]<110&&p[2]<110)r++;if(p[1]>180&&p[0]<110&&p[2]<110)g++;if(p[2]>180&&p[0]<110&&p[1]<110)b++;}}
 assert(partial>50&&opaque>100&&black>30&&r>10&&g>10&&b>10);
 static unsigned char copy[sizeof ghud];memcpy(copy,ghud,sizeof ghud);memset(ghud,0,sizeof ghud);assert(gt(18,20,3,"MichaelAdvance smooth rainbow"));assert(!memcmp(copy,ghud,sizeof ghud));
 memset(ghud,0,sizeof ghud);assert(gt(18,20,3,"IIIIIII"));unsigned seen=0;
 for(int y=0;y<40;y++)for(int x=0;x<640;x++)if(mask[y][x]==255){unsigned char *p=ghud[479-(20+y-4)][x];unsigned c=(p[0]<<16)|(p[1]<<8)|p[2];assert(c==rainbow(ink[y][x]));seen|=1u<<ink[y][x];}assert(seen==127);
 memset(ghud,0,sizeof ghud);gp(0,0,0xff0000,128);assert(ghud[479][0][0]==255&&ghud[479][0][3]==128);
 puts("PASS: smooth cached, true alpha, black outline and vivid static RGB");
}