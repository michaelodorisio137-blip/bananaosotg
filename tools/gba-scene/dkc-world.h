#ifndef MIKEOS_DKC_WORLD_H
#define MIKEOS_DKC_WORLD_H
/* DKC GBA game-owned scenery provider. Format references: STripper
 * (Kingizor/STripper, MIT), src/dkc_gba.c and gba_misc.c.
 * The user's own ROM is decoded at runtime; no game data is embedded. */
#include <mgba/internal/gba/gba.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
static struct GBA* azDkcG;
static uint8_t *azDkcTiles,*azDkcRaw,*azDkcLayout;
static unsigned azDkcW,azDkcH,azDkcN,azDkcTileCount;
static int azDkcX,azDkcY;
static bool azDkcActive;
static uint8_t azDkcIndexImage[320*240];
static inline unsigned azDkc16(const uint8_t*p){return p[0]|(unsigned)p[1]<<8;}
static uint8_t* azDkcLz(const uint8_t*r,size_t size,size_t pos,unsigned expected){
 if(pos+4>size||r[pos]!=0x10||((unsigned)r[pos+1]|(unsigned)r[pos+2]<<8|(unsigned)r[pos+3]<<16)!=expected)return NULL;
 uint8_t*d=malloc(expected);if(!d)return NULL;pos+=4;unsigned n=0;
 while(n<expected){if(pos>=size)goto fail;unsigned flags=r[pos++];for(unsigned i=0;i<8&&n<expected;i++){
 if(flags&(128u>>i)){if(pos+2>size)goto fail;unsigned a=r[pos++],b=r[pos++],dist=((a&15)<<8|b)+1,count=(a>>4)+3;if(dist>n)goto fail;while(count--&&n<expected){d[n]=d[n-dist];n++;}}
 else {if(pos>=size)goto fail;d[n++]=r[pos++];}}}return d;fail:free(d);return NULL;}
void azDkcWorldClose(void){free(azDkcTiles);free(azDkcRaw);free(azDkcLayout);azDkcTiles=azDkcRaw=azDkcLayout=NULL;azDkcG=NULL;azDkcActive=false;}
void azDkcWorldInit(struct GBA*g){azDkcWorldClose();if(!g||g->romCrc32!=0x12f7a968u||g->memory.romSize!=0x800000)return;const uint8_t*r=(const uint8_t*)g->memory.rom;size_t z=g->memory.romSize;
 azDkcTiles=azDkcLz(r,z,0x2d7cdc,0xe9e0);azDkcRaw=azDkcLz(r,z,0x4a57fc,0x5e4c);azDkcLayout=azDkcLz(r,z,0x4eaf90,0x1508);
 if(!azDkcTiles||!azDkcRaw||!azDkcLayout)goto fail;azDkcN=azDkc16(azDkcRaw)&0x3fff;azDkcW=azDkc16(azDkcLayout);azDkcH=azDkc16(azDkcLayout+2);azDkcTileCount=0xe9e0/32;
 if(azDkcN!=894||azDkcW!=168||azDkcH!=16||2+27*azDkcN!=0x5e4c||4+2*azDkcW*azDkcH>0x1508)goto fail;
 for(unsigned i=0;i<azDkcW*azDkcH;i++)if(azDkc16(azDkcLayout+4+2*i)>=azDkcN)goto fail;
 for(unsigned i=0;i<9*azDkcN;i++)if(azDkc16(azDkcRaw+2+2*i)>=azDkcTileCount)goto fail;
 azDkcG=g;return;fail:azDkcWorldClose();}
static bool azDkcMeta(int x,int y,unsigned *tile,unsigned *attr){if(x<0||y<0||x>=(int)azDkcW*24||y>=(int)azDkcH*24)return false;unsigned group=azDkc16(azDkcLayout+4+2*((unsigned)y/24*azDkcW+(unsigned)x/24));unsigned i=group*9+((y/8)%3)*3+(x/8)%3;*tile=azDkc16(azDkcRaw+2+2*i);*attr=azDkcRaw[2+18*azDkcN+i];return true;}
bool azDkcWorldPrepare(void){azDkcActive=false;if(!azDkcG)return false;struct GBA*g=azDkcG;const uint16_t*io=g->memory.io;if((io[0]&0x87)!=0||!(io[0]&0x100)||io[4]!=0x1f01)return false;
 int sx=io[8]&255,sy=io[9]&255;int cx=(int32_t)g->memory.iwram[0x1a8/4]>>8,cy=(int32_t)g->memory.iwram[0x1ac/4]>>8;
 int dx=(int8_t)(sx-cx),dy=(int8_t)(sy-cy);if(dx>8||dx<-8||dy>8||dy<-8)return false;cx+=dx;cy+=dy;if(cx<0||cy<0||cx>=(int)azDkcW*24||cy>=(int)azDkcH*24)return false;
 const uint8_t*v=(const uint8_t*)g->video.vram;unsigned hit=0,total=0;for(int y=0;y<160;y+=8)for(int x=0;x<240;x+=8){unsigned h=azDkc16(v+0xf800+2*((((sy+y)&255)>>3)*32+(((sx+x)&255)>>3)));const uint8_t*p=v+32*(h&1023);bool nonzero=false;for(unsigned i=0;i<32;i++)nonzero|=p[i]!=0;unsigned t,a;if(!azDkcMeta(cx+x,cy+y,&t,&a))return false;if(!nonzero){for(unsigned k=0;k<32;k++)if(azDkcTiles[32*t+k])return false;continue;}total++;if((h>>8&0xfc)==a&&!memcmp(p,azDkcTiles+32*t,32))hit++;}
 if(total<100||hit!=total)return false;azDkcX=cx;azDkcY=cy;azDkcActive=true;return true;}
bool azDkcWorldActive(void){return azDkcActive;}
/* Only motion-verified, non-affine priority-1 horizontal records. No
 * hidden x=240 sentinel, vertical offscreen HUD, or native OAM change. */
bool azDkcWorldSideObj(int affine,int priority,int sx,int sy,int bw,int bh){
 return azDkcActive&&!affine&&priority==1&&sy<160&&sy+bh>0&&sx<280&&sx+bw>-40&&(sx>240||sx+bw<=0);
}
int azDkcWorldIndex(int x,int y){if(!azDkcActive)return -1;unsigned t,a;int wx=azDkcX+x,wy=azDkcY+y;if(!azDkcMeta(wx,wy,&t,&a))return 0;unsigned px=(wx&7)^((a&4)?7:0),py=(wy&7)^((a&8)?7:0);unsigned v=azDkcTiles[t*32+py*4+px/2];unsigned n=(v>>(4*(px&1)))&15;return n?((a>>4)*16+n):0;}
const uint8_t* azDkcWorldImage(void){if(!azDkcActive)return NULL;for(int y=0;y<240;y++)for(int x=0;x<320;x++)azDkcIndexImage[y*320+x]=azDkcWorldIndex(x-40,y-40);return azDkcIndexImage;}
#endif
