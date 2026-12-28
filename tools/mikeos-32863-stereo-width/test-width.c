#define _POSIX_C_SOURCE 200809L
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "stereo-width.h"
static uint64_t ns(void){struct timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return (uint64_t)t.tv_sec*1000000000ull+t.tv_nsec;}
int main(void){
 uint32_t z=0x19740312;unsigned clipped=0;
 for(int x=-32768;x<=32767;x++){int16_t a,b;mikeos_width_pair(x,x,MIKEOS_WIDTH_Q,&a,&b);assert(a==x&&b==x);}
 for(unsigned i=0;i<2000000;i++){
  z=z*1664525u+1013904223u;int16_t l=z>>16;z=z*1664525u+1013904223u;int16_t r=z>>16;
  int16_t a,b,c,d;mikeos_width_pair(l,r,MIKEOS_WIDTH_Q,&a,&b);mikeos_width_pair(l,r,0,&c,&d);
  assert(c==l&&d==r);assert((int)a+b==(int)l+r);
  assert(abs((int)a-b)>=abs((int)l-r));
  if(l>r)assert(a>=l&&b<=r);
  if(l<r)assert(a<=l&&b>=r);
  clipped+=(a==32767||a==-32768||b==32767||b==-32768);
 }
 struct mikeos_width w={0};mikeos_width_set(&w,true,48000,false);assert(w.ramp==240);
 int16_t in[1024],out[1024],ref[1024],left[512],right[512];
 for(unsigned i=0;i<512;i++){left[i]=(int16_t)(i*101);right[i]=(int16_t)(10000-i*31);in[2*i]=left[i];in[2*i+1]=right[i];}
 mikeos_width_run(&w,(unsigned char*)in,(unsigned char*)in+2,4,4,(unsigned char*)out,(unsigned char*)out+2,4,4,512);
 assert(w.gain==MIKEOS_WIDTH_Q&&!w.ramp);
 for(unsigned i=0;i<512;i++){assert((int)out[2*i]+out[2*i+1]==(int)left[i]+right[i]);if(i>=240){int16_t a,b;mikeos_width_pair(left[i],right[i],MIKEOS_WIDTH_Q,&a,&b);assert(a==out[2*i]&&b==out[2*i+1]);}}
 mikeos_width_set(&w,true,48000,true);
 mikeos_width_run(&w,(unsigned char*)left,(unsigned char*)right,2,2,(unsigned char*)ref,(unsigned char*)ref+2,4,4,512);
 mikeos_width_run(&w,(unsigned char*)in,(unsigned char*)in+2,4,4,(unsigned char*)in,(unsigned char*)in+2,4,4,512);assert(!memcmp(in,ref,sizeof in));
 mikeos_width_set(&w,false,48000,false);
 mikeos_width_run(&w,(unsigned char*)left,(unsigned char*)right,2,2,(unsigned char*)out,(unsigned char*)out+2,4,4,512);
 assert(!mikeos_width_active(&w));for(unsigned i=240;i<512;i++)assert(out[2*i]==left[i]&&out[2*i+1]==right[i]);
 static int16_t pcm[96000],dst[96000];uint64_t digest=0;
 for(unsigned i=0;i<96000;i++){z=z*1664525u+1013904223u;pcm[i]=(int16_t)(z>>16);}
 mikeos_width_set(&w,true,48000,true);uint64_t lo=ns();
 for(unsigned n=0;n<100;n++){mikeos_width_run(&w,(unsigned char*)pcm,(unsigned char*)pcm+2,4,4,(unsigned char*)dst,(unsigned char*)dst+2,4,4,48000);digest+=dst[n];}
 double ms=(ns()-lo)/1e6/100;
 printf("2,000,000 exact-sum pairs, 65,536 mono, bounded integer headroom (%u limits), ramp/planar/in-place PASS; CPU %.3f ms per second 48 kHz stereo (%llu)\n",clipped,ms,(unsigned long long)digest);
}
