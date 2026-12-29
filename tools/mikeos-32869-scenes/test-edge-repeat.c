#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "scene-edge-repeat.h"
typedef struct { uint16_t map[28][64][2]; bool live[28][64]; int width,height; } Fixture;
static bool readWords(void*o,int x,int y,uint16_t w[2]){
 Fixture*f=o;if(x<0||y<0||x>=f->width||y>=f->height||!f->live[y][x])return false;
 memcpy(w,f->map[y][x],sizeof f->map[y][x]);return true;
}
static bool opacity(void*o,const uint16_t w[2],unsigned x,unsigned y){
 (void)o;(void)x;
 return w[0]==1||w[0]==2||w[1]==3||(w[0]==4&&y>=3)||(w[0]==5&&y==0);
}
static void init(Fixture*f,int width,int height){
 memset(f,0,sizeof *f);f->width=width;f->height=height;
 for(int y=0;y<height;y++)for(int x=0;x<width;x++){f->live[y][x]=true;
  if(y>=height-4)f->map[y][x][0]=1+(x&1);
  if(y==height-5)f->map[y][x][0]=4;
 }
}
int main(void){
 Fixture f;unsigned checks=0;
 for(int width=32;width<=64;width+=32)for(int height=16;height<=28;height+=12){
  init(&f,width,height);SERFloor a[2]={serFloor(&f,readWords,opacity,width,height,0,0,height-1),
     serFloor(&f,readWords,opacity,width,height,1,0,height-1)};
  assert(a[0].valid&&a[1].valid&&a[0].top==(height-5)*8&&a[0].bottom==height*8);
  for(int y=-1;y<height*8+8;y++)for(int x=-40;x<width*8+40;x++){
   int wx=x;bool expected=(x<0||x>=width*8)&&y>=(height-5)*8&&y<height*8;
   assert(serRemap(a,width*8,&wx,y)==expected);
   if(expected)assert(wx==(x<0?0:width*8-16)+ (int)((unsigned)x&15));else assert(wx==x);
   checks++;
  }
  /* A pit, absent live tile, unknown authored bottom or nonrepeat blocks the side. */
  f.map[height-1][2][0]=0;assert(!serFloor(&f,readWords,opacity,width,height,0,0,height-1).valid);
  assert(serFloor(&f,readWords,opacity,width,height,1,0,height-1).valid);
  init(&f,width,height);f.live[height-1][width-3]=false;assert(!serFloor(&f,readWords,opacity,width,height,1,0,height-1).valid);
  assert(!serFloor(&f,readWords,opacity,width,height,0,0,height-2).valid);
  init(&f,width,height);for(int x=0;x<width;x++)f.map[height-5][x][0]=5;
  assert(serFloor(&f,readWords,opacity,width,height,0,0,height-1).top==(height-4)*8);
  init(&f,width,height);for(int x=0;x<width;x++)f.map[height-1][x][0]=0;
  assert(!serFloor(&f,readWords,opacity,width,height,0,0,height-1).valid);
 }
 printf("PASS %u exterior/native coordinate samples; 16px tile phases, solid connected floor, cap and refusal cases\n",checks);
}
