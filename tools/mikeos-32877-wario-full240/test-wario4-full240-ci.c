#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <mgba/internal/gba/gba.h>
#include "wario4-world.h"
static void u16(uint8_t*p,unsigned n){p[0]=n;p[1]=n>>8;}
static void u32(uint8_t*p,unsigned n){u16(p,n);u16(p+2,n>>16);}
static unsigned hash(const uint8_t*p,size_t n){unsigned h=2166136261;while(n--)h=(h^*p++)*16777619u;return h;}
static unsigned oracleId(unsigned x,unsigned y){return (x*7+y*11+x*y)%127+1;}
static unsigned oracleWord(unsigned tx,unsigned ty){
 unsigned id=oracleId(tx/2,ty/2),q=(ty%2)*2+tx%2;
 return 4*id+q+((id%4)<<10)+((id%15)<<12);
}
static struct GBA g;
static void run(int cameraX,int cameraY,int shakeX,int shakeY,bool relocated){
 g.memory.romSize=0x500000;g.memory.rom=calloc(1,g.memory.romSize);g.memory.wram=calloc(1,0x40000);g.memory.iwram=calloc(1,0x8000);g.video.vram=calloc(1,0x18000);
 uint8_t*r=(uint8_t*)g.memory.rom,*e=(uint8_t*)g.memory.wram,*i=(uint8_t*)g.memory.iwram,*v=(uint8_t*)g.video.vram;
 assert(r&&e&&i&&v);
 memcpy(r+0xac,relocated?"AWAJ":"AWAE",4);i[0x74]=1;i[0x76]=0x10;i[0x24]=7;
 const unsigned table=relocated?0x210000:0x410000,w=50,h=35,map=0x10004;
 // No US tileset table or ROM room header; live pointers are authoritative.
 u32(i+0x31f4,0x08000000+table);u32(e+4*7,0x02000000+map-4);
 u16(e+map-4,w);u16(e+map-2,h);
 u32(i+0x5c,0x02000000+map);u16(i+0x60,w);u16(i+0x62,h);
 for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++)u16(e+map+2*(y*w+x),oracleId(x,y)|((x%4)<<14));
 for(unsigned t=0;t<128;t++)for(unsigned q=0;q<4;q++){
 unsigned word=(t*4+q)|((t%4)<<10)|((t%15)<<12);u16(r+table+8*t+2*q,word);
 for(unsigned p=0;p<32;p++)v[(t*4+q)*32+p]=(p%15+1)*0x11;
 }
 g.memory.io[0]=0x0200;g.memory.io[5]=0x5000; // screenbase16, 512x256
 unsigned bc=g.memory.io[5];
 int cx=cameraX+shakeX,cy=cameraY+shakeY;
 // quarter-pixel (nonzero fractional part) actual camera and masked shadow
 u16(i+0x187a,4*cameraX+3);u16(i+0x187c,4*cameraY+1);
 u16(i+0xac,cx&511);u16(i+0xae,cy&511);
 g.memory.io[10]=cx&511;g.memory.io[11]=cy&511;
 int left=cx<0?0:cx,top=cy<0?0:cy,right=cx+239,bottom=cy+159;
 if(right>=16*(int)w)right=16*w-1;if(bottom>=16*(int)h)bottom=16*h-1;
 for(int y=top/8;y<=bottom/8;y++)for(int x=left/8;x<=right/8;x++){
  unsigned qx=x&63,qy=y&31,a=((bc>>8)&31)*2048+((qx/32)+(qy/32)*2)*2048+2*((qy&31)*32+(qx&31));
  u16(v+a,oracleWord(x,y));
 }
 unsigned hr=hash(r,g.memory.romSize),he=hash(e,0x40000),hi=hash(i,0x8000),hv=hash(v,0x18000);
 assert(azWario4Prepare(&g));assert(azWario4Active());
 // Source-only fixture exercises every exposed pixel of the same
 // span provider used by software and GLES; native center is never
 // consumed by the compositor. An invalid shifted scanline is blank.
 unsigned rowPixels=0;uint8_t row[320];
 assert(azW4RowMask()&(1u<<1));
 for(int yy=-40;yy<200;yy++){
  memset(row,0xff,sizeof row);assert(azW4FillRow(1,yy,cx&511,cy&511,row));
  for(int xx=-40;xx<280;xx++){
   if(yy>=0&&yy<160&&xx>=0&&xx<240){continue;}
   assert(row[xx+40]==azWario4Index(1,xx,yy,cx&511,cy&511));rowPixels++;
  }
 }
 assert(rowPixels==38400);
 memset(row,0xff,sizeof row);assert(azW4FillRow(1,-1,(cx+1)&511,cy&511,row));
 for(unsigned n=0;n<320;n++)assert(row[n]==0);
 // A relocated or synthetic ROM never acquires the retail cache.
 azW4CompleteInit(&g);assert(azW4CompleteReady==0);

 unsigned tested=0,edges=0;
 for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){
  if(x>=0&&x<240&&y>=0&&y<160)continue;
  int wx=cx+x,wy=cy+y;
  if(wx<0||wy<0||wx>=16*(int)w||wy>=16*(int)h){assert(azWario4Index(1,x,y,cx&511,cy&511)==0);edges++;continue;}
  unsigned tx=wx/8,ty=wy/8,id=oracleId(tx/2,ty/2);
  unsigned px=(wx&7)^((id&1)?7:0),py=(wy&7)^((id&2)?7:0),expected=((py*4+px/2)%15+1)+16*(id%15);
  assert(azWario4Index(1,x,y,cx&511,cy&511)==(int)expected);tested++;
 }
 assert(azWario4Index(0,0,0,cx&511,cy&511)==-1);
 assert(azWario4Index(0,-1,0,cx&511,cy&511)==0);
 assert(azWario4Index(1,0,0,(cx+1)&511,cy&511)==-1);
 assert(azWario4Index(1,-1,0,(cx+1)&511,cy&511)==0);
 assert(hr==hash(r,g.memory.romSize)&&he==hash(e,0x40000)&&hi==hash(i,0x8000)&&hv==hash(v,0x18000));
 azWario4Reset();assert(!azWario4Active());assert(azWario4Prepare(&g));
 // Native tile mismatch rejects the title-specific adapter. Don't rely on generic fallback.
 u16(e+map+2*((top/16)*w+left/16),0x300);
 assert(!azWario4Prepare(&g));assert(azWario4Index(1,0,0,cx&511,cy&511)==-1);
 i[0x76]=0x20;assert(!azWario4Prepare(&g));
 i[0x76]=0x10;u32(i+0x5c,0x0203ffff);assert(!azWario4Prepare(&g));
 memcpy(r+0xac,"AW4E",4);assert(!azWario4Prepare(&g));
 azWario4Reset();
 free(g.memory.rom);free(g.memory.wram);free(g.memory.iwram);free(g.video.vram);
 printf("Wario4 v2 %s (%d,%d): %u exact exterior pixels, %u real out-of-room blanks, read-only, opt-out/mismatch/revision proof\n",relocated?"relocated AWAJ":"AWAE",cx,cy,tested,edges);
}
/* Independent known map palettes and static maps, decoded with both RLE
 * command sizes and run types. The source words are never part of a game
 * ROM; they are deterministic fixture data. */
