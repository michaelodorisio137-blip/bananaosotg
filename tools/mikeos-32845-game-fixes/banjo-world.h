#ifndef MIKEOS_BANJO_WORLD_H
#define MIKEOS_BANJO_WORLD_H
/* Rare Banjo-Kazooie Grunty's Revenge streamed room maps, publicly documented
 * RoomHeader (bkgr/include/common.h) and room.c 32x32-pixel metatiles. Keep
 * guest memory and native raster untouched. Confirm every visible hardware
 * tile and character against the live room's ROM data and camera motion.
 * Raw, GBA LZ77, 4/8-bit Huffman and declared animation frames supported. */
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <mgba/internal/gba/gba.h>
typedef struct {unsigned off,w,h,nb;unsigned map[4],mt[4],nm[4],gfx[2],nt[2],an[2],anPtr[2],staticMask,bankMask,comp;bool valid[2];} BJRoom;
typedef struct{int x,y;unsigned bc,count;bool moved,active;} BJCam;
static struct GBA *bjOwner;
static const uint8_t*bjRom;
static size_t bjSize;
static BJRoom bjRoom;
static BJCam bjCam[4];
static uint8_t bjGraphics[2][32768],bjTileProof[4][1024];
static unsigned bjWait;
static bool bjReady[2];
static unsigned bj16(const uint8_t*p){return p[0]|(unsigned)p[1]<<8;}
static uint32_t bj32(const uint8_t*p){return bj16(p)|(uint32_t)bj16(p+2)<<16;}
static bool bjBound(size_t n,size_t p,size_t k){return p<=n&&k<=n-p;}
static bool bjPtr(const uint8_t*p,unsigned*out){uint32_t a=bj32(p);if(a<0x08000000||!bjBound(bjSize,a-0x08000000,1))return false;*out=a-0x08000000;return true;}
static bool bjLz(const uint8_t*r,size_t n,unsigned pos,uint8_t*out,unsigned want){
 if(!bjBound(n,pos,4)||r[pos]!=0x10||(bj32(r+pos)>>8)!=want)return false;
 pos+=4;unsigned written=0;
 while(written<want){if(!bjBound(n,pos,1))return false;unsigned flags=r[pos++];
  for(unsigned k=0;k<8&&written<want;k++)if(flags&(128>>k)){
   if(!bjBound(n,pos,2))return false;unsigned len=(r[pos]>>4)+3,dist=((r[pos]&15)<<8|r[pos+1])+1;pos+=2;
   if(dist>written||len>want-written)return false;
   while(len--){out[written]=out[written-dist];written++;}
  }else{if(!bjBound(n,pos,1))return false;out[written++]=r[pos++];}
 }
 return true;
}
/* GBA Huffman stream: tree nodes use relative child offsets; output
 * symbols are packed least significant first. Bound every tree/bit read. */
