#!/usr/bin/env python3
import pathlib,sys,subprocess,tempfile
old,new,include=map(pathlib.Path,sys.argv[1:4])
def func(s,name):
 a=s.index('static void azObjRow(');b=s.index('\n}\n',a)+3
 return s[a:b].replace('static void azObjRow(','static void '+name+'(')
s=old.read_text();t=new.read_text()
a=t.index('struct azExteriorObj {');b=t.index('static void azObjRow(',a)
prefix=r'''
#include <mgba/internal/gba/video.h>
#include <mgba-util/memory.h>
#include <mgba/internal/arm/macros.h>
#include <assert.h>
#include <time.h>
#include <stdio.h>
const int GBAVideoObjSizes[16][2]={{8,8},{16,16},{32,32},{64,64},{16,8},{32,8},{32,16},{64,32},{8,16},{8,32},{16,32},{32,64},{0,0},{0,0},{0,0},{0,0}};
unsigned azGbaExtendedLayers=31,phase;
static bool azDkcWorldSideObj(int aff,int pri,int x,int y,int w,int h){return phase%5==2&&!aff&&pri==1&&y<160&&y+h>0&&x<280&&x+w>-40&&(x>240||x+w<=0);}
static bool azAutoSceneObjPosition(unsigned i,uint16_t a,uint16_t b,uint16_t c,int*x,int*y){if(phase%3==1&&i==7){*x=245;*y=-8;return true;}return false;}
static bool azDimpsHudReady(void){return phase%3==0;}
static bool azMario1HudReady(void){return phase%5==0;}
static bool azDimpsHudShift(unsigned i,uint16_t a,uint16_t b,uint16_t c,int*dx,int*dy){if(phase%3==0&&i<2){*dx=-29;*dy=-33;return true;}return false;}
static bool azMario1HudShift(unsigned i,uint16_t a,uint16_t b,uint16_t c,int*dx,int*dy){if(phase%5==0&&i==3){*dx=0;*dy=-40;return true;}return false;}
'''
end=r'''
static unsigned rng=19;
static unsigned next(void){return rng=rng*1664525u+1013904223u;}
static double stamp(void){struct timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return t.tv_sec+t.tv_nsec*1e-9;}
int main(void){
 static uint16_t vr[0x18000/2];union GBAOAM o;struct GBAVideoRenderer r={.vram=vr,.oam=&o};
 for(unsigned i=0;i<sizeof(vr)/2;i++)vr[i]=next()>>16;
 uint16_t a[320],b[320];unsigned samples=0;double oldtime=0,newtime=0;
 for(phase=0;phase<320;phase++){
  for(unsigned i=0;i<128;i++){
   if(phase<160||i>=26){o.obj[i].a=((next()>>16)&0xff00)|((next()>>24)%180);o.obj[i].b=next()>>16;o.obj[i].c=next()>>16;o.obj[i].d=next()>>16;}
   else{o.obj[i].a=(next()>>24)%128;o.obj[i].b=(next()>>24)%208;o.obj[i].c=next()>>16;}
  }
  azObjCacheInvalidate();
  unsigned dc=0x1000|((phase&1)?0x40:0)|((phase%3==0)?3:0);
  unsigned mosaic=(next()>>16);int ox=phase%4==0?3:0,oy=phase%4==0?-2:0;
  r.disableOBJ=phase%13==0;azGbaExtendedLayers=phase%7==0?15:31;
  int origin=phase%2?80:40;
  for(int y=-origin;y<240-origin;y++){
   if(y==50||y==110){o.obj[7].a^=7;o.obj[7].b^=9;o.mat[1].a^=17; vr[(0x10000+2*y)/2]^=0x1111;}
   double t=stamp();oldrow(a,&r,dc,mosaic,y,ox,oy);oldtime+=stamp()-t;
   t=stamp();newrow(b,&r,dc,mosaic,y,ox,oy);newtime+=stamp()-t;
   assert(!memcmp(a,b,sizeof(a)));samples+=320;
  }
 }
 printf("PASS %u exact exterior OBJ samples; live OAM/VRAM mutation, HUD, affine, mosaic, offsets; CPU old %.3f ms, new %.3f ms/frame (%.2fx)\n",samples,oldtime*1000/320,newtime*1000/320,oldtime/newtime);
}
'''
with tempfile.TemporaryDirectory() as d:
 p=pathlib.Path(d)/'test.c';p.write_text(prefix+func(s,'oldrow')+t[a:b]+func(t,'newrow')+end)
 out=pathlib.Path(d)/'test';subprocess.run(['cc','-O3','-I'+str(include),str(p),'-o',str(out)],check=True);subprocess.run([str(out)],check=True)
