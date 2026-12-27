#ifndef MIKEOS_DKC_CATALOG_WORLD_H
#define MIKEOS_DKC_CATALOG_WORLD_H
/* Title-specific 24x24 scene maps, read only. Decode cartridge-owned maps;
 * match actual native tiles and attributes before selecting a room. No
 * guest writes. Unsupported compression and ambiguous maps fail closed. */
#include "dkc-catalog.h"
#include "dk_internal.h"
typedef struct {uint8_t *pixels,*raw;size_t pn,rn;unsigned n;bool tried;} DKDecodedArc;
typedef struct {uint8_t *map;size_t len;unsigned w,h;bool tried;} DKDecodedRoom;
typedef struct {unsigned room,bg,bc,sw,sh;int x,y;} DKProof;
static DKDecodedArc dka[32];
static DKDecodedRoom dkr[256];
static struct GBA *dkOwner;
static const DKArc *dkArcs;
static const DKRoom *dkRooms;
static DKArc dkEuArcs[sizeof dkArc1/sizeof *dkArc1];
static DKRoom dkEuRooms[sizeof dkRoom1/sizeof *dkRoom1];
static unsigned dkNArc,dkNRoom,dkTitle,dkWait,dkConfirm,dkWarm;
static size_t dkHeap;
static bool dkActive,dkMotion;
static DKProof dkProof;
static unsigned dk16(const uint8_t*p){return p[0]|p[1]<<8;}
static bool dkBound(size_t n,size_t o,size_t k){return o<=n&&k<=n-o;}
/* GBA standard LZ77, RLE and 8/4-bit tree Huffman. All input/output bounded.
 * DKC inline Huffman variants 50/60 are intentionally declined. */
