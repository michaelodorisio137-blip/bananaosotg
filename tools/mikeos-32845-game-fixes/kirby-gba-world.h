#ifndef MIKEOS_KIRBY_GBA_WORLD_H
#define MIKEOS_KIRBY_GBA_WORLD_H
/* KNiDL (A7KE source link) BG2 map stream: camera_draw_bg_map.c 0802A9CC–
 * 0802B2EF; RoomDef +14/+16 dimensions, +08 map, +20 LZ77 metatile table
 * (room.h, room_reset_level_load_room.c; RequestCopy mode 8 LZ77).
 * Discover addresses from Thumb literal loads in the running cartridge,
 * then prove actual source table/live map and exact native VRAM. Never
 * hardcode unverified guest address or modify cartridge/game state.
 * Include after wide-scene.h (WSC and map geometry helpers). */
#define KGA_LITS 64u
#define KGA_TEMP 32768u
typedef struct {WSC geom;unsigned hdrPtr,hdr,mapPtr,map,table,count,tableROM,w,h;int x,y;} KGAC;
static KGAC kgaC;
static unsigned kgaConfirm,kgaWait;
static bool kgaActive,kgaMoved;
static uint8_t kgaTableBuf[KGA_TEMP],kgaMapBuf[KGA_TEMP];
static void kgaReset(void){memset(&kgaC,0,sizeof kgaC);kgaConfirm=kgaWait=0;kgaActive=kgaMoved=false;}
static const uint8_t*kgaRead(const struct GBA*g,unsigned a,unsigned n){
 if(!g||!n)return NULL;
 if(a>=0x02000000u&&a<=0x02040000u&&n<=0x02040000u-a&&g->memory.wram)return (const uint8_t*)g->memory.wram+a-0x02000000u;
 if(a>=0x03000000u&&a<=0x03008000u&&n<=0x03008000u-a&&g->memory.iwram)return (const uint8_t*)g->memory.iwram+a-0x03000000u;
 if(a>=0x08000000u&&g->memory.rom&&a-0x08000000u<g->memory.romSize&&n<=g->memory.romSize-(a-0x08000000u))return (const uint8_t*)g->memory.rom+a-0x08000000u;
 return NULL;
}
static bool kgaRAM(unsigned a){return (a>=0x02000000u&&a<0x02040000u)||(a>=0x03000000u&&a<0x03008000u);}
static bool kgaROM(const struct GBA*g,unsigned a,unsigned n){return a>=0x08000000u&&kgaRead(g,a,n)!=NULL;}
static bool kgaFamily(const struct GBA*g){
 const uint8_t*p=kgaRead(g,0x080000acu,4);
 return p&&!memcmp(p,"A7KE",4)&&g->memory.romSize>=0x2b2f0u;
}
static unsigned kgaPtr(const struct GBA*g,unsigned a){const uint8_t*p=kgaRead(g,a,4);return p?as32(p):0;}
static bool kgaGeom(struct GBA*g,WSC*c,unsigned*sx,unsigned*sy){
 return wsGeometry(g,2,sx,sy,c)&&c->sc==0x2000&&c->sw==512&&c->sh==256;
}
/* LZ77 decoder for the running cartridge's table/data; no external asset.
 * Read only our independently validated bounded ranges. */
