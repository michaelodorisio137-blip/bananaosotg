/* SPDX-License-Identifier: MIT
 * Contract boundary/format validation including 640x480 and 68k bus byte order.
 */
#include "framebuffer-3d.h"
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
static unsigned char mem[1024*1024], swapped[1024*1024];
static uint16_t frame[640*480], expected[640*480], saved[640*480];
static void put16(unsigned char *b,unsigned a,unsigned v){b[a]=v;b[a+1]=v>>8;}
static void put32(unsigned char *b,unsigned a,unsigned v){put16(b,a,v);put16(b,a+2,v>>16);}
static unsigned char *init(unsigned w,unsigned h,mfb3d_rect q,unsigned fmt){
    memset(mem,0,sizeof mem);memset(frame,0,w*h*2);
    unsigned stride=fmt==1?w*2:fmt==2?w:(w+1)/2;
    const unsigned src=512,pal=0,base=sizeof mem-64;
    unsigned char *d=mem+base;memcpy(d,mfb3d_magic,16);
    put32(d,16,3);put32(d,20,~3u);put16(d,28,w);put16(d,30,h);
    put16(d,32,q.x);put16(d,34,q.y);put16(d,36,q.w);put16(d,38,q.h);
    put16(d,40,stride);put16(d,42,fmt);put32(d,44,src);put32(d,48,pal);
    for(unsigned i=0;i<256;i++)put16(mem,i*2,(i*1009u)&65535);
    for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++){
        unsigned v=(x/5+y/7+1)&(fmt==3?15:255);
        uint16_t c=(uint16_t)(v*1009u);
        if(fmt==1)put16(mem,src+y*stride+x*2,c);
        if(fmt==2)mem[src+y*stride+x]=v;
        if(fmt==3)mem[src+y*stride+(x>>1)]|=v<<((x&1)*4);
        expected[y*w+x]=c;
        frame[y*w+x]=mfb3d_contains(q,x,y)?c:0x5555;
    }
    memcpy(saved,frame,w*h*2);return d;
}
int main(void){
    for(unsigned s=1;s<=2;s++)for(unsigned fmt=1;fmt<=3;fmt++)for(unsigned flip=0;flip<=1;flip++){
        const unsigned w=320*s,h=240*s,n=w*h;
        mfb3d_rect q={40*s,40*s,240*s,160*s};
        unsigned char *d=init(w,h,q,fmt);
        mfb3d_ram m={mem,sizeof mem,0};
        if(flip){for(unsigned i=0;i<sizeof mem;i++)swapped[i^1]=mem[i];m.p=swapped;m.byte_xor=1;}
        assert(mfb3d_apply(m,frame,w,h,w,q)==n-q.w*q.h);
        assert(!memcmp(frame,expected,n*2));
        for(unsigned y=q.y;y<q.y+q.h;y++)assert(!memcmp(frame+y*w+q.x,saved+y*w+q.x,q.w*2));
        // Break source proof; native center must never change.
        memcpy(frame,saved,n*2);frame[q.y*w+q.x]^=1;uint16_t before=frame[q.y*w+q.x];
        assert(!mfb3d_apply(m,frame,w,h,w,q));
        assert(frame[q.y*w+q.x]==before);
        frame[q.y*w+q.x]^=1;assert(!memcmp(frame,saved,n*2));
        (void)d;
    }
    const unsigned w=320,h=240,n=w*h;
    mfb3d_rect q={40,40,240,160};
    for(unsigned field=0;field<9;field++){
        unsigned char *d=init(w,h,q,1);
        switch(field){
        case 0: d[0]^=1; break;
        case 1:put32(d,20,7);break;
        case 2:put16(d,28,65535);break;
        case 3:put16(d,40,1);break;
        case 4:put32(d,44,0xfffffff0u);break;
        case 5:put16(d,52,0x80);break;
        case 6:put16(d,38,159);break;
        case 7:d[63]=1;break;
        case 8:put16(d,42,7);break;
        }
        mfb3d_ram m={mem,sizeof mem,0};
        assert(!mfb3d_apply(m,frame,w,h,w,q));assert(!memcmp(frame,saved,n*2));
    }
    // Random malformed descriptors; ASan/UBSan in CI. No allocation or guest write.
    uint32_t rng=0x4946472a;
    for(unsigned i=0;i<2000;i++){
        unsigned char *d=init(w,h,q,3);
        for(unsigned j=0;j<10;j++){
            rng=rng*1664525u+1013904223u;unsigned k=24+rng%40;
            rng=rng*1664525u+1013904223u;d[k]^=(rng>>24)|1;
        }
        mfb3d_ram m={mem,sizeof mem,0};
        if(!mfb3d_apply(m,frame,w,h,w,q))assert(!memcmp(frame,saved,n*2));
        else for(unsigned y=q.y;y<q.y+q.h;y++)assert(!memcmp(frame+y*w+q.x,saved+y*w+q.x,q.w*2));
    }
    puts("PASS 12 RGB565/8-bit/4-bit native/68k layouts at 320x240 and 640x480; 9 malformed + 2000 randomized safety fixtures");
}
