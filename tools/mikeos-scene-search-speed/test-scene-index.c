#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <time.h>
#include "auto-scene-discovery.h"
static uint32_t seed=0x21df96a5;
static unsigned rnd(void){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;}
static double secs(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+1e-9*t.tv_nsec;}
static uint8_t queries[4096][8];
static unsigned lens[4096],caps[4096],counts[4096];
static int expected[4096][64];
static void comparison(uint8_t*data,size_t size){
 struct admem m[3]={{data,size},{NULL,0},{NULL,0}};
 for(unsigned j=0;j<4096;j++){
  lens[j]=3+j%6;caps[j]=j%65;
  if(j%3)memcpy(queries[j],data+rnd()%(size-lens[j]+1),lens[j]);
  else for(unsigned i=0;i<lens[j];i++)queries[j][i]=rnd();
 }
 double a=secs();
 for(unsigned j=0;j<4096;j++)counts[j]=ad_find_linear(m[0],queries[j],lens[j],expected[j],caps[j]);
 double b=secs();assert(adfind_prepare(m,false));
 for(unsigned j=0;j<4096;j++){
  int out[64];unsigned n=ad_find(m[0],queries[j],lens[j],out,caps[j]);
  assert(n==counts[j]);assert(!n||!memcmp(out,expected[j],n*sizeof *out));
 }
 double c=secs();
 printf("PASS %zu bytes: 4096 queries exact, linear %.4fs indexed (including build) %.4fs, %.2fx\n",size,b-a,c-b,(b-a)/(c-b));adfind_finish(false);
}
int main(int argc,char**argv){
 uint8_t*data=malloc(1024*1024);assert(data);
 for(unsigned i=0;i<1024*1024;i++)data[i]=rnd();
 comparison(data,1024*1024);
 memset(data,0x33,32768);comparison(data,32768);
 for(unsigned k=1;k<(unsigned)argc;k++){
  FILE*f=fopen(argv[k],"rb");assert(f);assert(!fseek(f,0,SEEK_END));long n=ftell(f);assert(n>=65536&&n<=8*1024*1024);rewind(f);
  uint8_t*b=malloc(n);assert(b&&fread(b,1,n,f)==(size_t)n);fclose(f);
  comparison(b,n);free(b);
 }
 free(data);
}
