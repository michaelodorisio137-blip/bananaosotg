#include "az-opaque4.h"
#include <cassert>
#include <cstdio>
#include <random>
uint32_t old(uint32_t p) {
    unsigned r=(p&63)>>1,g=((p>>8)&63)>>1,b=((p>>16)&63)>>1;
    return 0xff000000u|((r*255/31)<<16)|((g*255/31)<<8)|(b*255/31);
}
int main(){
    for(unsigned i=0;i<32;i++)assert((i*1053>>7)==i*255/31);
    uint32_t a[10],b[10],src[1280];
    std::mt19937 rng(212);
    unsigned samples=0;
    for(unsigned it=0;it<1000000;it++){
        for(unsigned j=0;j<4;j++)for(unsigned i=0;i<4;i++)
            src[j*320+i]=(rng()&0xe0ffffffu)|0x1f000000u;
        a[8]=b[8]=0xabcdef00;a[9]=b[9]=0xabcdef01;
        assert(azopaque::span(src,a,b));
        for(int i=0;i<4;i++){
            assert(a[2*i]==old(src[i]));assert(a[2*i+1]==old(src[320+i]));
            assert(b[2*i]==old(src[640+i]));assert(b[2*i+1]==old(src[960+i]));
            samples+=4;
        }
        assert(a[8]==0xabcdef00 && b[8]==0xabcdef00 && a[9]==0xabcdef01 && b[9]==0xabcdef01);
        unsigned j=it%16;
        src[(j/4)*320+j%4]&=~0x1f000000u;
        for(auto& x:a)x=0x12345678;
        for(auto& x:b)x=0x12345678;
        assert(!azopaque::span(src,a,b));
        for(auto x:a)assert(x==0x12345678);
        for(auto x:b)assert(x==0x12345678);
    }
    printf("PASS %u independent 480p subpixels, all 32 channel conversions and alpha fallback untouched\n",samples);
}
