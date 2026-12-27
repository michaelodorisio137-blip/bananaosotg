#ifndef MIKEOS_MARIO_WORLD_H
#define MIKEOS_MARIO_WORLD_H
/* SMA2 foreground observer. Technical layout verified from public SMA2
 * disassembly (0800EE28, 0800F77C, 08001866, 080D8DE0). No assets included.
 * Candidate only: requires complete native visible tile-word and scroll
 * agreement on moving frames, never modifies guest state. */
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <mgba/internal/gba/gba.h>
typedef struct { unsigned sc,ch,sw,sh,deep; int role; } MA_BG;
static struct GBA *maOwner;
static const uint8_t *maRom;
static MA_BG maBg[2];
static uint16_t maWords[2][42*32];
static unsigned maCols,maRows,maConfirm,maState,maMode,maScreenCount,maLevel,maFamily;
static int maMaxX,maMaxY;
static unsigned maLayerMask;
static bool maValid[42*32];
static int maCamX,maCamY,maLeft,maTop;
static bool maMoved,maActive;
static unsigned ma16(const uint8_t*p){return p[0]|(unsigned)p[1]<<8;}
static unsigned ma32(const uint8_t*p){return ma16(p)|(uint32_t)ma16(p+2)<<16;}
static void maReset(void){maOwner=NULL;maRom=NULL;maConfirm=0;maMoved=maActive=false;maState=0;}
static const uint8_t *maPtr(struct GBA*g,unsigned addr,unsigned count){
 if(addr>=0x02000000&&addr<0x02040000&&count<=0x02040000-addr)return (const uint8_t*)g->memory.wram+addr-0x02000000;
 if(addr>=0x03000000&&addr<0x03008000&&count<=0x03008000-addr)return (const uint8_t*)g->memory.iwram+addr-0x03000000;
 if(addr>=0x08000000&&(size_t)(addr-0x08000000)<=g->memory.romSize&&count<=g->memory.romSize-(size_t)(addr-0x08000000))return (const uint8_t*)g->memory.rom+addr-0x08000000;
 return NULL;
}
static bool maGeometry(struct GBA*g,unsigned bg,MA_BG*out){
 unsigned bc=g->memory.io[4+bg];
 if(!(g->memory.io[0]&(0x100u<<bg))||((bc&0x40)&&(g->memory.io[0x4c/2]&0xff)))return false;
 *out=(MA_BG){((bc>>8)&31)*0x800,((bc>>2)&3)*0x4000,(bc&0x4000)?512:256,(bc&0x8000)?512:256,(bc>>7)&1,-1};
 return out->sc+out->sw*out->sh/32<=0x10000;
}
static unsigned maHW(struct GBA*g,MA_BG b,unsigned x,unsigned y){
 x&=b.sw/8-1;y&=b.sh/8-1;
 return ma16((const uint8_t*)g->video.vram+b.sc+((y/32)*(b.sw/256)+x/32)*0x800+2*((y&31)*32+(x&31)));
}
static bool maWord(struct GBA*g,const uint8_t*s,unsigned mode,unsigned count,int x,int y,uint16_t*out,unsigned*pri){
 /* Mode 00/01/02 are documented 16×27-block horizontally paged L1.
  * Other modes intentionally fall back until their page geometry is verified. */
 if(mode>2||count>16||x<0||y<0||x>=(int)count*32||y>=54)return false;
 unsigned cell=(unsigned)(y/2)*16+((unsigned)x/2&15),screen=(unsigned)x/32;
 unsigned index=screen*432+cell;
 const uint8_t*e=(const uint8_t*)g->memory.wram;
 unsigned id=e[0x2800+index]|(unsigned)e[0x6000+index]<<8;
 if(id>=512)return false;
 const uint8_t*table=maPtr(g,ma32(s+0xe8+id*4),8),*flags=maPtr(g,ma32(s+0x8f0+id*4),1);
 if(!table||!flags)return false;
 unsigned q=(x&1)*2+(y&1);
 *out=ma16(table+2*q);*pri=(*flags>>(3-q))&1;
 return true;
}
static unsigned maTileValid(MA_BG b,unsigned word){return b.ch+(word&1023)*(b.deep?64:32)+(b.deep?64:32)<=0x10000;}
static bool maPrepare2(struct GBA*g){
 const uint8_t*r=g?(const uint8_t*)g->memory.rom:NULL;
 if(maOwner!=g||maRom!=r){maReset();maOwner=g;maRom=r;}maActive=false;
 if(!g||!r||g->memory.romSize<0xc0||memcmp(r+0xac,"AA2E",4)||r[0xbc]!=0)goto reject;
 /* No special scanline/window mode, forced blank, affine or mosaic. */
 if((g->memory.io[0]&0xe087)!=0)goto reject;
 const uint8_t*i=(const uint8_t*)g->memory.iwram;
 if(i[0x2bc6]!=0x24)goto reject;
 unsigned addr=ma32(i+0x3f98);const uint8_t*s=maPtr(g,addr,0x1190);
 if(!s||addr<0x03000000||addr>=0x03008000)goto reject;
 unsigned mode=ma16(s+4),count=s[0x1175],level=ma16(s+0x8ee);
 if(mode>2||count<2||count>16||s[0x1176]!=1||(ma16(s+0x1e)&1))goto reject;
 int cx=(int16_t)ma16(i+0x2c04),cy=(int16_t)ma16(i+0x2c08);
 if(cx<0||cy<0||cx+239>=(int)count*256||cy+159>=432)goto reject;
 MA_BG b[2];if(!maGeometry(g,0,&b[0])||!maGeometry(g,1,&b[1]))goto reject;
 for(unsigned bg=0;bg<2;bg++)if(((g->memory.io[8+bg*2]-cx)&(b[bg].sw-1))||((g->memory.io[9+bg*2]-cy)&(b[bg].sh-1)))goto reject;
 int left=cx/8,top=cy/8,right=(cx+239)/8,bottom=(cy+159)/8;
 unsigned matches=0,roles=3,unique=0;uint16_t prev=0xffff;
 /* Normal and priority layers must jointly prove every native word. Role 0
  * emits non-priority words; role 1 emits priority words. Test both orders. */
 for(int y=top;y<=bottom;y++)for(int x=left;x<=right;x++){
  uint16_t w;unsigned pri;if(!maWord(g,s,mode,count,x,y,&w,&pri))goto reject;
  unsigned raw0=maHW(g,b[0],x,y),raw1=maHW(g,b[1],x,y),lo=pri?0xf8:w,hi=pri?w:0xf8;
  if(raw0!=lo||raw1!=hi)roles&=~1u;
  if(raw0!=hi||raw1!=lo)roles&=~2u;
  if(!roles)goto reject;
  if(w!=prev)unique++;
  prev=w;matches++;
 }
 if(matches<600||unique<32||(roles!=1&&roles!=2))goto reject;
 b[0].role=roles==1?0:1;b[1].role=1-b[0].role;
 if(!maTileValid(b[0],0xf8)||!maTileValid(b[1],0xf8))goto reject;
 /* Prove all sampled foreground tile graphics lie inside live VRAM. */
 for(int y=top;y<=bottom;y++)for(int x=left;x<=right;x++){
  uint16_t w;unsigned pri;if(!maWord(g,s,mode,count,x,y,&w,&pri)||!maTileValid(b[b[0].role==((int)pri)?0:1],w))goto reject;
 }
 if(maState!=addr||maMode!=mode||maLevel!=level||maScreenCount!=count||maBg[0].role!=b[0].role){maConfirm=0;maMoved=false;}
 if(maConfirm)maMoved|=maCamX!=cx||maCamY!=cy;
 maState=addr;maMode=mode;maLevel=level;maScreenCount=count;maCamX=cx;maCamY=cy;maBg[0]=b[0];maBg[1]=b[1];
 if(maConfirm<3)maConfirm++;
 if(maConfirm<3||!maMoved)return false;
 maLeft=(cx-40>=0?(cx-40)/8:0);maTop=(cy-40>=0?(cy-40)/8:0);
 maCols=((cx+279)/8-maLeft)+1;maRows=((cy+199)/8-maTop)+1;
 if(maCols>42||maRows>32)goto reject;
 for(unsigned yy=0;yy<maRows;yy++)for(unsigned xx=0;xx<maCols;xx++){
  uint16_t w;unsigned pri;
  maValid[yy*42+xx]=maWord(g,s,mode,count,maLeft+xx,maTop+yy,&w,&pri);
  if(!maValid[yy*42+xx])continue;
  for(unsigned bg=0;bg<2;bg++){
   unsigned v=(int)pri==b[bg].role?w:0xf8;
   if(!maTileValid(b[bg],v))goto reject;
   maWords[bg][yy*42+xx]=v;
  }
 }
 maMaxX=maScreenCount*256;maMaxY=432;maLayerMask=3;maActive=true;return true;
reject:maConfirm=0;maMoved=false;maActive=false;return false;
}
/* SMA3 Yoshi Island: 16x8 logical screens, dynamically allocated 16x16
 * map16 cells. 08019CA4 allocates 0201B800 slots; 08015460/08015818
 * resolve via 081BAD20 and overlay flags via 081BC444. Source USA. */
