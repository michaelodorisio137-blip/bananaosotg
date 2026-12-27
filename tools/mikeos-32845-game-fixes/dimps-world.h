#ifndef MIKEOS_DIMPS_WORLD_H
#define MIKEOS_DIMPS_WORLD_H
/* Read-only 8/16-bit Dimps stage layout bridge. Descriptor shape described by
 * gba-rom DimpsMapLayerDesc/DimpsCollisionDesc reference (docs.rs/gba-rom/latest/gba_rom/formats/dimps_stage/). No ROM assets,
 * guest writes. Known published pointer tables accelerate discovery; all candidates are revalidated. Runtime map, tile and motion
 * proof is required before an exterior pixel can be supplied. */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <mgba/internal/gba/gba.h>
#define DM_MAX 128
#define DM_SCAN 131072
#define DM_SEARCH 32768
typedef struct {unsigned ptr,tw,th,w,h,tiles,nt,mt,nm,layout[2],bpp,animSize,animFrames;} DMStage;
typedef struct {unsigned stage,layer,bc,sw,sh; int x,y; unsigned count; bool moved,active;} DMCamera;
static struct GBA *dmOwner;
static const uint8_t *dmRom;
static size_t dmSize,dmScan;
static DMStage dmStages[DM_MAX];
static unsigned dmCount,dmDelay;
static bool dmOverflow,dmTableTried,dmTableFound;
static DMCamera dmCam[4];
/* Exterior character validation is at most once per referenced tile/frame. */
static uint8_t dmTileState[4][1024];
static unsigned dm16(const uint8_t*p){return p[0]|(unsigned)p[1]<<8;}
static uint32_t dm32(const uint8_t*p){return dm16(p)|(uint32_t)dm16(p+2)<<16;}
static bool dmBound(size_t n,size_t p,size_t k){return p<=n&&k<=n-p;}
static bool dmPtr(const uint8_t*p,unsigned*out){uint32_t a=dm32(p);if(a<0x08000000||!dmBound(dmSize,a-0x08000000,1))return false;*out=a-0x08000000;return true;}
static bool dmNear(unsigned a,size_t k,unsigned b){return b>=a&&b-a>=k&&b-a-k<=3;}
/* MainMemory/AdvanceTools LevelArtPointers and ForegroundLayer document a
 * separate pointer-table route: high/low foreground descriptors need not be
 * adjacent, shared assets can be omitted by the second layer, and collision
 * descriptors have extra pixel-bound fields. Infer the metatile count from
 * both actual layouts, not the distance between allocated ROM blobs. */
