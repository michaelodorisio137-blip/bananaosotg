#ifndef MIKEOS_SCENE_EDGE_REPEAT_H
#define MIKEOS_SCENE_EDGE_REPEAT_H
#include <stdbool.h>
#include <stdint.h>
/* Presentation-only border extension. A provider must supply real room bounds
 * and an already authenticated native map. Never inspect a composed image. */
typedef bool (*SERWords)(void*,int,int,uint16_t[2]);
typedef bool (*SERInk)(void*,const uint16_t[2],unsigned,unsigned);
typedef struct { int top, bottom, sx; bool valid; } SERFloor;
static inline SERFloor serFloor(void*ctx,SERWords words,SERInk ink,int cols,int rows,int side,
                                int minCachedY,int maxCachedY){
 SERFloor p={0};if(cols<8||rows<3||maxCachedY<rows-1||minCachedY>rows-3)return p;
 int start=side?cols-8:0;
 if(start&1)return p; /* preserve exact 16-pixel phase */
 int solid=0;
 for(int y=rows-1;y>=minCachedY&&y>=rows-8;y--){
  uint16_t w[2][2],a[2];
  if(!words(ctx,start,y,w[0])||!words(ctx,start+1,y,w[1]))break;
  bool periodic=true;
  for(int x=start+2;x<start+8;x++){
   if(!words(ctx,x,y,a)||a[0]!=w[x&1][0]||a[1]!=w[x&1][1]){periodic=false;break;}
  }
  if(!periodic)break;
  bool opaque=true,suffix=true,closed=false,any=false;
  for(unsigned py=0;py<8;py++){
   bool line=true;
   for(unsigned px=0;px<16;px++)line&=ink(ctx,w[px/8],px&7,py);
   opaque&=line;
   if(line){closed=true;any=true;}else if(closed)suffix=false;
  }
  if(opaque){solid++;p.top=y*8;continue;}
  /* Optional grass/surface cap, never a floating strip or hole. */
  if(solid>=3&&suffix&&any)p.top=y*8;
  break;
 }
 if(solid<3)return (SERFloor){0};
 p.bottom=rows*8;p.sx=(side?cols-2:0)*8;p.valid=true;return p;
}
static inline bool serRemap(const SERFloor floors[2],int width,int*wx,int wy){
 int side=*wx<0?0:*wx>=width?1:-1;if(side<0)return false;
 const SERFloor*p=&floors[side];
 if(!p->valid||wy<p->top||wy>=p->bottom)return false;
 *wx=p->sx+((unsigned)*wx&15u);return true;
}
#endif