static bool maWord3(struct GBA*g,int x,int y,uint16_t*out0,uint16_t*out1){
 if(x<0||y<0||x>=512||y>=256)return false;
 const uint8_t*i=(const uint8_t*)g->memory.iwram,*e=(const uint8_t*)g->memory.wram;
 const uint8_t*map=maPtr(g,ma32(i+0x7010),0x8000);
 if(!map||ma32(i+0x7010)!=0x0200000c)return false;
 unsigned page=(e[0x1b800+(y/32)*16+x/32]&0x3f),cell=((y/2)&15)*16+((x/2)&15);
 unsigned id=ma16(map+page*512+cell*2),q=(y&1)*2+(x&1);
 const uint8_t*tp=maPtr(g,0x081bad20+(id>>8)*4,4),*fp=maPtr(g,0x081bc444+(id>>8)*4,4);
 if(!tp||!fp)return false;
 unsigned tile=ma32(tp),flag=ma32(fp),low=id&255;
 if(tile>0xfffff800u||flag>0xffffff00u)return false;
 const uint8_t*t=maPtr(g,tile+low*8,8),*f=maPtr(g,flag+low,1);
 if(!t||!f)return false;
 *out1=ma16(t+q*2);*out0=(*f&(8u>>q))?*out1:0x60ff;return true;
}
static bool maPrepare3(struct GBA*g){
 const uint8_t*i=(const uint8_t*)g->memory.iwram;maActive=false;
 const uint8_t*r=(const uint8_t*)g->memory.rom;
 if(r[0xbc]!=0||i[0x6b05]!=0x0d||(g->memory.io[0]&0x87)!=0)goto reject;
 if(ma32(i+0x7240)!=0x0300220c||ma32(i+0x7010)!=0x0200000c)goto reject;
 /* The source overlays a second layer only in ordinary gameplay. */
 if(i[0x220c+0x2b38]||ma32(i+0x729c))goto reject;
 int cx=(int16_t)ma16(i+0x69e4),cy=(int16_t)ma16(i+0x69ec)+(int16_t)ma16(i+0x6fd6);
 if(cx<0||cy<0||cx+239>=4096||cy+159>=2048)goto reject;
 MA_BG b[2];if(!maGeometry(g,0,&b[0])||!maGeometry(g,1,&b[1])||b[0].sc!=0xf000||b[1].sc!=0xa000)goto reject;
 for(unsigned bg=0;bg<2;bg++)if(((g->memory.io[8+2*bg]-cx)&(b[bg].sw-1))||((g->memory.io[9+2*bg]-cy)&(b[bg].sh-1)))goto reject;
 unsigned unique=0,prior=0xffff;
 for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=cx/8;x<=(cx+239)/8;x++){
  uint16_t w[2];if(!maWord3(g,x,y,&w[0],&w[1]))goto reject;
  for(unsigned bg=0;bg<2;bg++)if(maHW(g,b[bg],x,y)!=w[bg]||!maTileValid(b[bg],w[bg]))goto reject;
  if(prior!=w[1])unique++;prior=w[1];
 }
 if(unique<32)goto reject;
 unsigned level=ma16(i+0x6288);if(maLevel!=level){maConfirm=0;maMoved=false;}
 if(maConfirm)maMoved|=maCamX!=cx||maCamY!=cy;
 maLevel=level;maCamX=cx;maCamY=cy;maBg[0]=b[0];maBg[1]=b[1];
 if(maConfirm<3)maConfirm++;if(maConfirm<3||!maMoved)return false;
 maLeft=cx>=40?(cx-40)/8:0;maTop=cy>=40?(cy-40)/8:0;
 maCols=(cx+279)/8-maLeft+1;maRows=(cy+199)/8-maTop+1;if(maCols>42||maRows>32)goto reject;
 for(unsigned yy=0;yy<maRows;yy++)for(unsigned xx=0;xx<maCols;xx++){
  unsigned k=yy*42+xx;uint16_t a,bw;maValid[k]=maWord3(g,maLeft+xx,maTop+yy,&a,&bw);
  if(!maValid[k])continue;if(!maTileValid(b[0],a)||!maTileValid(b[1],bw)){maValid[k]=false;continue;}maWords[0][k]=a;maWords[1][k]=bw;
 }
 maMaxX=4096;maMaxY=2048;maLayerMask=3;maActive=true;return true;
