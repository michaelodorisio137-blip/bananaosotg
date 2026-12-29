#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include <stdio.h>
#include "Core/gb.h"
#include "exterior.h"
#include "rayman-scene.h"
unsigned azgb_hide_flags;
int main(void){
 uint8_t tile[320],attr[320];struct ray_catalog c={.target=true,.n=1};c.maps[0]=(struct ray_map){20,16,tile,attr};
 for(unsigned i=0;i<320;i++){tile[i]=(i*13)&255;attr[i]=(i*7)&7;}
 ray_pc_build(&c);ray_pc_ready=true;
 for(unsigned i=0;i<320;i++){struct ray_grid g={.n=1,.p={{0,0,tile[i],attr[i]}}};assert(ray_pc_may(0,&g));}
 struct ray_grid g={.n=1,.p={{0,0,7,255}}};assert(!ray_pc_may(0,&g));ray_pc_ready=false;assert(ray_pc_may(0,&g));
 puts("Rayman exact membership set: all source pairs retained; absent pairs reject; missing precache falls back");
}
