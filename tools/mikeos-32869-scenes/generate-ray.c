#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "Core/gb.h"
#include "exterior.h"
#include "rayman-scene.h"
unsigned azgb_hide_flags;
int main(int argc,char**argv){if(argc!=3)return 1;FILE*f=fopen(argv[1],"rb");if(!f)return 2;fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);
 if(n!=0x400000)return 2;uint8_t*r=malloc(n);if(!r||fread(r,1,n,f)!=(size_t)n)return 2;fclose(f);
 struct ray_catalog c;if(!ray_parse(r,n,&c))return 3;ray_pc_build(&c);
 uint8_t b[44]={0};memcpy(b,"RAYPC001",8);l1_sha256(r,n,b+8);b[40]=c.n;
 char hex[65],file[4096];ray_pc_hex(hex,r,n);snprintf(file,sizeof file,"%s/%s.raypc",argv[2],hex);f=fopen(file,"wb");
 if(!f||fwrite(b,1,44,f)!=44||fwrite(ray_pc,RAY_PC_BYTES,c.n,f)!=c.n||fclose(f))return 4;
 printf("%s %u maps\n",hex,c.n);free(r);return 0;
}