static unsigned kgaLZ(const struct GBA*g,unsigned a,uint8_t*out){
 const uint8_t*h=kgaRead(g,a,4);
 if(!h||!kgaROM(g,a,4)||h[0]!=0x10)return 0;
 unsigned len=as32(h)>>8,i=0,pos=4;
 if(!len||len>KGA_TEMP)return 0;
 while(i<len){
  const uint8_t*b=kgaRead(g,a+pos,1);if(!b)return 0;unsigned flags=*b;pos++;
  for(unsigned bit=128;bit&&i<len;bit>>=1){
   if(flags&bit){
    b=kgaRead(g,a+pos,2);if(!b)return 0;pos+=2;
    unsigned n=(b[0]>>4)+3,off=((b[0]&15)<<8)+b[1]+1;
    if(off>i||n>len-i)return 0;
    while(n--){out[i]=out[i-off];i++;}
   }else{b=kgaRead(g,a+pos,1);if(!b)return 0;out[i++]=*b;pos++;}
  }
 }
 return len;
}
static unsigned kgaLiterals(const struct GBA*g,unsigned*lit){
 unsigned n=0;
 for(unsigned pc=0x0802a9cc;pc<0x0802b2f0;pc+=2){
  const uint8_t*p=kgaRead(g,pc,2);if(!p)return 0;unsigned op=as16(p);
  if((op&0xf800)!=0x4800)continue; /* Thumb PC-relative LDR literal */
  unsigned a=kgaPtr(g,((pc+4)&~3u)+(op&255)*4);
  if(!kgaRAM(a)||!kgaRead(g,a,4)||(a&1))continue;
  bool known=false;for(unsigned j=0;j<n;j++)known|=lit[j]==a;
  if(!known){if(n==KGA_LITS)return 0;lit[n++]=a;}
 }
 return n;
}
static bool kgaHeader(struct GBA*g,unsigned a,KGAC*c){
 const uint8_t*p=kgaRead(g,a,0x58);
 if(!p||!kgaROM(g,a,0x58))return false;
 unsigned w=as16(p+0x14),h=as16(p+0x16);
 if(w<15||h<10||w>128||h>128||w*h>2048||(w==15&&h==10))return false;
 unsigned table=as32(p+0x20),map=as32(p+8);
 if(!kgaROM(g,table,4)||!kgaROM(g,map,4)||!kgaROM(g,as32(p+0x1c),4))return false;
 unsigned n=kgaLZ(g,table,kgaTableBuf);
 if(!n||(n&7)||n/8>4096)return false;
 unsigned cells=w*h,mlen=cells*4;
 if(p[5]){
  if(kgaLZ(g,map,kgaMapBuf)<mlen)return false;
 }else{
  const uint8_t*src=kgaRead(g,map,mlen);if(!src||!kgaROM(g,map,mlen))return false;
  memcpy(kgaMapBuf,src,mlen);
 }
 c->hdr=a;c->tableROM=table;c->count=n/8;c->w=w;c->h=h;return true;
}
static bool kgaWord(const struct GBA*g,const KGAC*c,int x,int y,unsigned*word){
 if(x<0||y<0||x>=(int)c->w*16||y>=(int)c->h*16)return false;
 const uint8_t*p=kgaRead(g,c->map+4*((unsigned)(y>>4)*c->w+(unsigned)(x>>4)),4);
 if(!p)return false;unsigned id=as16(p);if(id>=c->count)return false;
 unsigned q=((y>>3)&1)*2+((x>>3)&1);
 p=kgaRead(g,c->table+8*id+2*q,2);if(!p)return false;
 *word=as16(p);return true;
}
static bool kgaMatch(struct GBA*g,const KGAC*c,unsigned sx,unsigned sy,unsigned*budget){
 if(c->x<0||c->y<0||c->x+239>=(int)c->w*16||c->y+159>=(int)c->h*16)return false;
 const uint8_t*v=(const uint8_t*)g->video.vram;
 if(!v)return false;
 for(int y=0;y<160;y+=39)for(int x=0;x<240;x+=47){
  unsigned word;if(!*budget)return false;--*budget;
  if(!kgaWord(g,c,c->x+x,c->y+y,&word)||word!=wsVRAMWord(v,c->geom,sx+x,sy+y))return false;
 }
 unsigned seen[16],nseen=0,nonzero=0,bytes=c->geom.deep?64:32;uint8_t tileState[1024]={0};static const uint8_t empty[64]={0};
 for(int y=0;y<160;y+=y?8:8-(sy&7))for(int x=0;x<240;x+=x?8:8-(sx&7)){
  unsigned word;if(!*budget)return false;--*budget;
  if(!kgaWord(g,c,c->x+x,c->y+y,&word)||word!=wsVRAMWord(v,c->geom,sx+x,sy+y))return false;
  unsigned tile=word&1023,pos=c->geom.ch+tile*bytes;
  if(pos+bytes>0x10000)return false;
  if(!tileState[tile])tileState[tile]=memcmp(v+pos,empty,bytes)?2:1;
  if(tileState[tile]==2){
   nonzero++;if(nseen<16){bool known=false;for(unsigned i=0;i<nseen;i++)known|=seen[i]==word;if(!known)seen[nseen++]=word;}
  }
 }
 return nseen>=16&&nonzero>=96;
}
static bool kgaExterior(struct GBA*g,const KGAC*c){
 int l=c->x-40,t=c->y-40,r=c->x+279,b=c->y+199;unsigned bytes=c->geom.deep?64:32;
 if(l<0)l=0;if(t<0)t=0;if(r>=(int)c->w*16)r=c->w*16-1;if(b>=(int)c->h*16)b=c->h*16-1;
 for(int y=t/8*8;y<=b;y+=8)for(int x=l/8*8;x<=r;x+=8){
  unsigned word;if(!kgaWord(g,c,x,y,&word)||c->geom.ch+(word&1023)*bytes+bytes>0x10000)return false;
 }
 return true;
}
static bool kgaDiscover(struct GBA*g,WSC geom,unsigned sx,unsigned sy,KGAC*out){
 unsigned lit[KGA_LITS],n=kgaLiterals(g,lit),budget=65536,headers=0;bool found=false;
 for(unsigned a=0;a<n;a++){
  KGAC c={.geom=geom,.hdrPtr=lit[a]};
  if(!kgaHeader(g,kgaPtr(g,lit[a]),&c))continue;
  if(++headers>4)return false;
  unsigned size=c.w*c.h*4;
  /* Table is direct EWRAM array. Its byte-exact decompressed ROM provenance
   * is a stronger discriminator than a plausible guest value or address. */
  for(unsigned b=0;b<n;b++){
   unsigned table=lit[b];const uint8_t*p=kgaRead(g,table,c.count*8);
   if(table<0x02000000u||table>=0x02040000u||!p||memcmp(p,kgaTableBuf,c.count*8))continue;
   c.table=table;
   for(unsigned d=0;d<n;d++){
    c.mapPtr=lit[d];c.map=kgaPtr(g,lit[d]);
    if(c.map<0x02000000u||c.map>=0x02040000u||(c.map&3))continue;
    p=kgaRead(g,c.map,size);if(!p)continue;
    unsigned same=0;for(unsigned i=0;i<size;i+=4)same+=!memcmp(p+i,kgaMapBuf+i,4);
    if(same*100u<(size/4)*85u)continue;
    for(c.y=sy;c.y+159<(int)c.h*16;c.y+=geom.sh)
     for(c.x=sx;c.x+239<(int)c.w*16;c.x+=geom.sw){
      if(!budget)return false;
      if(kgaMatch(g,&c,sx,sy,&budget)&&kgaExterior(g,&c)){
       if(found&&(out->hdr!=c.hdr||out->map!=c.map||out->table!=c.table||out->x!=c.x||out->y!=c.y))return false;
       *out=c;found=true;
      }
     }
   }
  }
 }
 return found&&budget;
}
static bool kgaPrepare(struct GBA*g){
 kgaActive=false;if(!kgaFamily(g)){kgaReset();return false;}
 WSC geom={0};unsigned sx,sy;
 if(!kgaGeom(g,&geom,&sx,&sy)){kgaReset();return false;}
 if(kgaConfirm){
  KGAC c=kgaC;
  int dx=wsDelta(sx,c.x,c.geom.sw),dy=wsDelta(sy,c.y,c.geom.sh);
  unsigned budget=2000;
  if(abs(dx)<=32&&abs(dy)<=32&&geom.sc==c.geom.sc&&geom.ch==c.geom.ch&&geom.deep==c.geom.deep&&
     kgaPtr(g,c.hdrPtr)==c.hdr&&kgaPtr(g,c.mapPtr)==c.map){
   c.x+=dx;c.y+=dy;
   if(kgaMatch(g,&c,sx,sy,&budget)&&kgaExterior(g,&c)){
    kgaC=c;if(kgaConfirm<4)kgaConfirm++;kgaMoved|=dx||dy;
    kgaActive=kgaConfirm>=4;return kgaActive;
   }
  }
  kgaReset();kgaWait=14;return false;
 }
 if(kgaWait){kgaWait--;return false;}
 if(!kgaDiscover(g,geom,sx,sy,&kgaC)){kgaWait=29;return false;}
 kgaConfirm=1;return false;
}
static int kgaIndex(struct GBA*g,int x,int y){
 const KGAC*c=&kgaC;unsigned word;
 if(!kgaActive||!kgaWord(g,c,c->x+x,c->y+y,&word))return 0;
 const uint8_t*v=(const uint8_t*)g->video.vram;unsigned bytes=c->geom.deep?64:32,pos=c->geom.ch+(word&1023)*bytes;
 if(!v||pos+bytes>0x10000)return 0;
 unsigned px=((c->x+x)&7)^((word&0x400)?7:0),py=((c->y+y)&7)^((word&0x800)?7:0);
 if(c->geom.deep)return v[pos+8*py+px];
 unsigned n=(v[pos+4*py+px/2]>>(4*(px&1)))&15;return n?((word>>12)*16+n):0;
}
static int kgaTitleIndex(unsigned bg,int x,int y,int sx,int sy){
 if(bg!=2||!kgaActive||!asG||
    ((unsigned)(sx-kgaC.x)&(kgaC.geom.sw-1))||
    ((unsigned)(sy-kgaC.y)&(kgaC.geom.sh-1)))return -1;
 return kgaIndex(asG,x,y);
}
#endif
