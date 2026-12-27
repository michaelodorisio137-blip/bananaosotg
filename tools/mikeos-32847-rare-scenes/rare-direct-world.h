#ifndef MIKEOS_RARE_DIRECT_WORLD_H
#define MIKEOS_RARE_DIRECT_WORLD_H
/* DKC2 USA: use the engine's live world pointers and full camera coordinates
 * rather than generic detection. These IWRAM offsets were observed while
 * traversing the ship stage. Never trust a pointer until the visible
 * metatiles agree with actual PPU tile bytes, attributes and scroll. */
static bool asDkc2Direct(struct GBA*g,unsigned sx,unsigned sy,unsigned sc,unsigned ch,ASC*out){
 if(g->romCrc32!=0x11417fc1u)return false;
 const uint8_t*i=(const uint8_t*)g->memory.iwram;
 const uint8_t*e=(const uint8_t*)g->memory.wram;
 unsigned map=as32(i+0x3738),tab=as32(i+0x373c),gfx=as32(i+0x3720);
 if(map<0x02000000u||map>0x0203fffcu||tab<0x02000000u||tab>0x0203fffeu||gfx<0x02000000u||gfx>0x0203ffe0u)return false;
 map-=0x02000000u;tab-=0x02000000u;gfx-=0x02000000u;
 unsigned w=as16(e+map),h=as16(e+map+2),n=as16(e+tab)&0x3fff;
 if(w<10||w>256||h<7||h>256||w*h<100||w*h>16384||n<30||n>4096||
    map+4+2*w*h>AS_E||tab+2+27*n>AS_E)return false;
 unsigned max=(AS_E-gfx)/32-1;
 int cx=(int32_t)as32(i+0x3778),cy=(int32_t)as32(i+0x377c);
 if(cx<0||cy<0||cx>(int)w*24||cy>(int)h*24)return false;
 int dx=(int8_t)(sx-cx),dy=(int8_t)(sy-cy);
 if(abs(dx)>8||abs(dy)>8)return false;
 ASC c={map,tab,gfx,w,h,n,max,cx+dx,cy+dy};unsigned budget=2000;
 if(!asMatch(g,c,sx,sy,sc,ch,&budget)||!asExteriorValid(g,c))return false;
 *out=c;return true;
}
/* DKC3 USA map scene: three independent, game-owned metatile layers.
 * The live engine records are 0x54 bytes apart. BG0/BG1 use separate
 * layouts and the same raw ROM tile graphics and split attribute table.
 * BG2 uses a packed table and its own resident graphics at tile +320.
 * Prove the source against actual LCD-visible hardware tile bytes and
 * attributes before exposing any of the larger map (all layers or none). */