reject:maConfirm=0;maMoved=false;maActive=false;return false;
}
/* SMA4 SMB3 revision 1 horizontal, ordinary cartridge levels.
 * 0800092C camera register writes; 0800A180/08004BB8 tile streaming;
 * 081250D0 live 0x400-byte screen planes and 08124C64 tileset table.
 * Vertical rooms and world-e have separate formats and are not claimed. */
static bool maWord4(struct GBA*g,const uint8_t*s,unsigned count,int x,int y,uint16_t*out){
 if(x<0||y<0||x>=(int)count*32||y>=128)return false;
 unsigned page=(unsigned)x/32,cell=(unsigned)y/2*16+((unsigned)x/2&15),tileset=s[0x1609];
 if(tileset>0x11)return false;
 const uint8_t*p=maPtr(g,0x081250d0+page*4,4),*t=maPtr(g,0x08124c64+tileset*4,4);
 if(!p||!t)return false;unsigned base=ma32(p);if(base!=0x0202e000+page*0x400)return false;
 const uint8_t*lo=maPtr(g,base+cell,1),*hi=maPtr(g,base+0x4000+cell,1);
 if(!lo||!hi)return false;unsigned index=*lo*4+((x&1)*2+(y&1))+(*hi?0x400:0);
 unsigned table=index>0x497&&tileset?0x0813a038:ma32(t);
 if(table>0xfffff000u)return false;const uint8_t*w=maPtr(g,table+2*index,2);
 if(!w)return false;*out=ma16(w);return true;
}
static bool maPrepare4(struct GBA*g){
 const uint8_t*r=(const uint8_t*)g->memory.rom,*s=(const uint8_t*)g->memory.iwram+0x2240;maActive=false;
 if(r[0xbc]!=1||s[0x1534]!=0x1a||s[0x17ef]||s[0x1a73]||(g->memory.io[0]&0x87)!=0)goto reject;
 unsigned count=s[0x18a6];if(!count||count>15)goto reject;
 int cx=(int16_t)ma16(s+0x1510),cy=(int16_t)ma16(s+0x1514)+(int16_t)ma16(s+0x1528);
 if(cx<0||cy<0||cx+239>=(int)count*256||cy+159>=1024)goto reject;
 MA_BG b;if(!maGeometry(g,1,&b)||b.sc!=((ma16(s+0xb66)>>8)&31)*0x800)goto reject;
 if(((g->memory.io[10]-cx)&(b.sw-1))||((g->memory.io[11]-cy)&(b.sh-1)))goto reject;
 unsigned unique=0,prior=0xffff;
 for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=cx/8;x<=(cx+239)/8;x++){
  uint16_t w;if(!maWord4(g,s,count,x,y,&w)||maHW(g,b,x,y)!=w||!maTileValid(b,w))goto reject;
  if(prior!=w)unique++;prior=w;
 }
 if(unique<32)goto reject;
 unsigned level=ma16(s+0x18ca);if(maLevel!=level||maMode!=s[0x1609]||maScreenCount!=count){maConfirm=0;maMoved=false;}
 if(maConfirm)maMoved|=maCamX!=cx||maCamY!=cy;
 maLevel=level;maMode=s[0x1609];maScreenCount=count;maCamX=cx;maCamY=cy;maBg[1]=b;
 if(maConfirm<3)maConfirm++;if(maConfirm<3||!maMoved)return false;
 maLeft=cx>=40?(cx-40)/8:0;maTop=cy>=40?(cy-40)/8:0;
 maCols=(cx+279)/8-maLeft+1;maRows=(cy+199)/8-maTop+1;if(maCols>42||maRows>32)goto reject;
 for(unsigned yy=0;yy<maRows;yy++)for(unsigned xx=0;xx<maCols;xx++){
  unsigned k=yy*42+xx;uint16_t w;maValid[k]=maWord4(g,s,count,maLeft+xx,maTop+yy,&w)&&maTileValid(b,w);if(maValid[k])maWords[1][k]=w;
 }
 maMaxX=count*256;maMaxY=1024;maLayerMask=2;maActive=true;return true;
