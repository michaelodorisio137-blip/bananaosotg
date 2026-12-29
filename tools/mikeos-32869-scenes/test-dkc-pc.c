#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mgba/internal/gba/gba.h>
#include "dkc-catalog-world.h"
int main(int argc,char**argv){
 assert(argc==3);FILE*f=fopen(argv[1],"rb");assert(f);fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);uint8_t*r=malloc(n);assert(r&&fread(r,1,n,f)==(size_t)n);fclose(f);
 setenv("T2MGBA_SCENE_CACHE_DIR",argv[2],1);
 struct GBA*g=calloc(1,sizeof *g);assert(g);g->memory.rom=(uint32_t*)r;g->memory.romSize=n;dkCatalogInit(g);assert(dkpcFromFile);
 uint8_t*copy=malloc(sizeof dkpcRoom);assert(copy);memcpy(copy,dkpcRoom,sizeof dkpcRoom);
 dkpcBuild();assert(memcmp(copy,dkpcRoom,sizeof dkpcRoom)==0);
 unsigned long long tiles=0;unsigned rooms=0;
 for(unsigned i=0;i<dkNRoom;i++)if(dkpcRoom[i][0]){
  rooms++;const DKDecodedRoom*d=&dkr[i];const DKDecodedArc*a=&dka[dkRooms[i].arc];
  for(int y=0;y<(int)d->h*24;y+=8)for(int x=0;x<(int)d->w*24;x+=8){unsigned tile,attr;assert(dkMeta(i,x,y,&tile,&attr));assert(dkpcMay(dkpcRoom[i],dkpcHash(a->pixels+tile*32)));tiles++;}
 }
 setenv("T2MGBA_SCENE_CACHE_DIR","/var/empty/no-cache",1);dkpcInit();assert(!dkpcFromFile&&!memcmp(copy,dkpcRoom,sizeof dkpcRoom));
 setenv("T2MGBA_SCENE_CACHE_DIR",argv[2],1);r[0]^=1;dkpcInit();assert(!dkpcFromFile);r[0]^=1;dkpcInit();assert(dkpcFromFile);
 printf("%u rooms, %llu exact source tiles; disk matches regenerated metadata, wrong-ROM/missing cache fallback exact\n",rooms,tiles);free(copy);dkCatalogClose();free(g);free(r);return 0;
}
