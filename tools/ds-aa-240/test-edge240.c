#define _POSIX_C_SOURCE 200809L
#include "az-edge240.h"
#include <assert.h>
#include <stdio.h>
#include <time.h>
#define W 320
#define B 16
#define H 240
#define NEAR 0x01000020u
#define FAR  0x02000080u
#define WHITE 0x1f3f3f3fu
#define BLACK 0x1f000000u
static uint32_t img[(H+2)*W], data[(H+2)*W], a[(H+2)*W];
static void reset(void) {
    for(int i=0;i<(H+2)*W;i++){data[i]=BLACK;a[i]=FAR;}
}
static void run(void) {
    for(int y=0;y<H;y+=B) {
        // Each production bin rasterizes its own unfiltered halo.
        uint32_t bin[(B+2)*W];
        memcpy(bin,data+y*W,sizeof bin);
        az240_resolve(bin+W,a+(y+1)*W,W,B,y!=0,y+B<H);
        memcpy(img+(y+1)*W,bin+W,B*W*sizeof(uint32_t));
    }
}
static void put(int x,int y,uint32_t c,uint32_t d) {data[(y+1)*W+x]=c;a[(y+1)*W+x]=d;}
static uint32_t get(int x,int y) {return img[(y+1)*W+x];}
static double ms(void) {struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec*1000.0+t.tv_nsec*1e-6;}
int main(void) {
    // A flat opaque surface must never pick up horizontal marks at a bin boundary.
    // Deliberately simulate 3.0.5's trimmed halos first, and prove this fixture sees them.
    uint32_t trimmed[(B+2)*W], ta[(B+2)*W];
    for(int i=0;i<(B+2)*W;i++){trimmed[i]=WHITE;ta[i]=NEAR;}
    for(int i=0;i<W;i++){trimmed[i]=trimmed[(B+1)*W+i]=0;ta[i]=ta[(B+1)*W+i]=FAR;}
    az240_resolve(trimmed+W,ta+W,W,B,1,1);
    assert(trimmed[W+100]==0x173f3f3fu && trimmed[B*W+100]==0x173f3f3fu);
    reset();
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)put(x,y,WHITE,NEAR);
    run();
    assert(!memcmp(img+W,data+W,W*H*sizeof(uint32_t)));
    puts("PASS: drawn halo rows eliminate 16-line seams on flat opaque surfaces");
    reset();
    for(int y=0;y<H;y++)for(int x=0;x<196;x++)put(x,y,WHITE,NEAR);
    run(); assert(get(195,100)==0x1f2f2f2f && get(194,100)==WHITE && get(196,100)==BLACK);
    for(int edge=15;edge<=16;edge++){
        reset();
        for(int y=0;y<=edge;y++)for(int x=0;x<W;x++)put(x,y,WHITE,NEAR);
        run();assert(get(100,edge)==0x1f2f2f2f && get(100,edge+1)==BLACK && get(100,edge-1)==WHITE);
    }
    reset();
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)put(x,y,(x&1)?WHITE:BLACK,NEAR);
    run();assert(!memcmp(img+W,data+W,W*H*sizeof(uint32_t)));
    reset();
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)
        put(x,y,x<195?WHITE:x==195?0x10212324u:0,x<=195?NEAR:FAR);
    run();assert(get(195,100)==0x10212324u);
    reset();
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)put(x,y,x<195?WHITE:0,x<195?NEAR:FAR);
    run();assert(get(194,100)==0x173f3f3fu && get(195,100)==0);
    puts("PASS: both axes, bin boundaries, unmodified same-ID texture detail, transparent and translucent edges");
    reset();
    for(int y=0;y<H;y++)for(int x=0;x<W;x++)
        if((x+2*y)%28<13)put(x,y,WHITE,NEAR);
    const double start=ms();unsigned sum=0;
    for(int i=0;i<1000;i++) {run();sum+=get((i*13)%W,i%H)&63;}
    printf("Host-only 320x240 dense diagonal fixture (including bin copies): %.3f ms/frame [%u]\n",(ms()-start)/1000,sum);
}
