#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <assert.h>
#include "Core/gb.h"
#include "exterior.h"
#include "rayman-scene.h"
unsigned azgb_hide_flags;
int main(int argc,char**argv){
 assert(argc==3);FILE*f=fopen(argv[1],"rb");assert(f);fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);uint8_t*r=malloc(n);assert(r&&fread(r,1,n,f)==(size_t)n);fclose(f);
 struct ray_catalog c;assert(ray_parse(r,n,&c));setenv("MIKEOS_GB_SCENE_PRECACHE",argv[2],1);ray_pc_configure(r,n,&c);assert(ray_pc_disk&&ray_pc_ready);
 uint8_t*copy=malloc(sizeof ray_pc);assert(copy);memcpy(copy,ray_pc,sizeof ray_pc);ray_pc_build(&c);assert(!memcmp(copy,ray_pc,sizeof ray_pc));
 unsigned pairs=0;for(unsigned j=0;j<c.n;j++){const struct ray_map*m=&c.maps[j];for(unsigned i=0;i<(unsigned)m->w*m->h;i++){struct ray_grid g={.n=1,.p={{0,0,m->t[i],m->a[i]}}};assert(ray_pc_may(j,&g));pairs++;}}
 setenv("MIKEOS_GB_SCENE_PRECACHE","/var/empty/no-cache",1);ray_pc_configure(r,n,&c);assert(!ray_pc_disk&&ray_pc_ready&&!memcmp(copy,ray_pc,sizeof ray_pc));
 setenv("MIKEOS_GB_SCENE_PRECACHE",argv[2],1);r[0]^=1;ray_pc_configure(r,n,&c);assert(!ray_pc_disk);r[0]^=1;ray_pc_configure(r,n,&c);assert(ray_pc_disk);
 printf("%u maps, %u source tile/attributes; disk and rebuilt index exact\n",c.n,pairs);free(copy);free(r);
}