reject:maConfirm=0;maMoved=false;maActive=false;return false;
}
static bool maPrepare(struct GBA*g){
 const uint8_t*r=g?(const uint8_t*)g->memory.rom:NULL;
 if(maOwner!=g||maRom!=r){maReset();maOwner=g;maRom=r;}maActive=false;
 if(!g||!r||g->memory.romSize<0xc0)return false;
 unsigned family=!memcmp(r+0xac,"AA2E",4)?2:!memcmp(r+0xac,"A3AE",4)?3:!memcmp(r+0xac,"AX4E",4)?4:0;
 if(family!=maFamily){maConfirm=0;maMoved=false;maFamily=family;}
 if(family==2)return maPrepare2(g);
 if(family==3)return maPrepare3(g);
 if(family==4)return maPrepare4(g);
 return false;
}
static int maIndex(unsigned bg,int x,int y,int sx,int sy){
 if(!maActive||bg>=2||!(maLayerMask&(1u<<bg)))return -1;
 MA_BG b=maBg[bg];if(((sx-maCamX)&(b.sw-1))||((sy-maCamY)&(b.sh-1)))return -1;
 /* Native center remains owned by existing renderer. */
 if(x>=0&&x<240&&y>=0&&y<160)return -1;
 int wx=maCamX+x,wy=maCamY+y;
 if(wx<0||wy<0||wx>=maMaxX||wy>=maMaxY)return 0;
 int tx=wx/8-maLeft,ty=wy/8-maTop;
 if(tx<0||ty<0||tx>=(int)maCols||ty>=(int)maRows)return -1;
 if(!maValid[ty*42+tx])return -1;
 unsigned w=maWords[bg][ty*42+tx],px=(wx&7)^((w&0x400)?7:0),py=(wy&7)^((w&0x800)?7:0);
 const uint8_t*v=(const uint8_t*)maOwner->video.vram+b.ch+(w&1023)*(b.deep?64:32);
 unsigned n=b.deep?v[py*8+px]:(v[py*4+px/2]>>(4*(px&1)))&15;
 return !n?0:b.deep?n:((w>>12)*16+n);
}
#endif