static bool bjHuff(const uint8_t*r,size_t n,unsigned p,uint8_t*out,unsigned want){
 if((p&3)||!bjBound(n,p,5)||((r[p]&0xf0)!=0x20)||(bj32(r+p)>>8)!=want)return false;
 unsigned bits=r[p]&15;if(bits!=4&&bits!=8)return false;
 unsigned root=p+5,len=r[p+4]*2+1,end=root+len,src=end,node=root;
 if(!bjBound(n,root,len))return false;
 unsigned used=0,shift=0,value=0,depth=0;
 while(used<want){
  if(!bjBound(n,src,4))return false;uint32_t stream=bj32(r+src);src+=4;
  for(unsigned k=0;k<32&&used<want;k++){
   unsigned side=stream>>(31-k)&1;if(node<root||node>=end||++depth>256)return false;
   unsigned code=r[node],child=(node&~1u)+(code&63)*2+2+side;
   if(child<root||child>=end)return false;
   if(code&(side?0x40:0x80)){
    value|=(r[child]&((1u<<bits)-1))<<shift;shift+=bits;
    if(shift==8){out[used++]=value;value=shift=0;}
    node=root;depth=0;
   }else node=child;
  }
 }
 return true;
}
static bool bjHeader(const uint8_t*e,unsigned off,BJRoom*out){
 if(!bjBound(0x40000,off,100))return false;const uint8_t*p=e+off;BJRoom t={0};t.off=off;t.nb=bj16(p+8);t.w=bj16(p+10);t.h=bj16(p+12);t.comp=p[15];
 if(!t.nb||t.nb>4||t.w<8||t.w>256||t.h<5||t.h>128||t.comp>2)return false;
 unsigned pal;if(!bjPtr(p+24,&pal)||!bjBound(bjSize,pal,512))return false;
 unsigned mt[2],nm[2];
 for(unsigned b=0;b<2;b++){t.nt[b]=bj16(p+4*b);nm[b]=bj16(p+4*b+2);
  t.valid[b]=t.nt[b]&&t.nt[b]<=1024&&nm[b]&&nm[b]<=16384&&bjPtr(p+28+8*b,&t.gfx[b])&&bjPtr(p+32+8*b,&mt[b]);
  if(t.valid[b]&&bj32(p+44+4*b)){
   if(!bjPtr(p+44+4*b,&t.anPtr[b])||!bjBound(bjSize,t.anPtr[b],4))t.valid[b]=false;
   else {t.an[b]=bj32(bjRom+t.anPtr[b]);if(!t.an[b]||t.an[b]>255||t.an[b]+t.nt[b]>1024||!bjBound(bjSize,t.anPtr[b]+4,t.an[b]*8))t.valid[b]=false;
    else for(unsigned j=0;j<t.an[b];j++){unsigned ptr,frames=bj16(bjRom+t.anPtr[b]+4+j*8);if(!frames||frames>255||!bjPtr(bjRom+t.anPtr[b]+8+j*8,&ptr)||!bjBound(bjSize,ptr,frames*32)){t.valid[b]=false;break;}}
   }
  }
  if(t.valid[b]&&!bjBound(bjSize,mt[b],(size_t)nm[b]*32))t.valid[b]=false;
 }
 bool any=false;
 for(unsigned i=0;i<t.nb;i++){
  if(p[20+i]>1||p[92+i]>1||p[96+i]>1)return false;
  if(p[92+i]){t.staticMask|=1u<<i;continue;}
  unsigned b=p[20+i];if(!t.valid[b])continue;
  if(!bjPtr(p+76+4*i,&t.map[i])||!bjBound(bjSize,t.map[i],2u*t.w*t.h))return false;
  if(b)t.bankMask|=1u<<i;t.mt[i]=mt[b];t.nm[i]=nm[b];
  for(unsigned j=0;j<t.w*t.h;j++)if(bj16(bjRom+t.map[i]+2*j)>=t.nm[i])return false;
  any=true;
 }
 if(!any)return false;*out=t;return true;
}
static unsigned bjRaw(const BJRoom*t,unsigned bg,unsigned x,unsigned y){
 if(x>=t->w*4||y>=t->h*4||!t->nm[bg])return 0x10000;
 unsigned id=bj16(bjRom+t->map[bg]+2*(y/4*t->w+x/4));
 return bj16(bjRom+t->mt[bg]+2*(id*16+(y&3)*4+(x&3)));
}
static bool bjChar(const BJRoom*t,unsigned b,unsigned tile,const uint8_t*live){
 if(!bjReady[b]||tile>=t->nt[b]+t->an[b])return false;
 if(tile>=t->an[b])return !memcmp(bjGraphics[b]+(tile-t->an[b])*32,live,32);
 unsigned idx=t->anPtr[b]+4+tile*8,frames=bj16(bjRom+idx),ptr;
 if(!bjPtr(bjRom+idx+4,&ptr))return false;
 for(unsigned f=0;f<frames;f++)if(!memcmp(bjRom+ptr+32*f,live,32))return true;
 return false;
}
static bool bjMatch(struct GBA*g,const BJRoom*t,unsigned bg,unsigned bc,int cx,int cy){
 if(cx<0||cy<0||cx+239>=(int)t->w*32||cy+159>=(int)t->h*32)return false;
 const uint8_t*v=(const uint8_t*)g->video.vram;unsigned sc=(bc>>8&31)*2048,ch=(bc>>2&3)*16384,b=t->bankMask>>bg&1;
 unsigned seen[32]={0},unique=0,samples=0;
 for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=cx/8;x<=(cx+239)/8;x++){
  unsigned raw=bjRaw(t,bg,x,y),tile=raw&1023;
  if(raw!=bj16(v+sc+2*((y&31)*32+(x&31)))||tile>=t->nt[b]+t->an[b]||!bjBound(65536,ch+tile*32,32))return false;
  if(!(seen[tile/32]&(1u<<(tile%32)))){seen[tile/32]|=1u<<(tile%32);
   if(!bjChar(t,b,tile,v+ch+tile*32))return false;unique+=tile!=0;}
  samples+=tile!=0;
 }
 return unique>=8&&samples>=32;
}
static void bjReset(void){bjOwner=NULL;bjRom=NULL;bjSize=bjWait=0;memset(bjReady,0,sizeof bjReady);memset(&bjRoom,0,sizeof bjRoom);memset(bjCam,0,sizeof bjCam);}
static bool bjPrepare(struct GBA*g){
 const uint8_t*r=g?(const uint8_t*)g->memory.rom:NULL;size_t n=g?g->memory.romSize:0;
 if(bjOwner!=g||bjRom!=r||bjSize!=n){bjReset();bjOwner=g;bjRom=r;bjSize=n;}
 for(unsigned i=0;i<4;i++)bjCam[i].active=false;
 if(!r||n<0xc0||memcmp(r+0xa0,"BANJO",5)||!g->memory.wram||!g->video.vram)return false;
 const uint16_t*io=g->memory.io;const uint8_t*e=(const uint8_t*)g->memory.wram;
 if((io[0]&0xe087)!=0)return false;
 BJRoom t={0};bool found=bjRoom.nb&&bjHeader(e,bjRoom.off,&t);
 if(!found){if(bjWait){bjWait--;return false;}unsigned hits=0;
  for(unsigned p=0;p+100<=0x40000;p+=4)if(bjHeader(e,p,&t)){if(++hits>1)break;bjRoom=t;}
  if(hits!=1){bjWait=29;memset(&bjRoom,0,sizeof bjRoom);return false;}t=bjRoom;memset(bjCam,0,sizeof bjCam);bjRoom.nb=0;
 }
 if(memcmp(&t,&bjRoom,sizeof t)){
  memset(bjCam,0,sizeof bjCam);bjRoom=t;
  memset(bjReady,0,sizeof bjReady);
  for(unsigned b=0;b<2;b++)if(t.valid[b]){unsigned size=t.nt[b]*32;
   if(t.comp==0){if(bjBound(n,t.gfx[b],size)){memcpy(bjGraphics[b],r+t.gfx[b],size);bjReady[b]=true;}}
   else if(t.comp==1)bjReady[b]=bjLz(r,n,t.gfx[b],bjGraphics[b],size);
   else bjReady[b]=bjHuff(r,n,t.gfx[b],bjGraphics[b],size);
  }
 }
 /* Fast path for documented US camera symbols, still require full native
  * matching, else test all scroll-congruent positions independently. */
 memset(bjTileProof,0,sizeof bjTileProof);bool any=false;
 for(unsigned bg=0;bg<bjRoom.nb;bg++){
  BJCam*c=&bjCam[bg];unsigned bc=io[4+bg],b=bjRoom.bankMask>>bg&1;
  if(!bjReady[b]||!bjRoom.valid[b]||!bjRoom.nm[bg]||!(io[0]&(0x100<<bg))||(bc&0xc0c0)||((bc>>2)&3)!=2*b){
   memset(c,0,sizeof *c);continue;
  }
  int sx=io[8+2*bg]&255,sy=io[9+2*bg]&255,x=(int16_t)bj16(e+0x1468),y=(int16_t)bj16(e+0x146a);
  bool ok=((x-sx)&255)==0&&((y-sy)&255)==0&&bjMatch(g,&bjRoom,bg,bc,x,y);
  if(!ok){unsigned hits=0;
   for(int yy=sy;yy+159<(int)bjRoom.h*32&&hits<2;yy+=256)for(int xx=sx;xx+239<(int)bjRoom.w*32&&hits<2;xx+=256)
    if(bjMatch(g,&bjRoom,bg,bc,xx,yy)){x=xx;y=yy;hits++;}
   ok=hits==1;
  }
  if(!ok){memset(c,0,sizeof *c);continue;}
  if(c->count&&c->bc==bc&&abs(c->x-x)<=32&&abs(c->y-y)<=32)c->moved|=c->x!=x||c->y!=y;
  else {c->count=0;c->moved=false;}
  c->bc=bc;c->x=x;c->y=y;if(c->count<3)c->count++;c->active=c->count>=3&&c->moved;any|=c->active;
 }
 return any;
}
bool azBanjoWorldActive(void){for(unsigned i=0;i<4;i++)if(bjCam[i].active)return true;return false;}
bool azBanjoWorldCamera(unsigned bg,int*x,int*y){if(bg>=4||!bjCam[bg].active||!x||!y)return false;*x=bjCam[bg].x;*y=bjCam[bg].y;return true;}
int azBanjoWorldIndex(unsigned bg,int x,int y,int sx,int sy){
 if(bg>=4||!bjCam[bg].active)return -1;BJCam*c=&bjCam[bg];
 if(((sx-c->x)&255)||((sy-c->y)&255))return -1;
 int wx=c->x+x,wy=c->y+y;if(wx<0||wy<0||wx>=(int)bjRoom.w*32||wy>=(int)bjRoom.h*32)return 0;
 unsigned raw=bjRaw(&bjRoom,bg,wx/8,wy/8),tile=raw&1023,b=bjRoom.bankMask>>bg&1,pos=2*b*16384+tile*32;
 if(tile>=bjRoom.nt[b]+bjRoom.an[b]||!bjBound(65536,pos,32))return -1;
 const uint8_t*v=(const uint8_t*)bjOwner->video.vram;
 if(!bjTileProof[bg][tile])bjTileProof[bg][tile]=bjChar(&bjRoom,b,tile,v+pos)?1:2;
 if(bjTileProof[bg][tile]!=1)return -1;
 unsigned px=(wx&7)^((raw&1024)?7:0),py=(wy&7)^((raw&2048)?7:0);
 unsigned n=(v[pos+py*4+px/2]>>(4*(px&1)))&15;
 return n?((raw>>12)*16+n):0;
}
#endif