typedef struct {
 unsigned map,tab,w,h,n;
 unsigned ch,sc,gfx,base;
 int x,y; bool packed,ramGraphics,byteMap;
} DKC3Layer;
static DKC3Layer asDkc3Layers[3],asDkc2Layers[4];
static unsigned asDkc2LayerMask;
static bool asDkc3Active;
static ASC rarePrimary;
static bool rare2Active;
static bool asDkc3Tile(struct GBA*g,const DKC3Layer*c,int x,int y,const uint8_t**pixels,unsigned*attr){
 if(x<0||y<0||x>=(int)c->w*24||y>=(int)c->h*24)return false;
 const uint8_t*e=(const uint8_t*)g->memory.wram;
 unsigned m=(unsigned)y/24*c->w+(unsigned)x/24;
 unsigned mid=c->byteMap?e[c->map+4+m]:as16(e+c->map+4+2*m);
 if(mid>=c->n)return false;
 unsigned q=mid*9+((unsigned)y/8%3)*3+(unsigned)x/8%3;
 unsigned t=as16(e+c->tab+2+2*q);
 if(c->packed){
  *attr=(t>>8)&0xfc;unsigned a=c->ch+((t&1023)+c->base)*32;
  if((t&1023)+c->base>=1024||a+32>0x10000)return false;
  *pixels=(const uint8_t*)g->video.vram+a;
 }else{
  *attr=e[c->tab+2+18*c->n+q];
  if(*attr&3u||c->gfx+(size_t)t*32+32>(c->ramGraphics?AS_E:g->memory.romSize))return false;
  *pixels=(c->ramGraphics?e:(const uint8_t*)g->memory.rom)+c->gfx+32*t;
 }
 return true;
}
static bool asDkc3MapPrepare(struct GBA*g){
 asDkc3Active=false;
 if(!g||g->romCrc32!=0xfe03e5afu||g->memory.romSize!=0x1000000)return false;
 const uint16_t*io=g->memory.io;
 if((io[0]&0x0787)!=0x0700||io[4]!=0x1f01||io[5]!=0x1e04||io[6]!=0x1d0a)return false;
 const uint8_t*i=(const uint8_t*)g->memory.iwram,*e=(const uint8_t*)g->memory.wram,*v=(const uint8_t*)g->video.vram;
 unsigned gp=as32(i+0x4cb4);
 if(gp<0x08000000u||gp-0x08000000u>=g->memory.romSize)return false;
 unsigned nonzero=0;
 DKC3Layer layers[3];
 for(unsigned bg=0;bg<3;bg++){
  const unsigned rec=0x4ccc+bg*0x54;
  unsigned mp=as32(i+rec),tp=as32(i+rec+4);
  if(mp<0x02000000u||mp>0x0203fffcu||tp<0x02000000u||tp>0x0203fffeu)return false;
  DKC3Layer c={0};c.map=mp-0x02000000u;c.tab=tp-0x02000000u;
  c.w=as16(e+c.map);c.h=as16(e+c.map+2);c.n=as16(e+c.tab)&0x3fff;
  c.ch=((io[bg+4]>>2)&3)*0x4000;c.sc=((io[bg+4]>>8)&31)*0x800;
  c.packed=bg==2;c.base=c.packed?320:0;c.gfx=gp-0x08000000u;
  if(c.w!=35||c.h!=(bg==2?27:28)||c.n!=(bg==2?309:921)||
     c.map+4+2*c.w*c.h>AS_E||c.tab+2+(c.packed?18:27)*c.n>AS_E)return false;
  int sx=io[8+2*bg]&255,sy=io[9+2*bg]&255;
  c.x=(int32_t)as32(i+rec+0x40);c.y=(int32_t)as32(i+rec+0x44);
  if(c.x<0||c.y<0||c.x>(int)c.w*24||c.y>(int)c.h*24)return false;
  int dx=(int8_t)(sx-c.x),dy=(int8_t)(sy-c.y);
  if(abs(dx)>8||abs(dy)>8)return false;
  c.x+=dx;c.y+=dy;
  if(c.x<0||c.y<0||c.x+239>=(int)c.w*24||c.y+159>=(int)c.h*24)return false;
  for(int y=0;y<160;y+=y==0?8-(sy&7):8)for(int x=0;x<240;x+=x==0?8-(sx&7):8){
   unsigned z=as16(v+c.sc+2*((((sy+y)&255)>>3)*32+(((sx+x)&255)>>3)));
   unsigned a=c.ch+(z&1023)*32,attr;const uint8_t*p;
   if(a+32>0x10000||!asDkc3Tile(g,&c,c.x+x,c.y+y,&p,&attr)||memcmp(v+a,p,32))return false;
   bool nz=false;for(unsigned k=0;k<32;k++)nz|=p[k]!=0;
   if(nz){if((z>>8&0xfc)!=attr)return false;++nonzero;}
  }
  /* Ensure the offscreen cells resolve to valid original data as well. */
  int x0=c.x<40?0:c.x-40,y0=c.y<40?0:c.y-40,x1=c.x+279,y1=c.y+199;
  if(x1>=(int)c.w*24)x1=c.w*24-1;
  if(y1>=(int)c.h*24)y1=c.h*24-1;
  for(int y=y0/8*8;y<=y1;y+=8)for(int x=x0/8*8;x<=x1;x+=8){
   unsigned attr;const uint8_t*p;if(!asDkc3Tile(g,&c,x,y,&p,&attr))return false;
  }
  layers[bg]=c;
 }
 if(nonzero<100)return false;
 memcpy(asDkc3Layers,layers,sizeof layers);asDkc3Active=true;return true;
}
/* DKC2 ship stage: separately validate the other scrolling layers.
 * Do not reinterpret the fixed sky tilemap as a scrolling world. */
