#ifndef MIKEOS_WARIO4_WORLD_H
#define MIKEOS_WARIO4_WORLD_H
/* Read-only Wario Land 4 map16 room adapter, revision 2. Runtime map pointers/size
 * are the live room's decompressed layer data (including destroyed blocks).
 * Room fields and map16 table match are proved against native HW tilemap.
 * References: lilDavid/warioland4 linker.ld (gBackgroundInfo, current room,
 * BG1 scroll), disasm_bg_clip.s; WL4Editor Tileset.cpp; Toge-Docs stages.
 * Unknown revisions or unsupported layers decline; actual live camera disambiguates repeated rooms.
 * No guest writes, sprite activation, or palette changes. */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

typedef struct {unsigned map,table,w,h,bc; int cx,cy; bool valid;} AZW4Layer;
static struct GBA *azW4Owner;
static AZW4Layer azW4L[4];
static uint16_t azW416(const uint8_t*p){return (unsigned)p[0]|(unsigned)p[1]<<8;}
static uint32_t azW432(const uint8_t*p){return azW416(p)|(uint32_t)azW416(p+2)<<16;}
static bool azW4Bounds(size_t n,unsigned p,size_t len){return p<=n&&len<=n-p;}
static bool azW4Ptr(uint32_t addr,unsigned base,size_t n,size_t len,unsigned*out){
 if(addr<base||!azW4Bounds(n,addr-base,len))return false;*out=addr-base;return true;
}
void azWario4Reset(void){azW4Owner=NULL;memset(azW4L,0,sizeof azW4L);}
static bool azW4Family(struct GBA*g){
 return g&&g->memory.rom&&g->memory.romSize>=0xc0&&!memcmp((uint8_t*)g->memory.rom+0xac,"AWA",3);
}
static int azW4Word(struct GBA*g,const AZW4Layer*l,unsigned tx,unsigned ty){
 if(tx>=l->w*2||ty>=l->h*2)return -1;
 unsigned id=azW416((uint8_t*)g->memory.wram+l->map+2*((ty/2)*l->w+tx/2))&0x3fff; /* game masks high flag bits */
 if(id>=0x300||!azW4Bounds(g->memory.romSize,l->table+id*8,8))return -1;
 return azW416((uint8_t*)g->memory.rom+l->table+id*8+2*((ty&1)*2+(tx&1)));
}
static int azW4HW(struct GBA*g,unsigned bc,int tx,int ty){
 unsigned tw=(bc&0x4000)?64:32,th=(bc&0x8000)?64:32;
 unsigned qx=tx&(tw-1),qy=ty&(th-1);
 unsigned a=((bc>>8)&31)*2048+((qx/32)+(qy/32)*(tw/32))*2048+2*((qy&31)*32+(qx&31));
 if(!azW4Bounds(0x10000,a,2))return -1;
 return azW416((const uint8_t*)g->video.vram+a);
}
static bool azW4Match(struct GBA*g,const AZW4Layer*l,int cx,int cy){
 /* A room edge may be inside the LCD because of camera shake or room
  * bounds. Only the intersection belongs to this map. Never map it to
  * the wrapped VRAM on the far edge, or "correct" native center pixels. */
 int left=cx<0?0:cx,top=cy<0?0:cy;
 int right=cx+239,bottom=cy+159;
 if(right>=(int)l->w*16)right=l->w*16-1;
 if(bottom>=(int)l->h*16)bottom=l->h*16-1;
 if(left>right||top>bottom)return false;
 unsigned varied=0,samples=0;int first=-1;
 for(int y=top/8;y<=bottom/8;y++)for(int x=left/8;x<=right/8;x++){
  int expected=azW4Word(g,l,x,y);
  if(expected<0||expected!=azW4HW(g,l->bc,x,y))return false;
  if(first<0)first=expected;else if(expected!=first)varied++;
  samples++;
 }
 return samples>=48&&varied>=16;
}
static int azW4SignedDelta(unsigned a,unsigned b,unsigned mask){
 unsigned d=(a-b)&mask;
 return d>(mask+1)/2?(int)d-(int)(mask+1):(int)d;
}
bool azWario4Prepare(struct GBA*g){
 azWario4Reset();
 if(!azW4Family(g)||!g->memory.wram||!g->memory.iwram||!g->video.vram)return false;
 const uint8_t *i=(const uint8_t*)g->memory.iwram,*e=(const uint8_t*)g->memory.wram;
 const uint16_t *io=g->memory.io;size_t n=g->memory.romSize;
 if((io[0]&0x0087)!=0)return false;
 /* func_806B49E copies the actual loaded tileset +0x14 pointer to
  * 0x030031F4. The game itself uses this pointer for VRAM map expansion.
  * No fixed ROM address, tileset count or region-specific header address. */
 unsigned table;
 if(!azW4Ptr(azW432(i+0x31f4),0x08000000,n,8,&table)||(table&1))return false;
 bool active=false;
 for(unsigned bg=0;bg<3;bg++){
  if(!(io[0]&(0x100<<bg))||(io[4+bg]&0xc0))continue;
  if(!(i[0x75+bg]&0x10))continue; /* game tests bit 4, not exact high nibble */
  unsigned base=0x54+8*bg,w=azW416(i+base+4),h=azW416(i+base+6),map;
  if(!w||!h||w>255||h>255||
     !azW4Ptr(azW432(i+base),0x02000000,0x40000,2u*w*h,&map)||(map&1))continue;
  /* BG1 is the persistent mutable room map. func_806B71C reads a
   * pointer from 0x02000000 + 4*room, then two u16 dimensions, then
   * the map; independently verify this live provenance. */
  if(bg==1){
   unsigned p;
   if(!azW4Ptr(azW432(e+4*i[0x24]),0x02000000,0x40000,4u+2u*w*h,&p)||
      p+4!=map||azW416(e+p)!=w||azW416(e+p+2)!=h)continue;
  }
  AZW4Layer l={map,table,w,h,io[4+bg],0,0,false};
  unsigned mx=(l.bc&0x4000)?511:255,my=(l.bc&0x8000)?511:255;
  unsigned hx=io[8+2*bg]&mx,hy=io[9+2*bg]&my;
  /* func_806C828: camera is quarter-pixels, then masked to 9-bit
   * hardware offsets and adjusted by shake. Use actual world camera,
   * not a guessed equivalent at every wrap. Verify software scroll
   * shadow against actual hardware; reject HBlank/raster mismatches. */
  int wx=azW416(i+0x1876+4*bg)/4,wy=azW416(i+0x1878+4*bg)/4;
  if((azW416(i+0xa8+4*bg)&mx)!=hx||(azW416(i+0xaa+4*bg)&my)!=hy)continue;
  int dx=azW4SignedDelta(hx,wx,mx),dy=azW4SignedDelta(hy,wy,my);
  if(dx<-16||dx>16||dy<-16||dy>16)continue;
  l.cx=wx+dx;l.cy=wy+dy;
  if(!azW4Match(g,&l,l.cx,l.cy))continue;
  l.valid=true;azW4L[bg]=l;active=true;
 }
 if(active)azW4Owner=g;
 return active;
}
bool azWario4Active(void){return azW4Owner!=NULL;}
int azWario4Index(unsigned bg,int x,int y,int sx,int sy){
 if(!azW4Owner||bg>=4||!azW4L[bg].valid)return -1;
 AZW4Layer*l=&azW4L[bg]; struct GBA*g=azW4Owner;
 unsigned mx=(l->bc&0x4000)?511:255,my=(l->bc&0x8000)?511:255;
 if(((sx-l->cx)&mx)||((sy-l->cy)&my))return -1;
 int wx=l->cx+x,wy=l->cy+y;
 if(wx<0||wy<0||wx>=(int)l->w*16||wy>=(int)l->h*16)return 0;
 int word=azW4Word(g,l,wx/8,wy/8); if(word<0)return -1;
 unsigned ch=((l->bc>>2)&3)*0x4000,pos=ch+(word&1023)*32;
 if(!azW4Bounds(0x10000,pos,32))return -1;
 unsigned px=wx&7,py=wy&7; if(word&0x400)px^=7;if(word&0x800)py^=7;
 unsigned n=(((uint8_t*)g->video.vram)[pos+py*4+px/2]>>(4*(px&1)))&15;
 return n?n+((unsigned)word>>12)*16:0;
}
#endif
