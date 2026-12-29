#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mgba/internal/gba/gba.h>
#include "dkc-catalog-world.h"
int main(int argc,char**argv){
 if(argc!=3)return 1;FILE*f=fopen(argv[1],"rb");if(!f)return 2;fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
 if(n<192||n>32*1024*1024)return 2;uint8_t*r=malloc(n);if(!r||fread(r,1,n,f)!=(size_t)n)return 2;fclose(f);
 struct GBA*g=calloc(1,sizeof *g);g->memory.rom=(uint32_t*)r;g->memory.romSize=n;dkCatalogInit(g);if(!dkNRoom)return 3;
 uint8_t head[44]={0};memcpy(head,"DKPC0001",8);dkpcSha256(r,n,head+8);head[40]=dkNRoom&255;head[41]=dkNRoom>>8;head[42]=dkTitle;
 char hex[65],path[4096];dkpcHex(hex,r,n);snprintf(path,sizeof path,"%s/%s.dkpc",argv[2],hex);
 f=fopen(path,"wb");if(!f||fwrite(head,1,44,f)!=44||fwrite(dkpcRoom,DKPC_ROOM_BYTES,dkNRoom,f)!=dkNRoom||fclose(f))return 4;
 unsigned rooms=0;for(unsigned i=0;i<dkNRoom;i++)rooms+=dkpcRoom[i][0]!=0;
 printf("%s %u/%u rooms\n",hex,rooms,dkNRoom);dkCatalogClose();free(g);free(r);return rooms?0:5;
}
