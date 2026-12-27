#ifndef MIKEOS_GBA_WIDE_SCENE_H
#define MIKEOS_GBA_WIDE_SCENE_H
/*
 * Read-only native tile-word map discovery for 4bpp regular BG0.
 * The map is accepted only if all visible live hardware entries equal an
 * unambiguous larger RAM map, confirmed across motion. No ROM IDs, no writes,
 * no guessed colors, no repeated texture beyond known level bounds.
 */
typedef struct {unsigned offset,w,h,sc,ch,sw,sh; int x,y;} WSC;
static WSC wsCandidate;
static unsigned wsConfirm,wsWait;
static bool wsMoved,wsActive;
static void wsReset(void){memset(&wsCandidate,0,sizeof wsCandidate);wsConfirm=wsWait=0;wsMoved=wsActive=false;}
static bool wsGeometry(struct GBA*g,unsigned*sx,unsigned*sy,WSC*c){
 const uint16_t*io=g->memory.io;unsigned bc=io[4];
 if((io[0]&0x87)||!(io[0]&0x100)||(bc&0xc0))return false;
 c->sw=(bc&0x4000)?512:256;c->sh=(bc&0x8000)?512:256;
 c->sc=((bc>>8)&31)*0x800;c->ch=((bc>>2)&3)*0x4000;
 if(c->sc+2*(c->sw/8)*(c->sh/8)>0x10000)return false;
 *sx=io[8]&(c->sw-1);*sy=io[9]&(c->sh-1);return true;
}
static unsigned wsVRAMWord(const uint8_t*v,WSC c,unsigned x,unsigned y){
 x=(x&(c.sw-1))/8;y=(y&(c.sh-1))/8;
 unsigned block=(y/32)*(c.sw/256)+x/32;
 return as16(v+c.sc+block*0x800+2*((y&31)*32+(x&31)));
}
static bool wsBounds(WSC c){
 return c.w>=30&&c.w<=256&&c.h>=20&&c.h<=256&&c.offset<=AS_E-4&&
 c.w*c.h<=(AS_E-c.offset-4)/2&&
 (c.w>30||c.h>20)&&c.x>=0&&c.y>=0&&c.x+239<(int)(8*c.w)&&c.y+159<(int)(8*c.h);
}
static bool wsWord(const uint8_t*e,WSC c,int x,int y,unsigned*word){
 if(x<0||y<0||x>=(int)(c.w*8)||y>=(int)(c.h*8))return false;
 *word=as16(e+c.offset+4+2*((unsigned)y/8*c.w+(unsigned)x/8));return true;
}
static bool wsMatch(struct GBA*g,WSC c,unsigned sx,unsigned sy,unsigned*budget){
 const uint8_t*e=(const uint8_t*)g->memory.wram,*v=(const uint8_t*)g->video.vram;
 if(!wsBounds(c)||as16(e+c.offset)!=c.w||as16(e+c.offset+2)!=c.h)return false;
 unsigned seen[32],nseen=0,nonzero=0;
 /* Reject unsuitable candidates in a handful of reads before full proof. */
 for(int y=0;y<160;y+=39)for(int x=0;x<240;x+=47){
  unsigned word;if(!*budget)return false;--*budget;
  if(!wsWord(e,c,c.x+x,c.y+y,&word)||word!=wsVRAMWord(v,c,sx+x,sy+y))return false;
 }
 for(int y=0;y<160;y+=y?8:8-(sy&7))for(int x=0;x<240;x+=x?8:8-(sx&7)){
  unsigned word;if(!*budget)return false;--*budget;
  if(!wsWord(e,c,c.x+x,c.y+y,&word)||word!=wsVRAMWord(v,c,sx+x,sy+y))return false;
  unsigned pos=c.ch+(word&1023)*32;
  if(pos+32>0x10000)return false;
  bool nz=false;for(unsigned i=0;i<32;i++)nz|=v[pos+i]!=0;
  if(nz){nonzero++;bool known=false;for(unsigned i=0;i<nseen;i++)known|=seen[i]==word;
   if(!known&&nseen<32)seen[nseen++]=word;}
 }
 return nseen>=24&&nonzero>=100;
}
static bool wsExterior(struct GBA*g,WSC c){
 const uint8_t*e=(const uint8_t*)g->memory.wram;int l=c.x-40,t=c.y-40,r=c.x+279,b=c.y+199;
 if(l<0)l=0;if(t<0)t=0;if(r>=(int)c.w*8)r=c.w*8-1;if(b>=(int)c.h*8)b=c.h*8-1;
 for(int y=t/8*8;y<=b;y+=8)for(int x=l/8*8;x<=r;x+=8){unsigned word;if(!wsWord(e,c,x,y,&word)||c.ch+(word&1023)*32+32>0x10000)return false;}
 return true;
}
static bool wsDiscover(struct GBA*g,unsigned sx,unsigned sy,WSC geom,WSC*out){
 const uint8_t*e=(const uint8_t*)g->memory.wram,*i=(const uint8_t*)g->memory.iwram;
 unsigned budget=32000,seen[512],count=0;bool found=false;
 for(unsigned j=0;j<AS_I;j+=4){
  unsigned ptr=as32(i+j);if(ptr<0x02000000u||ptr>0x0203fffcu||(ptr&1))continue;
  unsigned offset=ptr-0x02000000u;bool duplicate=false;
  for(unsigned k=0;k<count;k++)duplicate|=seen[k]==offset;
  if(duplicate)continue;if(count==512)return false;seen[count++]=offset;
  WSC c=geom;c.offset=offset;c.w=as16(e+offset);c.h=as16(e+offset+2);c.x=(int)sx;c.y=(int)sy;
  if(!wsBounds(c))continue;
  for(c.y=(int)sy;c.y+159<(int)c.h*8;c.y+=(int)c.sh)
   for(c.x=(int)sx;c.x+239<(int)c.w*8;c.x+=(int)c.sw){
    if(!budget)return false;if(!wsMatch(g,c,sx,sy,&budget)||!wsExterior(g,c))continue;
    if(found)return false;*out=c;found=true;
   }
 }
 return found&&budget>0;
}
static int wsDelta(unsigned a,int old,unsigned size){return (int)(((unsigned)(a-old)+size/2)&(size-1))-(int)(size/2);}
static bool wsPrepare(struct GBA*g){
 wsActive=false;WSC geom={0};unsigned sx,sy;if(!wsGeometry(g,&sx,&sy,&geom)){wsReset();return false;}
 if(wsConfirm){WSC c=wsCandidate;int dx=wsDelta(sx,c.x,c.sw),dy=wsDelta(sy,c.y,c.sh);
  if(c.sw==geom.sw&&c.sh==geom.sh&&c.sc==geom.sc&&c.ch==geom.ch&&abs(dx)<=32&&abs(dy)<=32){
   c.x+=dx;c.y+=dy;unsigned budget=2000;
   if(wsMatch(g,c,sx,sy,&budget)&&wsExterior(g,c)){
    wsCandidate=c;if(wsConfirm<3)wsConfirm++;wsMoved|=dx||dy;wsActive=wsConfirm>=3&&wsMoved;asObjUpdate(c.x,c.y);return wsActive;
   }
  }wsReset();wsWait=29;return false;
 }
 if(wsWait){wsWait--;return false;}
 if(!wsDiscover(g,sx,sy,geom,&wsCandidate)){wsWait=29;return false;}
 wsConfirm=1;asObjUpdate(wsCandidate.x,wsCandidate.y);return false;
}
static int wsIndex(struct GBA*g,int x,int y){
 WSC c=wsCandidate;const uint8_t*e=(const uint8_t*)g->memory.wram,*v=(const uint8_t*)g->video.vram;
 int wx=c.x+x,wy=c.y+y;unsigned word;
 if(!wsActive||!wsWord(e,c,wx,wy,&word))return 0;
 unsigned pos=c.ch+(word&1023)*32;if(pos+32>0x10000)return 0;
 unsigned px=(wx&7)^((word&0x400)?7:0),py=(wy&7)^((word&0x800)?7:0);
 unsigned n=(v[pos+4*py+px/2]>>(4*(px&1)))&15;return n?((word>>12)*16+n):0;
}
#endif
