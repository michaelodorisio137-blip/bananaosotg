#ifndef MIKEOS_VV_WORLD_H
#define MIKEOS_VV_WORLD_H
/* Independent per-layer extension for the Vicarious Visions 16x8 chunk
 * stream documented in Ray1Map GBAVV_Map2D_MapLayer and LayersBlock.
 * Keep the verified Crash Huge Adventure provider first; this fallback
 * removes the all-four-layers and BG0-only-8bpp restrictions without
 * guessing data from unrelated software or mutating guest state.
 * Excludes object-based isometric and Mode7 maps. */
#include "crash-world.h"
typedef struct {CZW c;unsigned bc,sw,sh,confirm;bool active,moved,deep;} VVLayer;
static struct GBA *vvOwner;
static const uint8_t *vvRom;
static VVLayer vvLayers[4];
static unsigned vvWait[4];
static bool vvActive;
static void vvReset(void){for(unsigned i=0;i<4;i++){free(vvLayers[i].c.map);memset(&vvLayers[i],0,sizeof vvLayers[i]);vvWait[i]=0;}vvOwner=NULL;vvRom=NULL;vvActive=false;}
static bool vvFamily(struct GBA*g){const uint8_t*r=g?(const uint8_t*)g->memory.rom:NULL;return r&&g->memory.romSize>=0xc0&&(!memcmp(r+0xa0,"CRASH",5)||!memcmp(r+0xa0,"SPYRO",5));}
static bool vvCamera(struct GBA*g,unsigned bg,unsigned off,CZW*out){
 const uint8_t*e=(const uint8_t*)g->memory.wram,*r=(const uint8_t*)g->memory.rom;
 const uint16_t*io=g->memory.io;size_t n=g->memory.romSize;
 if(!e||!czBound(0x40000,off,0x60))return false;const uint8_t*p=e+off;
 unsigned bc=io[4+bg],q,desc,stream,gfx;bool deep=!!(bc&128);
 if(cz32(p+0x34)!=bc||cz32(p+0x38)!=0x04000008+2*bg||cz32(p+0x4c)!=0x06000000+((bc>>8)&31)*2048)return false;
 unsigned w=cz32(p+0x18),h=cz32(p+0x1c);
 if(w<30||w>1024||h<20||h>256||cz32(p+0x10)!=w*8||cz32(p+0x14)!=h*8)return false;
 if(!czPtr(cz32(p+0x2c),0x02000000,0x40000,12,&q)||!czPtr(cz32(e+q),0x08000000,n,32,&desc)||!czPtr(cz32(e+q+4),0x08000000,n,2,&stream))return false;
 if(cz16(r+desc+26)!=w||cz16(r+desc+28)!=h)return false;
 if(!czPtr(cz32(p+0x50),0x08000000,n,deep?68:36,&gfx)||cz32(r+desc+8)!=cz32(p+0x50))return false;
 gfx+=4;
 unsigned sw=256u<<((bc>>14)&1),sh=256u<<((bc>>15)&1);
 int x=(int32_t)cz32(p),y=(int32_t)cz32(p+4);
 if(x < -8 || y < -8 || x>(int)w*8||y>(int)h*8)return false;
 int dx=(int)((io[8+2*bg]-x+sw/2)&(sw-1))-(int)sw/2;
 int dy=(int)((io[9+2*bg]-y+sh/2)&(sh-1))-(int)sh/2;
 if(abs(dx)>8||abs(dy)>8)return false;x+=dx;y+=dy;
 if(x<0||y<0||x+239>=(int)w*8||y+159>=(int)h*8)return false;
 *out=(CZW){off,desc,stream,gfx,w,h,x,y,NULL};return true;
}
static unsigned vvHw(const uint8_t*v,unsigned bc,unsigned sw,unsigned sh,unsigned x,unsigned y){
 x&=sw/8-1;y&=sh/8-1;
 return cz16(v+2048*((bc>>8&31)+(x>>5)+(y>>5)*(sw/256))+2*((y&31)*32+(x&31)));
}
static bool vvMatch(struct GBA*g,const VVLayer*l){
 const uint8_t*v=(const uint8_t*)g->video.vram,*r=(const uint8_t*)g->memory.rom;
 const CZW*c=&l->c;unsigned ch=((l->bc>>2)&3)*0x4000,seen[512]={0},unique=0,samples=0;
 unsigned size=l->deep?64:32;
 for(int y=c->y/8;y<=(c->y+159)/8;y++)for(int x=c->x/8;x<=(c->x+239)/8;x++){
  unsigned raw=c->map[y*c->w+x],hw=vvHw(v,l->bc,l->sw,l->sh,x,y),tile=raw&(l->deep?0x3fff:1023);
  unsigned pos=c->gfx+tile*size,vpos=ch+(hw&1023)*size;
  if(!czBound(g->memory.romSize,pos,size)||!czBound(0x10000,vpos,size))return false;
  if(l->deep){if(((raw>>4)&0xc00)!=(hw&0xc00))return false;}
  else if(raw!=hw)return false;
  if(memcmp(r+pos,v+vpos,size))return false;
  if(!(seen[tile/32]&(1u<<(tile%32)))){seen[tile/32]|=1u<<(tile%32);unique+=tile!=0;}
  samples+=tile!=0;
 }
 return unique>=8&&samples>=32;
}
static bool vvPrepare(struct GBA*g){
 const uint8_t*r=g?(const uint8_t*)g->memory.rom:NULL;
 if(vvOwner!=g||vvRom!=r){vvReset();vvOwner=g;vvRom=r;}
 vvActive=false;for(unsigned i=0;i<4;i++)vvLayers[i].active=false;
 if(!vvFamily(g)||!g->video.vram||!g->memory.wram)return false;
 const uint16_t*io=g->memory.io;
 if((io[0]&0xe087)>1){vvReset();return false;}
 for(unsigned bg=0;bg<4;bg++){
  VVLayer*l=&vvLayers[bg];unsigned bc=io[4+bg],sw=256u<<((bc>>14)&1),sh=256u<<((bc>>15)&1);
  if(!(io[0]&(0x100<<bg))||(io[0]&7&&bg>=2)||(bc&64)||((bc>>8&31)+sw*sh/65536>32)){l->confirm=0;l->moved=false;continue;}
  CZW c={0};bool found=l->c.map&&vvCamera(g,bg,l->c.camera,&c);
  if(!found){
   if(vvWait[bg]){vvWait[bg]--;continue;}
   unsigned hits=0;
   for(unsigned p=0;p+0x60<=0x40000;p+=4){CZW tmp;if(vvCamera(g,bg,p,&tmp)){c=tmp;if(++hits>1)break;}}
   if(hits!=1){vvWait[bg]=29;l->confirm=0;l->moved=false;continue;}
  }
  bool same=l->c.map&&czSame(l->c,c)&&l->bc==bc;
  int oldx=l->c.x,oldy=l->c.y;
  if(same)c.map=l->c.map;
  else {if(!czDecode(r,g->memory.romSize,&c)){vvWait[bg]=29;l->confirm=0;l->moved=false;continue;}free(l->c.map);l->confirm=0;l->moved=false;}
  l->c=c;l->bc=bc;l->sw=sw;l->sh=sh;l->deep=!!(bc&128);
  if(!vvMatch(g,l)){l->confirm=0;l->moved=false;vvWait[bg]=29;continue;}
  if(l->confirm){if(abs(oldx-c.x)>64||abs(oldy-c.y)>64){l->confirm=0;l->moved=false;}else l->moved|=oldx!=c.x||oldy!=c.y;}
  if(l->confirm<3)l->confirm++;
  l->active=l->confirm>=3&&l->moved;
  vvActive|=l->active;
 }
 return vvActive;
}
bool azVVWorldActive(void){return vvActive;}
bool azVVWorldCamera(unsigned bg,int*x,int*y){if(bg>=4||!vvLayers[bg].active||!x||!y)return false;*x=vvLayers[bg].c.x;*y=vvLayers[bg].c.y;return true;}
int azVVWorldIndex(unsigned bg,int x,int y,int sx,int sy){
 if(bg>=4||!vvLayers[bg].active)return -1;
 const VVLayer*l=&vvLayers[bg];const CZW*c=&l->c;
 if(((sx-c->x)&(l->sw-1))||((sy-c->y)&(l->sh-1)))return -1;
 int wx=c->x+x,wy=c->y+y;if(wx<0||wy<0||wx>=(int)c->w*8||wy>=(int)c->h*8)return 0;
 unsigned raw=c->map[wy/8*c->w+wx/8],px=wx&7,py=wy&7;
 if(l->deep){
  unsigned pos=c->gfx+(raw&0x3fff)*64;
  if(!czBound(vvOwner->memory.romSize,pos,64))return -1;
  px^=(raw&0x4000)?7:0;py^=(raw&0x8000)?7:0;
  return vvRom[pos+py*8+px];
 }
 unsigned pos=c->gfx+(raw&1023)*32,vpos=((l->bc>>2)&3)*16384+(raw&1023)*32;
 if(!czBound(vvOwner->memory.romSize,pos,32)||!czBound(65536,vpos,32)||memcmp(vvRom+pos,(uint8_t*)vvOwner->video.vram+vpos,32))return -1;
 px^=(raw&0x400)?7:0;py^=(raw&0x800)?7:0;
 unsigned n=(vvRom[pos+py*4+px/2]>>(4*(px&1)))&15;
 return n?((raw>>12)*16+n):0;
}
#endif
