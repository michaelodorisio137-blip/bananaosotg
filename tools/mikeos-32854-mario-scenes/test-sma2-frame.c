#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "auto-scene.h"
#include "dkc-world.h"
static struct GBA game;
static uint8_t rom[0x100],iw[0x8000],vr[0x18000];
static void put(unsigned a,unsigned n){vr[a]=n;vr[a+1]=n>>8;}
int main(void){
 game.memory.rom=(void*)rom;game.memory.romSize=sizeof rom;game.memory.iwram=(void*)iw;game.video.vram=(void*)vr;
 memcpy(rom+0xac,"AA2E",4);iw[0x2bc6]=0x1e;
 uint16_t *io=game.memory.io;io[0]=0x3e00;io[4]=0xd041;io[5]=0xd442;io[6]=0xd843;io[7]=0xdc44;io[0x40/2]=0xfeff;
 asG=&game;
 for(unsigned y=20;y<25;y++)for(unsigned x=0;x<32;x++)put(0xe000+2*(y*32+x),x%7?0x115d:0x1095);
 memset(vr+0x4000+0x15d*32,0x99,32);
 memset(vr+0x4000+0x95*32,0xaa,32);
 memset(vr+0x4000+0x96*32,0xaa,32);
 memset(vr+0x4000+0x97*32,0xaa,32);
 assert(azSma2FramePrepare());
 unsigned samples=0;
 for(int y=-40;y<200;y++)for(int x=-40;x<280;x++){
  if(x>=0&&x<240&&y>=0&&y<160)continue;
  assert(azSma2FramePixel(x,y)==25||azSma2FramePixel(x,y)==26);samples++;
 }
 put(0xe000+2*20*32,0x1112);assert(!azSma2FramePrepare());
 put(0xe000+2*20*32,0x1095);vr[0x4000+0x95*32]=0;assert(!azSma2FramePrepare());
 printf("SMA2 original decorative frame, %u exterior palette samples, text/transparent tile rejected\n",samples);
}