static unsigned asDkc2ExtraPrepare(struct GBA*g){
 asDkc2LayerMask=0;
 if(!g||g->romCrc32!=0x11417fc1u||!rare2Active)return 0;
 const uint16_t*io=g->memory.io;
 if(io[4]!=0x1f02||io[5]!=0x1e05||io[6]!=0x1d0b||io[7]!=0x1c08)return 0;
 const uint8_t*i=(const uint8_t*)g->memory.iwram,*e=(const uint8_t*)g->memory.wram,*v=(const uint8_t*)g->video.vram;
 for(unsigned bg=1;bg<4;bg+=2){
  unsigned rec=0x3738+bg*0x54,mp=as32(i+rec),tp=as32(i+rec+4);
  if(!(io[0]&(0x100u<<bg))||mp<0x02000000u||mp>0x0203fffcu||tp<0x02000000u||tp>0x0203fffeu)continue;
  DKC3Layer c={0};c.map=mp-0x02000000u;c.tab=tp-0x02000000u;
  c.w=as16(e+c.map);c.h=as16(e+c.map+2);c.n=as16(e+c.tab)&0x3fff;
  c.packed=c.byteMap=bg==3;c.ramGraphics=bg==1;
  c.base=c.packed?as32(i+rec-4):0;c.gfx=rarePrimary.gfx;
  c.ch=((io[bg+4]>>2)&3)*0x4000;c.sc=((io[bg+4]>>8)&31)*0x800;
  if(c.w!=(bg==1?224:60)||c.h!=(bg==1?17:19)||c.n!=(bg==1?453:91)||
     (c.packed&&c.base!=554)||c.map+4+(c.byteMap?1:2)*c.w*c.h>AS_E||
     c.tab+2+(c.packed?18:27)*c.n>AS_E)continue;
  int sx=io[8+2*bg]&255,sy=io[9+2*bg]&255;
  c.x=(int32_t)as32(i+rec+0x40);c.y=(int32_t)as32(i+rec+0x44);
  if(c.x<0||c.y<0||c.x>(int)c.w*24||c.y>(int)c.h*24)continue;
  int dx=(int8_t)(sx-c.x),dy=(int8_t)(sy-c.y);
  if(abs(dx)>8||abs(dy)>8)continue;c.x+=dx;c.y+=dy;
  if(c.x<0||c.y<0||c.x+239>=(int)c.w*24||c.y+159>=(int)c.h*24)continue;
  bool ok=true;
  for(int y=0;y<160&&ok;y+=y==0?8-(sy&7):8)for(int x=0;x<240;x+=x==0?8-(sx&7):8){
   unsigned z=as16(v+c.sc+2*((((sy+y)&255)>>3)*32+(((sx+x)&255)>>3)));
   unsigned a=c.ch+(z&1023)*32,attr;const uint8_t*p;
   if(a+32>0x10000||!asDkc3Tile(g,&c,c.x+x,c.y+y,&p,&attr)||memcmp(v+a,p,32)){ok=false;break;}
   bool nz=false;for(unsigned k=0;k<32;k++)nz|=p[k]!=0;
   if(nz&&(z>>8&0xfc)!=attr){ok=false;break;}
   if(c.packed&&p!=v+a){ok=false;break;}
  }
  int x0=c.x<40?0:c.x-40,y0=c.y<40?0:c.y-40,x1=c.x+279,y1=c.y+199;
  if(x1>=(int)c.w*24)x1=c.w*24-1;if(y1>=(int)c.h*24)y1=c.h*24-1;
  for(int y=y0/8*8;y<=y1&&ok;y+=8)for(int x=x0/8*8;x<=x1;x+=8){
   unsigned attr;const uint8_t*p;if(!asDkc3Tile(g,&c,x,y,&p,&attr)){ok=false;break;}
  }
  if(ok){asDkc2Layers[bg]=c;asDkc2LayerMask|=1u<<bg;}
 }
 return asDkc2LayerMask;
}
static int asRareLayerIndex(const DKC3Layer*c,int x,int y){
 if(!asG)return -1;int wx=c->x+x,wy=c->y+y;
 const uint8_t*p;unsigned a;if(wx<0||wy<0||wx>=(int)c->w*24||wy>=(int)c->h*24)return 0;
 if(!asDkc3Tile(asG,c,wx,wy,&p,&a))return -1;
 unsigned px=(wx&7)^((a&4)?7:0),py=(wy&7)^((a&8)?7:0);
 unsigned n=(p[4*py+px/2]>>(4*(px&1)))&15;return n?((a>>4)*16+n):0;
}
static int asDkc3Index(unsigned bg,int x,int y){
 if(!asDkc3Active||bg>=3)return -1;
 return asRareLayerIndex(&asDkc3Layers[bg],x,y);
}
static void rareReset(void){rare2Active=asDkc3Active=false;asDkc2LayerMask=0;}
static bool rare2Prepare(struct GBA*g){
 if(!g||g->romCrc32!=0x11417fc1u)return false;
 unsigned sx,sy,sc,ch;
 if(!asGeometry(g,&sx,&sy,&sc,&ch)||!asDkc2Direct(g,sx,sy,sc,ch,&rarePrimary))return false;
 rare2Active=true;asDkc2ExtraPrepare(g);return true;
}
static int rare2Index(unsigned bg,int x,int y,int sx,int sy){
 if(!rare2Active)return -1;
 if(bg==0){
   ASC c=rarePrimary;if(((sx-c.x)&255)||((sy-c.y)&255))return -1;
   int wx=c.x+x,wy=c.y+y;if(wx<0||wy<0||wx>=(int)c.w*24||wy>=(int)c.h*24)return 0;
   const uint8_t*e=(const uint8_t*)asG->memory.wram;unsigned t,a;
   if(!asTile(e,c,wx,wy,&t,&a))return -1;
   unsigned px=(wx&7)^((a&4)?7:0),py=(wy&7)^((a&8)?7:0);
   unsigned n=(e[c.gfx+t*32+py*4+px/2]>>(4*(px&1)))&15;return n?(a>>4)*16+n:0;
 }
 if(bg>=4||!(asDkc2LayerMask&(1u<<bg)))return -1;
 const DKC3Layer*c=&asDkc2Layers[bg];if(((sx-c->x)&255)||((sy-c->y)&255))return -1;
 return asRareLayerIndex(c,x,y);
}
static int rare3Index(unsigned bg,int x,int y,int sx,int sy){
 if(!asDkc3Active||bg>=3)return -1;
 const DKC3Layer*c=&asDkc3Layers[bg];if(((sx-c->x)&255)||((sy-c->y)&255))return -1;
 return asRareLayerIndex(c,x,y);
}
/* Donald Duck's proven fixed HUD is excluded only from the exterior. */
unsigned azDirectExteriorMask(unsigned requested){
 if(!asEnabled||!asG||asG->romCrc32!=0x936daab2u)return requested;
 const uint16_t*io=asG->memory.io;
 if((io[0]&0x1f07)==0x1f00&&io[4]==0x1c00&&io[5]==0x1d01&&io[6]==0x3e02&&io[7]==0x3f03)return requested&~1u;
 return requested;
}

#endif