static uint8_t *dkDecode(const uint8_t*r,size_t z,unsigned p,unsigned rawSize,unsigned kind,size_t*out){
 *out=0;if(!kind){if(!rawSize||rawSize>0x80000||!dkBound(z,p,rawSize))return NULL;uint8_t*b=malloc(rawSize);if(b){memcpy(b,r+p,rawSize);*out=rawSize;}return b;}
 if(!dkBound(z,p,4))return NULL;unsigned tag=r[p],n=r[p+1]|r[p+2]<<8|r[p+3]<<16;
 if(!n||n>0x80000)return NULL;
 if(tag==0x50||tag==0x60){
   uint8_t*d=malloc(n);if(!d)return NULL;
   struct COMPRESSOR c={0};c.in.data=(uint8_t*)r+p;c.in.length=z-p;c.out.data=d;c.out.limit=n;
   int rc=tag==0x50?gbahuff50_decompress(&c):gbahuff60_decompress(&c);
   if(rc||c.out.pos!=n){free(d);return NULL;}*out=n;return d;
 }
 if(tag!=0x10&&tag!=0x30&&tag!=0x28&&tag!=0x24)return NULL;
 uint8_t*d=malloc(n);if(!d)return NULL;unsigned w=0;p+=4;
 if(tag==0x10){while(w<n){if(p>=z)goto bad;unsigned flags=r[p++];for(unsigned i=0;i<8&&w<n;i++){
  if(flags&(0x80>>i)){if(!dkBound(z,p,2))goto bad;unsigned a=r[p++],b=r[p++],dist=((a&15)<<8|b)+1,c=(a>>4)+3;if(dist>w)goto bad;while(c--&&w<n){d[w]=d[w-dist];w++;}}
  else {if(p>=z)goto bad;d[w++]=r[p++];}
 }}}
 else if(tag==0x30){while(w<n){if(p>=z)goto bad;unsigned f=r[p++],c=(f&127)+((f&128)?3:1);if(f&128){if(p>=z)goto bad;unsigned b=r[p++];while(c--&&w<n)d[w++]=b;}else{if(!dkBound(z,p,c))goto bad;while(c--&&w<n)d[w++]=r[p++];}}}
 else {if(p>=z)goto bad;unsigned size=2*r[p]+1,base=p+1,treeend=base+size,node=base,bits=0,acc=0,depth=0;
  if(!dkBound(z,base,size))goto bad;p=treeend;
  while(w<n){if(!dkBound(z,p,4))goto bad;uint32_t s=(uint32_t)r[p]|(uint32_t)r[p+1]<<8|(uint32_t)r[p+2]<<16|(uint32_t)r[p+3]<<24;p+=4;
   for(unsigned k=0;k<32&&w<n;k++,s<<=1){
    if(node<base||node>=treeend||++depth>256)goto bad;unsigned right=s>>31,entry=r[node],next=(node&~1u)+2*(entry&63)+2+right;
    if(next<base||next>=treeend)goto bad;
    if(entry&(right?64:128)){unsigned b=r[next];if(tag==0x28)d[w++]=b;else{acc|=(b&15)<<bits;bits+=4;if(bits==8){d[w++]=acc;bits=acc=0;}}node=base;depth=0;}else node=next;
   }
  }
 }
 *out=n;return d;
bad:free(d);return NULL;
}
static void dkCatalogClose(void){for(unsigned i=0;i<32;i++){free(dka[i].pixels);free(dka[i].raw);}for(unsigned i=0;i<256;i++)free(dkr[i].map);memset(dka,0,sizeof dka);memset(dkr,0,sizeof dkr);dkOwner=NULL;dkArcs=NULL;dkRooms=NULL;dkTitle=dkNArc=dkNRoom=dkWait=dkConfirm=dkWarm=0;dkHeap=0;dkActive=dkMotion=false;}
static void dkCatalogInit(struct GBA*g){dkCatalogClose();if(!g||!g->memory.rom||g->memory.romSize<0xc0)return;
 const uint8_t*r=(const uint8_t*)g->memory.rom;
 if(!memcmp(r+0xac,"A5N",3)){dkTitle=1;dkArcs=dkArc1;dkNArc=sizeof dkArc1/sizeof *dkArc1;dkRooms=dkRoom1;dkNRoom=sizeof dkRoom1/sizeof *dkRoom1;}
 else if(!memcmp(r+0xac,"BD2",3)||!memcmp(r+0xac,"B2D",3)){dkTitle=2;dkArcs=dkArc2;dkNArc=sizeof dkArc2/sizeof *dkArc2;dkRooms=dkRoom2;dkNRoom=sizeof dkRoom2/sizeof *dkRoom2;}
 else if(!memcmp(r+0xac,"BDQ",3)){dkTitle=3;dkArcs=dkArc3;dkNArc=sizeof dkArc3/sizeof *dkArc3;dkRooms=dkRoom3;dkNRoom=sizeof dkRoom3/sizeof *dkRoom3;}
 /* European revision 0 uses relocated tile/room streams. The live tile
    * proof still gates output; this only supplies the correct addresses. */
   if(dkTitle==1&&!memcmp(r+0xac,"A5NP",4)&&r[0xbc]==0){
     memcpy(dkEuArcs,dkArc1,sizeof dkEuArcs);memcpy(dkEuRooms,dkRoom1,sizeof dkEuRooms);
     for(unsigned i=0;i<dkNArc;i++){dkEuArcs[i].bp+=17976;dkEuArcs[i].raw+=17968;}
     for(unsigned i=0;i<dkNRoom;i++)dkEuRooms[i].lay+=17968;
     dkArcs=dkEuArcs;dkRooms=dkEuRooms;
   }
   if(dkTitle&&dkNArc<=32&&dkNRoom<=256)dkOwner=g;else dkCatalogClose();
}
static bool dkLoadArc(unsigned a){
 DKDecodedArc*d=&dka[a];if(d->tried)return d->pixels&&d->raw;d->tried=true;
 const uint8_t*r=(const uint8_t*)dkOwner->memory.rom;size_t z=dkOwner->memory.romSize;const DKArc*p=&dkArcs[a];
 d->pixels=dkDecode(r,z,p->bp,p->bpSize,p->bpType,&d->pn);d->raw=dkDecode(r,z,p->raw,p->rawSize,p->rawType,&d->rn);
 if(!d->pixels||!d->raw||d->pn<32||d->rn<2)goto bad;
 d->n=dk16(d->raw)&0x3fff;
 if(!d->n||d->n>4096||!dkBound(d->rn,2,(p->rawSplit?18u:27u)*d->n)||d->pn+d->rn>12*1024*1024-dkHeap)goto bad;
 dkHeap+=d->pn+d->rn;return true;
bad:free(d->pixels);free(d->raw);d->pixels=d->raw=NULL;return false;
}
static unsigned dkRoomId(unsigned i,unsigned cell){
 const DKDecodedRoom*d=&dkr[i];return dkArcs[dkRooms[i].arc].laySplit?d->map[4+cell]:dk16(d->map+4+2*cell);
}
static bool dkLoadRoom(unsigned i){
 DKDecodedRoom*d=&dkr[i];if(d->tried)return d->map!=NULL;d->tried=true;
 const DKRoom*p=&dkRooms[i];if(p->arc>=dkNArc||!dkLoadArc(p->arc))return false;
 d->map=dkDecode((const uint8_t*)dkOwner->memory.rom,dkOwner->memory.romSize,p->lay,p->laySize,p->layType,&d->len);
 if(!d->map||d->len<4)goto bad;
 d->w=dk16(d->map);d->h=dk16(d->map+2);
 if(!d->w||!d->h||d->w>1024||d->h>1024||d->w*d->h>0x20000||!dkBound(d->len,4,d->w*d->h*(dkArcs[p->arc].laySplit?1u:2u)))goto bad;
 for(unsigned n=0;n<d->w*d->h;n++)if(dkRoomId(i,n)>=dka[p->arc].n)goto bad;
 if(d->len>12*1024*1024-dkHeap)goto bad;dkHeap+=d->len;return true;
bad:free(d->map);d->map=NULL;return false;
}
static bool dkMeta(unsigned i,int x,int y,unsigned*tile,unsigned*attr){
 const DKDecodedRoom*d=&dkr[i];unsigned a=dkRooms[i].arc;const DKDecodedArc*t=&dka[a];const DKArc*p=&dkArcs[a];
 if(x<0||y<0||x>=(int)d->w*24||y>=(int)d->h*24)return false;
 unsigned j=dkRoomId(i,((unsigned)y/24)*d->w+(unsigned)x/24)*9+((unsigned)y/8%3)*3+(unsigned)x/8%3;
 unsigned word=dk16(t->raw+2+2*j);*tile=p->rawSplit?word&1023:word;*attr=p->rawSplit?(word>>8)&0xfc:t->raw[2+18*t->n+j]&0xfc;
 return dkBound(t->pn,*tile*32,32);
}
static unsigned dkVRWord(DKProof p,int x,int y){
 const uint8_t*v=(const uint8_t*)dkOwner->video.vram;unsigned qx=((unsigned)x&(p.sw-1))/8,qy=((unsigned)y&(p.sh-1))/8;
 unsigned o=((p.bc>>8)&31)*2048+((qy/32)*(p.sw/256)+qx/32)*2048+2*((qy%32)*32+qx%32);return dk16(v+o);
}
static bool dkCompare(DKProof p,int x,int y,int sx,int sy,bool *nonzero){
 const uint8_t*v=(const uint8_t*)dkOwner->video.vram;const DKDecodedArc*t=&dka[dkRooms[p.room].arc];unsigned tile,attr;
 if(!dkMeta(p.room,p.x+x,p.y+y,&tile,&attr))return false;
 unsigned h=dkVRWord(p,sx+x,sy+y),o=((p.bc>>2)&3)*0x4000+(h&1023)*32;
 if(!dkBound(0x10000,o,32))return false;const uint8_t*b=v+o,*a=t->pixels+tile*32;
 if(memcmp(a,b,32))return false;static const uint8_t zero[32]={0};*nonzero=memcmp(a,zero,32)!=0;
 return !*nonzero||((h>>8)&0xfc)==attr;
}
static bool dkMatch(DKProof p,int sx,int sy){
 const DKDecodedRoom*d=&dkr[p.room];if(p.x<0||p.y<0||p.x+239>=(int)d->w*24||p.y+159>=(int)d->h*24)return false;
 bool n;unsigned valid=0;
 for(int y=0;y<160;y+=39)for(int x=0;x<240;x+=47)if(!dkCompare(p,x,y,sx,sy,&n))return false;
 for(int y=0;y<160;y+=y?8:8-(sy&7))for(int x=0;x<240;x+=x?8:8-(sx&7)){if(!dkCompare(p,x,y,sx,sy,&n))return false;valid+=n;}
 return valid>=100;
}
static bool dkGeom(unsigned bg,DKProof*p,int*sx,int*sy){
 const uint16_t*io=dkOwner->memory.io;unsigned mode=io[0]&7;
 if(bg>=4||mode>1||(mode==1&&bg>=2)||!(io[0]&(0x100<<bg))||(io[0]&0x80))return false;
 unsigned bc=io[4+bg];if(bc&0x80||((bc&0x40)&&(io[0x4c/2]&255)))return false;
 p->bg=bg;p->bc=bc;p->sw=(bc&0x4000)?512:256;p->sh=(bc&0x8000)?512:256;
 if(((bc>>8)&31)*2048+p->sw*p->sh/32>65536)return false;
 *sx=io[8+2*bg]&(p->sw-1);*sy=io[9+2*bg]&(p->sh-1);return true;
}
static int dkDelta(unsigned s,int p,unsigned size){return (int)(((s-p)+size/2)&(size-1))-(int)(size/2);}
static bool dkCatalogPrepare(void){
 dkActive=false;if(!dkOwner)return false;
 /* Bound first-use decompression over frames instead of blocking gameplay.
  * Keep previous catalog entries; title/revision changes clear the cache. */
 if(dkWarm<dkNRoom){DKProof q={0};int sx,sy;bool text=false;
  for(unsigned bg=0;bg<4;bg++)if(dkGeom(bg,&q,&sx,&sy)){text=true;break;}
  if(!text)return false;
  for(unsigned c=0;c<8&&dkWarm<dkNRoom;c++)dkLoadRoom(dkWarm++);
  if(dkWarm<dkNRoom)return false;
 }
 if(dkConfirm){
  DKProof p=dkProof;int sx,sy;
  if(dkGeom(p.bg,&p,&sx,&sy)&&p.bc==dkProof.bc){
   int dx=dkDelta(sx,p.x,p.sw),dy=dkDelta(sy,p.y,p.sh);
   if(abs(dx)<=32&&abs(dy)<=32){p.x+=dx;p.y+=dy;
    if(dkMatch(p,sx,sy)){dkProof=p;dkMotion|=dx||dy;if(dkConfirm<3)dkConfirm++;dkActive=dkConfirm>=3&&dkMotion;return dkActive;}
   }
  }
  dkConfirm=0;dkMotion=false;dkWait=20;
 }
 if(dkWait){--dkWait;return false;}
 /* The known DKC1 live camera makes this a cheap bounded catalog scan.
  * For 2/3, candidate camera locations can be congruent to the scroll
  * register; cap work and decline ambiguity. */
 unsigned found=0;DKProof result={0};unsigned budget=30000;
 for(unsigned i=0;i<dkNRoom;i++){
  if(!dkLoadRoom(i))continue;
  for(unsigned bg=0;bg<4;bg++){DKProof p={.room=i};int sx,sy;if(!dkGeom(bg,&p,&sx,&sy))continue;
   if(dkTitle==1){
    if(bg!=0)continue;
    p.x=(int32_t)dkOwner->memory.iwram[0x1a8/4]>>8;p.y=(int32_t)dkOwner->memory.iwram[0x1ac/4]>>8;
    int dx=dkDelta(sx,p.x,p.sw),dy=dkDelta(sy,p.y,p.sh);if(abs(dx)>8||abs(dy)>8)continue;p.x+=dx;p.y+=dy;
    if(dkMatch(p,sx,sy)){result=p;if(++found>1)goto decline;}
   }else{
    const DKDecodedRoom*d=&dkr[i];for(p.y=sy;p.y+159<(int)d->h*24;p.y+=p.sh)for(p.x=sx;p.x+239<(int)d->w*24;p.x+=p.sw){if(!budget--)goto decline;if(dkMatch(p,sx,sy)){result=p;if(++found>1)goto decline;}}
   }
  }
 }
 if(found==1){dkProof=result;dkConfirm=1;return false;}
decline:dkWait=59;return false;
}
static int dkCatalogIndex(unsigned bg,int x,int y,int sx,int sy){
 if(!dkActive||bg!=dkProof.bg||((sx-dkProof.x)&(dkProof.sw-1))||((sy-dkProof.y)&(dkProof.sh-1)))return -1;
 int wx=dkProof.x+x,wy=dkProof.y+y;const DKDecodedRoom*d=&dkr[dkProof.room];
 if(wx<0||wy<0||wx>=(int)d->w*24||wy>=(int)d->h*24)return 0;
 unsigned tile,a;if(!dkMeta(dkProof.room,wx,wy,&tile,&a))return -1;
 unsigned px=(wx&7)^((a&4)?7:0),py=(wy&7)^((a&8)?7:0);
 const uint8_t*b=dka[dkRooms[dkProof.room].arc].pixels+tile*32;
 unsigned n=b[py*4+px/2]>>(4*(px&1))&15;return n?(a>>4)*16+n:0;
}
#endif
