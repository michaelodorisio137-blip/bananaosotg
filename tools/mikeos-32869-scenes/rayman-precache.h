#ifndef MIKEOS_RAYMAN_PRECACHE_H
#define MIKEOS_RAYMAN_PRECACHE_H
#include "land1-precache.h"
#define RAY_PC_BYTES 8192
/* Exact membership sets of source tile/attribute pairs. Negative witnesses
 * shortcut candidate scans, but never admit a map or supply a pixel. */
static uint8_t ray_pc[RAY_MAP_MAX][RAY_PC_BYTES];
static bool ray_pc_ready,ray_pc_disk;
static const char ray_pc_romid[]="9ca5b01d04985e0c83c68d5b434f322d2e7ee494fffed08cd747e8ade1569b0a";
static const char ray_pc_cacheid[]="50ddc5af4acf97e65fe823cf288d19d27ec1b0d3684263e7811c744c4af0a5bc";
static void ray_pc_hex(char h[65],const uint8_t*p,size_t n){uint8_t d[32];l1_sha256(p,n,d);for(unsigned i=0;i<32;i++)snprintf(h+2*i,3,"%02x",d[i]);}
static void ray_pc_build(const struct ray_catalog*c){
 memset(ray_pc,0,sizeof ray_pc);
 for(unsigned j=0;j<c->n;j++){const struct ray_map*m=&c->maps[j];for(unsigned i=0;i<(unsigned)m->w*m->h;i++){
  unsigned k=m->t[i]|((unsigned)m->a[i]<<8);ray_pc[j][k/8]|=1u<<(k&7);
 }}
}
static bool ray_pc_load(const uint8_t*r,size_t n,unsigned maps){
 char hex[65],hash[65],file[2048];ray_pc_hex(hex,r,n);if(strcmp(hex,ray_pc_romid))return false;
 const char*dir=getenv("MIKEOS_GB_SCENE_PRECACHE");if(!dir||!*dir)dir="/data/banana/scene-precache/gb";
 int len=snprintf(file,sizeof file,"%s/%s.raypc",dir,hex);if(len<0||(size_t)len>=sizeof file)return false;
 FILE*f=fopen(file,"rb");if(!f)return false;size_t z=44+(size_t)maps*RAY_PC_BYTES;uint8_t*b=malloc(z);
 if(!b){fclose(f);return false;}bool ok=fread(b,1,z,f)==z&&fgetc(f)==EOF&&!ferror(f);fclose(f);
 if(ok){ray_pc_hex(hash,b,z);ok=!strcmp(hash,ray_pc_cacheid)&&!memcmp(b,"RAYPC001",8)&&b[40]==maps&&!b[41]&&!b[42]&&!b[43];}
 if(ok)memcpy(ray_pc,b+44,(size_t)maps*RAY_PC_BYTES);
 free(b);return ok;
}
static void ray_pc_configure(const uint8_t*r,size_t n,const struct ray_catalog*c){
 ray_pc_ready=ray_pc_disk=false;if(!c->target||!c->n)return;
 ray_pc_disk=ray_pc_load(r,n,c->n);if(!ray_pc_disk)ray_pc_build(c);ray_pc_ready=true;
}
static bool ray_pc_may(unsigned map,const struct ray_grid*g){
 if(!ray_pc_ready)return true;
 for(unsigned j=0;j<5;j++){const struct ray_grid_point*p=&g->p[(g->n-1)*j/4];unsigned k=p->t|((unsigned)p->a<<8);
  if(!(ray_pc[map][k/8]&(1u<<(k&7))))return false;}
 return true;
}
#endif
