#include <assert.h>
#include <stdio.h>
#include <mario-world.h>
static struct GBA g;
static uint8_t ram[0x40000],vram[0x18000];
int main(void){
 memset(&g,0,sizeof g);g.memory.wram=(uint32_t*)ram;g.video.vram=(uint16_t*)vram;
 for(unsigned y=24;y<27;y++)for(unsigned x=0;x<16;x++){
  unsigned k=y*16+x;
  ram[0x2800+k]=y==24?0:0x3f;ram[0x6000+k]=y==24?1:0;
 }
 assert(ma2FloorProof(&g,3,0,1));
 assert(!ma2FloorProof(&g,2,0,1));assert(!ma2FloorProof(&g,3,1,1));assert(!ma2FloorProof(&g,3,0,2));
 ram[0x2800+24*16+15]=1;assert(!ma2FloorProof(&g,3,0,1));ram[0x2800+24*16+15]=0;
 maOwner=&g;maActive=true;maFamily=2;ma2FloorExtend=true;maLayerMask=3;
 maMaxX=256;maMaxY=432;maCamX=8;maCamY=248;maLeft=0;maTop=24;maCols=42;maRows=30;
 maBg[0]=(MA_BG){0,0,512,512,0,0};
 memset(maValid,1,sizeof maValid);
 for(unsigned y=0;y<30;y++)for(unsigned x=0;x<42;x++)
  maWords[0][y*42+x]=((y&3)*2+(x&1))+1;
 for(unsigned t=0;t<16;t++)for(unsigned n=0;n<32;n++)
  vram[t*32+n]=(uint8_t)((t+1)*17+n);
 unsigned n=0;
 for(int y=-56;y<184;y++)for(int x=-40;x<280;x++){
  if(x+8>=0&&x+8<256)continue;
  int got=maIndex(0,x,y,8,248);
  if(y+248<384){assert(got==0);continue;}
  int sx=(int)((unsigned)(x+8)&15)-8;
  /* Above-native-space? Direct maIndex returns -1 on native interior; use
   * exact 4bpp tile-word oracle for all repeated decoration. */
  unsigned wy=y+248,wx=(unsigned)(sx+8),w=maWords[0][(wy/8-maTop)*42+wx/8];
  unsigned py=wy&7,px=wx&7;
  unsigned expected=(vram[w*32+py*4+px/2]>>(4*(px&1)))&15;
  assert(got==(int)expected);n++;
 }
 assert(n==64*48);
 ma2FloorExtend=false;assert(maIndex(0,-40,150,8,248)==0);
 puts("SMA2 floor: 3072 exact out-of-room samples; sky, different level/mode/count, changed floor and disabled proof rejected");
}