static unsigned dmGame(void){
 if(!dmRom||dmSize<0xc0)return 0;
 if(!memcmp(dmRom+0xac,"ASO",3))return 1;
 if(!memcmp(dmRom+0xac,"A2N",3))return 2;
 if(!memcmp(dmRom+0xac,"B3S",3))return 3;
 return 0;
}
static bool dmPair(unsigned p,unsigned q,unsigned game,DMStage*out){
 if(!game||p==q||!dmBound(dmSize,p,36)||!dmBound(dmSize,q,36))return false;
 const uint8_t*d=dmRom+p,*e=dmRom+q;
 unsigned tw=dm16(d),th=dm16(d+2),w=dm16(d+32),h=dm16(d+34);
 if(tw<4||tw>16||th<4||th>16||w<2||w>1024||h<2||h>256||
    w*tw<30||h*th<20||w*h>131072||dm16(e)!=tw||dm16(e+2)!=th||
    dm16(e+32)!=w||dm16(e+34)!=h)return false;
 unsigned tile,pal,mt,fg,bg,eMt,ts=dm32(d+12),pc=dm16(d+22),po=dm16(d+20),as=dm16(d+4),af=d[6];
 if(!dmPtr(d+8,&tile)||!dmPtr(d+16,&pal)||!dmPtr(d+24,&mt)||!dmPtr(d+28,&fg)||
    !dmPtr(e+24,&eMt)||eMt!=mt||!dmPtr(e+28,&bg)||fg==bg||
    !ts||ts%32||ts/32>1024||!pc||po+pc>256||!dmBound(dmSize,pal,pc*2)||!dmBound(dmSize,tile,ts))return false;
 /* Shared or inherited descriptors both accepted, never unrelated art. */
 if((dm32(e+8)&&dm32(e+8)!=dm32(d+8))||(dm32(e+12)&&dm32(e+12)!=ts)||
    (dm32(e+16)&&dm32(e+16)!=dm32(d+16)))return false;
 if(as%32||as>ts||af>64||(as&&af>1&&!dmBound(dmSize,tile+ts,as*(af-1))))return false;
 unsigned bpp=game==1?1:2,n=w*h,nm=0;
 if(!dmBound(dmSize,fg,n*bpp)||!dmBound(dmSize,bg,n*bpp))return false;
 for(unsigned l=0;l<2;l++)for(unsigned i=0;i<n;i++){
  unsigned a=(l?bg:fg)+bpp*i,id=bpp==2?dm16(dmRom+a):dmRom[a];
  if(id>=4096)return false;if(id>=nm)nm=id+1;
 }
 if(!nm||!dmBound(dmSize,mt,(size_t)nm*tw*th*2))return false;
 /* Metatile data must not escape into the layout or graphics allocations. */
 unsigned stop=mt+nm*tw*th*2;
 if((fg>=mt&&fg<stop)||(bg>=mt&&bg<stop)||(tile>=mt&&tile<stop))return false;
 *out=(DMStage){p,tw,th,w,h,tile,ts/32,mt,nm,{fg,bg},bpp,as,af};return true;
}
static bool dmAdd(DMStage s){
 for(unsigned i=0;i<dmCount;i++)if(dmStages[i].mt==s.mt&&dmStages[i].layout[0]==s.layout[0]&&dmStages[i].layout[1]==s.layout[1]&&dmStages[i].tiles==s.tiles&&dmStages[i].bpp==s.bpp)return true;
 if(dmCount==DM_MAX){dmOverflow=true;return false;}dmStages[dmCount++]=s;return true;
}
static void dmPointerTable(void){
 unsigned game=dmGame(),p=0,n=0,stride=game==3?16:12;
 if(dmRom[0xbc])return; /* Known offsets are revision zero only. */
 if(game==1&&dmRom[0xaf]=='E'){p=0x4a6c40;n=18;}
 if(game==2&&dmRom[0xaf]=='E'){p=0xd5ce4;n=31;}
 if(game==3&&dmRom[0xaf]=='E'){p=0xd0624;n=73;}
 if(game==3&&dmRom[0xaf]=='P'){p=0xc9ff0;n=73;}
 if(!n||!dmBound(dmSize,p,n*stride))return;
 for(unsigned i=0;i<n;i++){
  unsigned a,b;DMStage s;const uint8_t*d=dmRom+p+i*stride;
  if(dmPtr(d,&a)&&dmPtr(d+4,&b)&&dmPair(a,b,game,&s))dmAdd(s);
 }
}
static bool dmDesc(unsigned p,DMStage*out){
 if(!dmBound(dmSize,p,0x64))return false;
 const uint8_t*d=dmRom+p,*e=d+0x24,*c=d+0x48;
 unsigned tw=dm16(d),th=dm16(d+2),w=dm16(d+32),h=dm16(d+34);
 if(tw<4||tw>16||th<4||th>16||w<2||w>1024||h<2||h>256||
    w*tw<30||h*th<20||w*h>131072||dm16(e)!=tw||dm16(e+2)!=th||
    dm16(e+32)!=w||dm16(e+34)!=h||dm16(c+24)!=w||dm16(c+26)!=h)return false;
 if(memcmp(d+8,e+8,20))return false;
 unsigned tile,pal,mt,fg,bg,hm,angle,flags,cm,cf,cb;
 if(!dmPtr(d+8,&tile)||!dmPtr(d+16,&pal)||!dmPtr(d+24,&mt)||!dmPtr(d+28,&fg)||!dmPtr(e+28,&bg)||
    !dmPtr(c,&hm)||!dmPtr(c+4,&angle)||!dmPtr(c+8,&cm)||!dmPtr(c+12,&cf)||!dmPtr(c+16,&cb)||!dmPtr(c+20,&flags)||
    cm!=mt||cf!=fg||cb!=bg||!(pal<tile&&tile<hm&&hm<angle&&angle<mt&&mt<fg&&fg<bg&&bg<p))return false;
 unsigned ts=dm32(d+12),pc=dm16(d+22),po=dm16(d+20);
 if(!ts||ts%32||ts/32>1024||!pc||po+pc>256||!dmNear(pal,pc*2,tile)||
    !dmBound(hm,tile,ts)||((fg-mt)%(tw*th*2)))return false;
 unsigned nm=(fg-mt)/(tw*th*2),n=w*h,bpp;
 if(!nm||nm>65536)return false;
 if(angle<flags&&flags<mt&&dmNear(fg,n*2,bg)&&dmNear(bg,n*2,p))bpp=2;
 else if(bg<flags&&flags<p&&dmNear(fg,n,bg)&&dmNear(bg,n,flags))bpp=1;
 else return false;
 /* All stage IDs must be within the decoded metatile table. */
 for(unsigned l=0;l<2;l++)for(unsigned i=0;i<n;i++){
  unsigned q=(l?bg:fg)+bpp*i;
  if((bpp==2?dm16(dmRom+q):dmRom[q])>=nm)return false;
 }
 *out=(DMStage){p,tw,th,w,h,tile,ts/32,mt,nm,{fg,bg},bpp,dm16(d+4),d[6]};return true;
}
static unsigned dmRaw(const DMStage*s,unsigned l,unsigned x,unsigned y){
 if(x>=s->w*s->tw||y>=s->h*s->th)return 0x10000;
 unsigned q=s->layout[l]+s->bpp*(y/s->th*s->w+x/s->tw);
 unsigned id=s->bpp==2?dm16(dmRom+q):dmRom[q];
 return dm16(dmRom+s->mt+2*(id*s->tw*s->th+y%s->th*s->tw+x%s->tw));
}
static unsigned dmHw(const uint8_t*v,unsigned bc,unsigned sw,unsigned sh,unsigned x,unsigned y){
 x&=sw-1;y&=sh-1;
 return dm16(v+2048*((bc>>8&31)+(x>>5)+(y>>5)*(sw/32))+2*((y&31)*32+(x&31)));
}
static bool dmTile(const uint8_t*v,unsigned bc,const DMStage*s,unsigned raw){
 unsigned t=raw&1023,pos=((bc>>2)&3)*16384+t*32;
 if(t>=s->nt||!dmBound(65536,pos,32))return false;
 if(!memcmp(dmRom+s->tiles+t*32,v+pos,32))return true;
 /* Animation payload follows the base tileset. Verify the exact currently
  * resident character against a declared animation frame, including either
  * terminal or initial animation range; no arbitrary ROM search. */
 unsigned a=s->animSize/32;if(!a||a>s->nt||s->animFrames<2||s->animFrames>64)return false;
 unsigned rel[2]={t,t>=s->nt-a?t-(s->nt-a):1024}; 
 for(unsigned k=0;k<2;k++)if(rel[k]<a)for(unsigned f=0;f+1<s->animFrames;f++){
  size_t off=s->tiles+32*s->nt+(size_t)f*s->animSize+rel[k]*32;
  if(dmBound(dmSize,off,32)&&!memcmp(dmRom+off,v+pos,32))return true;
 }
 return false;
}
static bool dmMatch(const uint8_t*v,const DMStage*s,unsigned l,unsigned bc,unsigned sw,unsigned sh,int cx,int cy){
 if(cx<0||cy<0||cx+239>=(int)(s->tw*s->w*8)||cy+159>=(int)(s->th*s->h*8))return false;
 unsigned x0=cx/8,y0=cy/8,x1=(cx+239)/8,y1=(cy+159)/8;
 /* Cheap anchor rejection before exact full-area proof. */
 for(unsigned j=0;j<9;j++){unsigned x=x0+(x1-x0)*(j%3)/2,y=y0+(y1-y0)*(j/3)/2;
 if(dmRaw(s,l,x,y)!=dmHw(v,bc,sw,sh,x,y))return false;}
 unsigned seen[32]={0},unique=0,samples=0;
 for(unsigned y=y0;y<=y1;y++)for(unsigned x=x0;x<=x1;x++){
  unsigned raw=dmRaw(s,l,x,y),tile=raw&1023;
  if(raw!=dmHw(v,bc,sw,sh,x,y)||tile>=s->nt)return false;
  if(!(seen[tile/32]&(1u<<(tile%32)))){seen[tile/32]|=1u<<(tile%32);if(!dmTile(v,bc,s,raw))return false;unique+=tile!=0;}
  samples+=tile!=0;
 }
 return unique>=24&&samples>=100;
}
static bool dmFamily(struct GBA*g){
 return g&&g->memory.romSize>=0xc0&&(dmGame()||!memcmp((const uint8_t*)g->memory.rom+0xa0,"SONIC",5));
}
static void dmReset(void){dmOwner=NULL;dmRom=NULL;dmSize=dmScan=dmCount=dmDelay=0;dmOverflow=dmTableTried=dmTableFound=false;memset(dmCam,0,sizeof dmCam);}
static bool dmPrepare(struct GBA*g){
 const uint8_t*r=g?(const uint8_t*)g->memory.rom:NULL;
 if(dmOwner!=g||dmRom!=r||dmSize!=(g?g->memory.romSize:0)){dmReset();dmOwner=g;dmRom=r;dmSize=g?g->memory.romSize:0;}
 if(!r||!dmFamily(g))return false;
 memset(dmTileState,0,sizeof dmTileState);
 for(unsigned bg=0;bg<4;bg++)dmCam[bg].active=false;
 if(!dmTableTried){dmTableTried=true;dmPointerTable();dmTableFound=dmCount!=0;}
 /* Valid pointer table may activate immediately. Unknown revisions still use
  * the incremental descriptor catalog, including nonadjacent pointer pairs. */
 if(!dmTableFound&&dmScan+0x64<=dmSize&&!dmOverflow){
  size_t end=dmScan+DM_SCAN;if(end>dmSize-0x63)end=dmSize-0x63;
  for(;dmScan<end;dmScan+=4){DMStage s;unsigned a,b;
   if(dmDesc(dmScan,&s))dmAdd(s);
   else if(dmPtr(dmRom+dmScan,&a)&&dmPtr(dmRom+dmScan+4,&b)){
    unsigned game=dmGame();
    if(game){if(dmPair(a,b,game,&s))dmAdd(s);}
    else {if(dmPair(a,b,1,&s))dmAdd(s);if(dmPair(a,b,2,&s))dmAdd(s);}
   }
  }
 }
 if(dmOverflow||(!dmTableFound&&dmScan+0x64<=dmSize)||!dmCount)return false;
 const uint16_t*io=g->memory.io;const uint8_t*v=(const uint8_t*)g->video.vram;
 if(!v||(io[0]&0xe087)>1){memset(dmCam,0,sizeof dmCam);return false;}
 bool any=false;
 for(unsigned bg=0;bg<4;bg++){
  DMCamera *c=&dmCam[bg];unsigned bc=io[4+bg],sw=32u<<((bc>>14)&1),sh=32u<<((bc>>15)&1);
  if(!(io[0]&(0x100<<bg))||((io[0]&7)==1&&bg>=2)||(bc&0xc0)||((bc>>8&31)+sw*sh/1024>32)){
   memset(c,0,sizeof *c);continue;
  }
  unsigned sx=io[8+2*bg]&(sw*8-1),sy=io[9+2*bg]&(sh*8-1);
  if(c->count&&c->bc==bc&&c->sw==sw&&c->sh==sh){
   int dx=(int)((sx-c->x+sw*4)&(sw*8-1))-(int)sw*4,dy=(int)((sy-c->y+sh*4)&(sh*8-1))-(int)sh*4;
   if(dx>=-32&&dx<=32&&dy>=-32&&dy<=32&&dmMatch(v,&dmStages[c->stage],c->layer,bc,sw,sh,c->x+dx,c->y+dy)){
    c->x+=dx;c->y+=dy;c->moved|=dx||dy;if(c->count<3)c->count++;
    c->active=c->moved&&c->count>=3;any|=c->active;continue;
   }
  }
  memset(c,0,sizeof *c);
  /* A global search has a strict per-layer work ceiling. */
  if(dmDelay)continue;
  unsigned found=0,budget=DM_SEARCH;DMCamera next={0};
  for(unsigned i=0;i<dmCount&&found<=1&&budget;i++){
   const DMStage*s=&dmStages[i];
   for(unsigned l=0;l<2&&found<=1&&budget;l++)for(unsigned y=sy;y+159<s->h*s->th*8&&found<=1&&budget;y+=sh*8)
    for(unsigned x=sx;x+239<s->w*s->tw*8&&found<=1&&budget;x+=sw*8){
     budget--;if(dmMatch(v,s,l,bc,sw,sh,x,y)){found++;next=(DMCamera){i,l,bc,sw,sh,x,y,1,false,false};}
    }
  }
  if(found==1&&budget)*c=next;
 }
 if(dmDelay)dmDelay--;else dmDelay=29;
 return any;
}
bool azDimpsWorldCamera(unsigned bg,int*x,int*y){if(bg>=4||!dmCam[bg].active||!x||!y)return false;*x=dmCam[bg].x;*y=dmCam[bg].y;return true;}
bool azDimpsWorldActive(void){for(unsigned i=0;i<4;i++)if(dmCam[i].active)return true;return false;}
int azDimpsWorldIndex(unsigned bg,int x,int y,int sx,int sy){
 if(bg>=4||!dmCam[bg].active)return -1;
 DMCamera*c=&dmCam[bg];const DMStage*s=&dmStages[c->stage];const uint8_t*v=(const uint8_t*)dmOwner->video.vram;
 if(((sx-c->x)&(c->sw*8-1))||((sy-c->y)&(c->sh*8-1)))return -1;
 int wx=c->x+x,wy=c->y+y;
 if(wx<0||wy<0||wx>=(int)(s->w*s->tw*8)||wy>=(int)(s->h*s->th*8))return 0;
 unsigned raw=dmRaw(s,c->layer,wx/8,wy/8);
 unsigned t=raw&1023;
 if(!dmTileState[bg][t])dmTileState[bg][t]=dmTile(v,c->bc,s,raw)?1:2;
 if(dmTileState[bg][t]!=1)return -1;
 unsigned px=(wx&7)^((raw&0x400)?7:0),py=(wy&7)^((raw&0x800)?7:0);
 unsigned n=v[((c->bc>>2)&3)*16384+(raw&1023)*32+py*4+px/2]>>(4*(px&1))&15;
 return n?(raw>>12)*16+n:0;
}
#endif
