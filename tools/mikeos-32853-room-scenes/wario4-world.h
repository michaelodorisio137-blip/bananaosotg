#ifndef MIKEOS_WARIO4_WORLD_H
#define MIKEOS_WARIO4_WORLD_H
/* Wario Land 4 read-only room compositor.
 * There are two source-proven background formats:
 *  - mode bit 0x10: live decompressed 16x16 map cells, the shared
 *    tileset lookup from gUnk_30031F4[0], and mutable BG1 room storage.
 *  - mode bit 0x20 / BG3: complete 8x8 hardware tilemap, decoded by
 *    func_806BDF8 from two RLE byte planes. BG3 is loaded unconditionally
 *    from the current header by func_806B71C.
 * No streamed ring tile outside the native viewport is trusted. All
 * enabled planes qualify as a single room; if one cannot be proved the
 * dedicated provider declines. Original LCD, scroll, effects, sprites,
 * palette and emulated memory remain guest-owned.
 * Sources: lilDavid/warioland4 link.ld, func_806B410/71C/BB4C/BDF8,
 * func_806C828 and scrolling routines; WL4Editor Tileset.cpp.
 */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#define AZW4_WORD_COLS 42
#define AZW4_WORD_ROWS 32
#define AZW4_WORDS 4096
typedef struct {
 unsigned map,table,w,h,bc;
 int cx,cy;
 bool valid,complete,empty;
 /* Streamed planes cache only the tiles covering the *whole* 320x240
  * rectangle; complete tilemap planes keep decoded hardware order.
  * inside[] marks authored-room ownership independently of tile values. */
 int tx0,ty0;
 uint16_t words[AZW4_WORDS];
 uint8_t inside[AZW4_WORD_COLS*AZW4_WORD_ROWS];
} AZW4Layer;
static struct GBA *azW4Owner;
static AZW4Layer azW4L[4];
static uint16_t azW416(const uint8_t*p){return (unsigned)p[0]|(unsigned)p[1]<<8;}
static uint32_t azW432(const uint8_t*p){return azW416(p)|(uint32_t)azW416(p+2)<<16;}
static bool azW4Bounds(size_t n,unsigned p,size_t len){return p<=n&&len<=n-p;}
static bool azW4Ptr(uint32_t addr,unsigned base,size_t n,size_t len,unsigned*out){
 if(addr<base||!azW4Bounds(n,addr-base,len))return false;*out=addr-base;return true;
}
void azWario4Reset(void){
 azW4Owner=NULL;
 for(unsigned bg=0;bg<4;bg++)azW4L[bg].valid=false;
}
static bool azW4Family(struct GBA*g){
 return g&&g->memory.rom&&g->memory.romSize>=0xc0&&!memcmp((uint8_t*)g->memory.rom+0xac,"AWA",3);
}
static int azW4Word(struct GBA*g,const AZW4Layer*l,unsigned tx,unsigned ty){
 if(tx>=l->w*2||ty>=l->h*2)return -1;
 unsigned id=azW416((uint8_t*)g->memory.wram+l->map+2*((ty/2)*l->w+tx/2))&0x3fff;
 if(id>=0x300||!azW4Bounds(g->memory.romSize,l->table+id*8,8))return -1;
 return azW416((uint8_t*)g->memory.rom+l->table+id*8+2*((ty&1)*2+(tx&1)));
}
static unsigned azW4TileWidth(unsigned bc){return (bc&0x4000)?64:32;}
static unsigned azW4TileHeight(unsigned bc){return (bc&0x8000)?64:32;}
static unsigned azW4TileOffset(unsigned bc,int tx,int ty){
 unsigned tw=azW4TileWidth(bc),th=azW4TileHeight(bc);
 unsigned qx=tx&(tw-1),qy=ty&(th-1);
 return ((qx/32)+(qy/32)*(tw/32))*1024+(qy&31)*32+(qx&31);
}
static int azW4HW(struct GBA*g,unsigned bc,int tx,int ty){
 unsigned a=((bc>>8)&31)*2048+2*azW4TileOffset(bc,tx,ty);
 if(!azW4Bounds(0x10000,a,2))return -1;
 return azW416((const uint8_t*)g->video.vram+a);
}
static bool azW4GfxWord(unsigned bc,unsigned word){
 unsigned ch=((bc>>2)&3)*0x4000;
 return azW4Bounds(0x10000,ch+(word&1023)*32,32);
}
static bool azW4Match(struct GBA*g,const AZW4Layer*l,int cx,int cy,bool mainLayer){
 int left=cx<0?0:cx,top=cy<0?0:cy;
 int right=cx+239,bottom=cy+159;
 if(right>=(int)l->w*16)right=l->w*16-1;
 if(bottom>=(int)l->h*16)bottom=l->h*16-1;
 if(left>right||top>bottom)return false;
 unsigned varied=0,samples=0;int first=-1;
 for(int y=top/8;y<=bottom/8;y++)for(int x=left/8;x<=right/8;x++){
  int expected=azW4Word(g,l,x,y);
  if(expected<0||expected!=azW4HW(g,l->bc,x,y)||!azW4GfxWord(l->bc,expected))return false;
  if(first<0)first=expected;else if(expected!=first)varied++;
  samples++;
 }
 return samples>=48&&(!mainLayer||varied>=16);
}
static int azW4SignedDelta(unsigned a,unsigned b,unsigned mask){
 unsigned d=(a-b)&mask;
 return d>(mask+1)/2?(int)d-(int)(mask+1):(int)d;
}
static int azW4Floor8(int x){return x>=0?x/8:-((-x+7)/8);}
/* func_806BDF8: header 0/1/2/3 gives 0x800/1000/1000/2000
 * bytes. Each of two streams starts with the command-width selector
 * (1 byte if selector=1, otherwise a big-endian 16-bit length). High
 * length bit denotes a repeated byte, otherwise literal bytes. A zero
 * length terminates each byte plane. Decode neither past the ROM nor
 * past the expected word count; both planes must be exactly complete. */