static unsigned swd(unsigned offset,unsigned seed){
 return ((offset*5+seed*7)%509+1)|(((offset+seed)%4)<<10)|(((offset/7+seed)%15)<<12);
}
static unsigned write_len(uint8_t*r,unsigned at,unsigned n,bool wide,bool repeat){
 unsigned t=n|(repeat?(wide?0x8000:0x80):0);
 if(wide)r[at++]=t>>8;
 r[at++]=t;
 return at;
}
static unsigned write_map(uint8_t*r,unsigned pos,unsigned n,unsigned seed,bool repeatLow){
 unsigned at=pos;r[at++]=n==1024?0:n==2048?1:3;
 for(unsigned plane=0;plane<2;plane++){
  bool wide=plane==0;r[at++]=wide?2:1;
  for(unsigned posword=0;posword<n;){
   unsigned count=n-posword;if(count>(wide?141:93))count=wide?141:93;
   bool repeat=repeatLow&&plane==0;
   at=write_len(r,at,count,wide,repeat);
   if(repeat)r[at++]=3;
   else for(unsigned j=0;j<count;j++)r[at++]=swd(posword+j,seed)>>(8*plane);
   posword+=count;
  }
  at=write_len(r,at,0,wide,false);
 }
 return at;
}
static unsigned rawword(unsigned off,unsigned seed,bool repeatLow){
 unsigned w=swd(off,seed);
 return repeatLow?(w&0xff00)|3:w;
}
static unsigned oraclegfx(unsigned word,unsigned px,unsigned py){
 unsigned tile=word&1023;
 if(word&0x400)px^=7;if(word&0x800)py^=7;
 /* Same independent graphics pattern used for all synthetic tile IDs. */
 unsigned a=py*4+px/2;
 unsigned n=(tile*3+a*7+(px&1)*5)%15+1;
 return n+(word>>12)*16;
}
static void initgfx(uint8_t*v){
 for(unsigned tile=0;tile<512;tile++)for(unsigned p=0;p<32;p++){
  unsigned n=(tile*3+p*7)%15+1,m=(tile*3+p*7+5)%15+1;
  v[tile*32+p]=n|m<<4;
 }
}
static unsigned blockoff(unsigned tw,unsigned th,int tx,int ty){
 unsigned x=(unsigned)tx&(tw-1),y=(unsigned)ty&(th-1);
 return ((y/32)*(tw/32)+x/32)*1024+(y%32)*32+x%32;
}
static const unsigned roomsc[4]={16,18,20,22};
static void configure_stream(struct GBA*g,unsigned bg,unsigned table,unsigned map,unsigned w,unsigned h,int cx,int cy,int phase){
 uint8_t*e=(uint8_t*)g->memory.wram,*i=(uint8_t*)g->memory.iwram,*v=(uint8_t*)g->video.vram;
 g->memory.io[0]|=0x100<<bg;g->memory.io[4+bg]=0x4000|(roomsc[bg]<<8);
 i[0x75+bg]=0x10;
 u32(i+0x54+8*bg,0x02000000+map);u16(i+0x58+8*bg,w);u16(i+0x5a+8*bg,h);
 if(bg==1){u32(e+4*i[0x24],0x02000000+map-4);u16(e+map-4,w);u16(e+map-2,h);}
 if(bg==0)u16(i+0x321a,phase);
 u16(i+0x1876+4*bg,(cx-phase)*4+3);u16(i+0x1878+4*bg,cy*4+1);
 u16(i+0xa8+4*bg,cx&511);u16(i+0xaa+4*bg,cy&511);
 g->memory.io[8+2*bg]=cx&511;g->memory.io[9+2*bg]=cy&511;
 for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++)u16(e+map+2*(y*w+x),oracleId(x,y)|((x%4)<<14));
 /* Junk in non-native ring cells is deliberate. */
 memset(v+roomsc[bg]*2048,0xfa,4096);
 for(int y=cy/8;y<=(cy+159)/8;y++)for(int x=cx/8;x<=(cx+239)/8;x++)
  u16(v+roomsc[bg]*2048+2*blockoff(64,32,x,y),oracleWord(x,y));
}
static unsigned configure_complete(struct GBA*g,unsigned bg,unsigned pos,unsigned seed,bool repeatLow){
 uint8_t*r=(uint8_t*)g->memory.rom,*i=(uint8_t*)g->memory.iwram,*v=(uint8_t*)g->video.vram;
 g->memory.io[0]|=0x100<<bg;
 g->memory.io[4+bg]=(roomsc[bg]<<8)|0x8000; // vertical 32x64 hardware map
 i[0x75+bg]=0x20;u32(i+0x7c+bg*4,0x08000000+pos);
 unsigned end=write_map(r,pos,2048,seed,repeatLow);
 for(unsigned j=0;j<2048;j++)u16(v+roomsc[bg]*2048+2*j,rawword(j,seed,repeatLow));
 return end;
}
static void assert_room_all(void){
 memset(&g,0,sizeof g);g.memory.romSize=0x600000;
 g.memory.rom=calloc(1,g.memory.romSize);g.memory.wram=calloc(1,0x40000);g.memory.iwram=calloc(1,0x8000);g.video.vram=calloc(1,0x18000);
 uint8_t*r=(uint8_t*)g.memory.rom,*e=(uint8_t*)g.memory.wram,*i=(uint8_t*)g.memory.iwram,*v=(uint8_t*)g.video.vram;
 assert(r&&e&&i&&v);memcpy(r+0xac,"AWAJ",4);i[0x24]=11;
 unsigned table=0x200000;u32(i+0x31f4,0x08000000+table);
 for(unsigned t=0;t<128;t++)for(unsigned q=0;q<4;q++)u16(r+table+t*8+q*2,t*4+q+((t%4)<<10)+((t%15)<<12));
 initgfx(v);
 configure_stream(&g,1,table,0x11004,50,35,300,90,0);
 configure_stream(&g,0,table,0x1c840,48,32,230,64,37);
 configure_stream(&g,2,table,0x1a040,40,30,260,80,0);
 unsigned end=configure_complete(&g,3,0x280000,7,true);
 assert(azWario4Prepare(&g));assert(azWario4Active());


 unsigned count=0;
 for(unsigned bg=0;bg<4;bg++){
  int sx=bg==0?230:bg==1?300:bg==2?260:211,sy=bg==0?64:bg==1?90:bg==2?80:508;
  for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){
   int wx=x+sx,wy=y+sy;
   unsigned word;
   if(bg==3){wx&=255;wy&=511;word=rawword(blockoff(32,64,wx/8,wy/8),7,true);}
   else word=oracleWord(wx/8,wy/8);
   assert(azWario4Index(bg,x,y,sx,sy)==(int)oraclegfx(word,wx&7,wy&7));
   count++;
  }
 }
 /* Freeze mutable map and complete map words within one accepted frame.
  * Changing an off-LCD cell must not leak an unproved ring word. */
 int x=-29,y=20,old=azWario4Index(1,x,y,300,90);
 unsigned off=0x11004+2*((110/16)*50+271/16);
 u16(e+off,7);
 assert(azWario4Index(1,x,y,300,90)==old);
 assert(azWario4Prepare(&g));assert(azWario4Index(1,x,y,300,90)!=old);
 /* Bad streamed cells outside LCD invalidate the entire dedicated frame. */
 u16(e+off,0x300);assert(!azWario4Prepare(&g));assert(!azWario4Active());
 for(unsigned bg=0;bg<4;bg++)assert(azWario4Index(bg,-29,20,0,0)==-1);
 u16(e+off,7);assert(azWario4Prepare(&g));
 /* A source-proven but subsequently overwritten parallax cell remains
  * stable for this frame; next frame will decline on whole-map mismatch. */
 int stat=azWario4Index(3,-40,-40,0,0);
 unsigned st=blockoff(32,64,(-40&255)/8,(-40&511)/8);
 uint16_t oldword=azW416(v+roomsc[3]*2048+2*st);
 u16(v+roomsc[3]*2048+2*st,0xdead);
 assert(stat==azWario4Index(3,-40,-40,0,0));
 assert(!azWario4Prepare(&g));u16(v+roomsc[3]*2048+2*st,oldword);
 /* BG0 can instead be a true complete background; no half-composed scene. */
 configure_complete(&g,0,0x290000,9,false);
 assert(azWario4Prepare(&g));assert(azW4L[0].complete);
 for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){
  int wx=(x+129)&255,wy=(y+180)&511;
  unsigned word=rawword(blockoff(32,64,wx/8,wy/8),9,false);
  assert(azWario4Index(0,x,y,129,180)==(int)oraclegfx(word,wx&7,wy&7));
  count++;
 }
 /* Mode-shared-unsupported plane kills activation, no stale state. */
 i[0x75]=0x10;u32(i+0x54,0x0203fffe);assert(!azWario4Prepare(&g));
 i[0x75]=0x20;
 /* RLE source overrun, truncated stream and bogus size. */
 uint16_t scratch[4096];unsigned out=0;
 assert(azW4RLEWords(r,end,0x280000,scratch,4096,&out)&&out==2048);
 assert(!azW4RLEWords(r,end-1,0x280000,scratch,4096,&out));
 r[0x280000]=5;assert(!azWario4Prepare(&g));r[0x280000]=1;
 assert(azWario4Prepare(&g));
 /* Source default map: repeat the exact first 32x32 image into two
  * hardware blocks, only in a matching USA room. The source address
  * and complete map are both authenticated. */
 memcpy(r+0xac,"AWAE",4);i[0x75]=0;
 g.memory.io[4]=(roomsc[0]<<8)|0x4000;
 write_map(r,0x058da7c,1024,1,false);
 for(unsigned j=0;j<2048;j++)u16(v+roomsc[0]*2048+2*j,rawword(j%1024,1,false));
 assert(azWario4Prepare(&g));
 for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){
  int wx=(x+372)&511,wy=(y+180)&255;
  unsigned word=rawword(blockoff(64,32,wx/8,wy/8)%1024,1,false);
  assert(azWario4Index(0,x,y,372,180)==(int)oraclegfx(word,wx&7,wy&7));count++;
 }
 memcpy(r+0xac,"AWAJ",4);assert(!azWario4Prepare(&g));memcpy(r+0xac,"AWAE",4);
 unsigned hr=hash(r,g.memory.romSize),he=hash(e,0x40000),hi=hash(i,0x8000),hv=hash(v,0x18000);
 assert(azWario4Prepare(&g));for(unsigned bg=0;bg<4;bg++)(void)azWario4Index(bg,-40,199,0,0);
 assert(hr==hash(r,g.memory.romSize)&&he==hash(e,0x40000)&&hi==hash(i,0x8000)&&hv==hash(v,0x18000));
 azWario4Reset();free(g.memory.rom);free(g.memory.wram);free(g.memory.iwram);free(g.video.vram);
 printf("Wario4 atomic room: %u exact map/graphics pixels, source-only planes, frame-stable maps, bad exterior rejection, bounded RLE, guest hashes unchanged\n",count);
}
int main(void){run(524,189,2,1,false);run(0,400,-3,4,true);assert_room_all();return 0;}