static bool azW4RLEWords(const uint8_t*r,size_t n,unsigned pos,uint16_t*out,unsigned cap,unsigned*count){
 if(!azW4Bounds(n,pos,1))return false;
 unsigned sz=r[pos++];if(sz>3)return false;
 unsigned words=sz==0?1024:sz==3?4096:2048;
 if(words>cap)return false;
 memset(out,0,words*sizeof(*out));
 for(unsigned plane=0;plane<2;plane++){
  if(!azW4Bounds(n,pos,1))return false;
  unsigned method=r[pos++],wide=method!=1,done=0;
  for(;;){
   unsigned len;
   if(!azW4Bounds(n,pos,wide?2:1))return false;
   len=r[pos++];if(wide)len=(len<<8)|r[pos++];
   if(!len)break;
   unsigned repeat=len&(wide?0x8000:0x80);
   len&=wide?0x7fff:0x7f;
   /* Zero-length repeated token consumes a byte in the original routine;
    * reject it as malformed rather than trusting an unproductive stream. */
   if(!len||len>words-done||!azW4Bounds(n,pos,repeat?1:len))return false;
   for(unsigned j=0;j<len;j++)out[done+j]|=(uint16_t)r[pos+(repeat?0:j)]<<(plane*8);
   pos+=repeat?1:len;done+=len;
  }
  if(done!=words)return false;
 }
 *count=words;return true;
}
static bool azW4PrepareComplete(struct GBA*g,AZW4Layer*l,unsigned bg){
 const uint8_t*r=(const uint8_t*)g->memory.rom,*i=(const uint8_t*)g->memory.iwram;
 unsigned mode=i[0x75+bg],pos,words;
 unsigned tw=azW4TileWidth(l->bc),th=azW4TileHeight(l->bc),need=tw*th;
 bool defaultMap=bg!=3&&mode==0;
 if(bg!=3&&!defaultMap&&!(mode&0x20))return false;
 if(defaultMap){
  /* func_806BB4C's no-map16 path duplicates sUnk_858DA7C's full
   * 32x32 image into two hardware screen blocks. The address is
   * source-backed for the USA build; the full VRAM equality below
   * is mandatory even for that build, not just a matching header. */
  if(memcmp(r+0xac,"AWAE",4)||need!=2048)return false;
  pos=0x058da7c;
 }else if(!azW4Ptr(azW432(i+0x7c+bg*4),0x08000000,g->memory.romSize,1,&pos))return false;
 if(!azW4RLEWords(r,g->memory.romSize,pos,l->words,AZW4_WORDS,&words))return false;
 if(defaultMap){if(words<1024)return false;memcpy(l->words+1024,l->words,1024*sizeof(uint16_t));words=2048;}
 if(words!=need)return false;
 unsigned base=((l->bc>>8)&31)*2048;
 if(!azW4Bounds(0x10000,base,2*words))return false;
 for(unsigned j=0;j<words;j++)
  if(l->words[j]!=azW416((const uint8_t*)g->video.vram+base+2*j)||!azW4GfxWord(l->bc,l->words[j]))return false;
 l->complete=true;l->w=tw;l->h=th;l->valid=true;return true;
}
static bool azW4PrepareStream(struct GBA*g,AZW4Layer*l,unsigned bg,unsigned table){
 const uint8_t *i=(const uint8_t*)g->memory.iwram,*e=(const uint8_t*)g->memory.wram;
 const uint16_t *io=g->memory.io;
 unsigned base=0x54+8*bg,w=azW416(i+base+4),h=azW416(i+base+6),map;
 if(!w||!h||w>255||h>255||
    !azW4Ptr(azW432(i+base),0x02000000,0x40000,2u*w*h,&map)||(map&1))return false;
 if(bg==1){
  unsigned p;
  if(!azW4Ptr(azW432(e+4*i[0x24]),0x02000000,0x40000,4u+2u*w*h,&p)||
     p+4!=map||azW416(e+p)!=w||azW416(e+p+2)!=h)return false;
 }else{
  /* func_806B71C names each physical scratch allocation. Neither
   * one may borrow an adjacent plane's storage; fail closed. */
  unsigned expected=bg==0?0x1c840:0x1a040;
  if(map!=expected||2u*w*h>0x2800)return false;
 }
 l->map=map;l->table=table;l->w=w;l->h=h;
 unsigned mx=(l->bc&0x4000)?511:255,my=(l->bc&0x8000)?511:255;
 unsigned hx=io[8+2*bg]&mx,hy=io[9+2*bg]&my;
 int wx=azW416(i+0x1876+4*bg)/4,wy=azW416(i+0x1878+4*bg)/4;
 /* func_806C828 includes BG0's independent scroll phase before
  * adding hardware shake. The unwrapped phase is checked against
  * the decoded map and exact native words, never guessed from VRAM. */
 if(bg==0)wx+=azW416(i+0x321a);
 if((azW416(i+0xa8+4*bg)&mx)!=hx||(azW416(i+0xaa+4*bg)&my)!=hy)return false;
 int dx=azW4SignedDelta(hx,wx,mx),dy=azW4SignedDelta(hy,wy,my);
 if(dx<-16||dx>16||dy<-16||dy>16)return false;
 l->cx=wx+dx;l->cy=wy+dy;
 if(!azW4Match(g,l,l->cx,l->cy,bg==1))return false;
 /* Whole target canvas, including corners, is qualified and cached
  * once. Invalid cells inside the room invalidate the whole provider,
  * rather than leaving arbitrary VRAM patches in a claimed scene. */
 l->tx0=azW4Floor8(l->cx-40);l->ty0=azW4Floor8(l->cy-40);
 for(unsigned y=0;y<AZW4_WORD_ROWS;y++)for(unsigned x=0;x<AZW4_WORD_COLS;x++){
  unsigned q=y*AZW4_WORD_COLS+x;
  int tx=l->tx0+(int)x,ty=l->ty0+(int)y;
  l->inside[q]=tx>=0&&ty>=0&&tx<(int)w*2&&ty<(int)h*2;
  if(!l->inside[q])continue;
  int word=azW4Word(g,l,tx,ty);
  if(word<0||!azW4GfxWord(l->bc,word)){
   /* Extra cache column/row must not make a legitimate exact
    * canvas fail because a never-displayed tile is malformed. */
   if(tx*8<=l->cx+279&&ty*8<=l->cy+199)return false;
   l->inside[q]=false;continue;
  }
  l->words[q]=(uint16_t)word;
 }
 l->complete=false;l->valid=true;return true;
}
bool azWario4Prepare(struct GBA*g){
 azWario4Reset();
 if(!azW4Family(g)||!g->memory.wram||!g->memory.iwram||!g->video.vram)return false;
 const uint8_t*i=(const uint8_t*)g->memory.iwram;
 const uint16_t*io=g->memory.io;
 if((io[0]&0x0087)!=0||!(io[0]&0x0200)||!(i[0x76]&0x10))return false;
 unsigned table;
 if(!azW4Ptr(azW432(i+0x31f4),0x08000000,g->memory.romSize,8,&table)||(table&1))return false;
 for(unsigned bg=0;bg<4;bg++){
  AZW4Layer*l=&azW4L[bg];
  /* Disabled at snapshot: mark an explicitly empty exterior plane.
   * If a later scanline enables it before the next proven room,
   * the existing title-mask router still cannot use a stale ring. */
  l->empty=!(io[0]&(0x100<<bg));
  if(l->empty){l->valid=true;continue;}
  l->bc=io[4+bg];l->complete=false;
  /* 4bpp normal text planes only; no mosaic unless its actual
   * hardware BG mosaic width/height is 1. */
  if((l->bc&0x80)||((l->bc&0x40)&&(io[0x4c/2]&0xff)))goto fail;
  bool stream=bg!=3&&(i[0x75+bg]&0x10);
  if(!(stream?azW4PrepareStream(g,l,bg,table):azW4PrepareComplete(g,l,bg)))goto fail;
 }
 azW4Owner=g;return true;
fail:
 azWario4Reset();return false;
}
bool azWario4Active(void){return azW4Owner!=NULL;}
int azWario4Index(unsigned bg,int x,int y,int sx,int sy){
 if(!azW4Owner||bg>=4||!azW4L[bg].valid)return -1;
 AZW4Layer*l=&azW4L[bg];struct GBA*g=azW4Owner;
 if(l->empty)return x>=0&&x<240&&y>=0&&y<160?-1:0;
 int wx,wy;unsigned word;
 if(l->complete){
  /* Complete planes have proven, game-authored repeat geometry.
   * Use the renderer's actual scroll latch: legitimate parallax
   * changes do not borrow any unrelated streamed ring cells. */
  wx=(x+sx)&(l->w*8-1);wy=(y+sy)&(l->h*8-1);
  word=l->words[azW4TileOffset(l->bc,wx/8,wy/8)];
 }else{
  unsigned mx=(l->bc&0x4000)?511:255,my=(l->bc&0x8000)?511:255;
  /* Once a streamed scene is admitted, do not return -1 for
   * mismatched scanline state and accidentally resurrect raw
   * VRAM checkerboards. A displaced unsupported row is empty. */
  if(((sx-l->cx)&mx)||((sy-l->cy)&my))return x>=0&&x<240&&y>=0&&y<160?-1:0;
  wx=l->cx+x;wy=l->cy+y;
  if(wx<0||wy<0||wx>=(int)l->w*16||wy>=(int)l->h*16)return 0;
  int tx=wx/8-l->tx0,ty=wy/8-l->ty0;
  if(tx<0||ty<0||tx>=AZW4_WORD_COLS||ty>=AZW4_WORD_ROWS)return 0;
  unsigned q=(unsigned)ty*AZW4_WORD_COLS+(unsigned)tx;
  if(!l->inside[q])return 0;
  word=l->words[q];
 }
 unsigned ch=((l->bc>>2)&3)*0x4000,pos=ch+(word&1023)*32;
 if(!azW4Bounds(0x10000,pos,32))return 0;
 unsigned px=wx&7,py=wy&7;if(word&0x400)px^=7;if(word&0x800)py^=7;
 unsigned n=(((uint8_t*)g->video.vram)[pos+py*4+px/2]>>(4*(px&1)))&15;
 return n?n+(word>>12)*16:0;
}
#endif
