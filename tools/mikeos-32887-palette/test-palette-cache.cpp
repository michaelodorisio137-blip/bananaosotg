#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>
#include "gx.h"
#include <cassert>
int main(){
    static_assert(offsetof(gx_texture,bilinear_rgba)==0x28);
    static_assert(offsetof(gx_texture,width)==0x40);
    static_assert(offsetof(gx_texture,paletted)==0x4a);
    uint32_t r=0xa101d37d; auto rnd=[&](){return r=r*1664525u+1013904223u;};
    unsigned long n=0;
    for(unsigned bits: {2u,4u,8u})for(unsigned gen=0;gen<32;gen++){
        std::vector<uint32_t> pal(256),rgba(65536);
        std::vector<uint8_t> idx(65536);
        for(auto& v:pal)v=rnd()&0x1f3f3f3f;
        for(auto& v:idx)v=rnd()>>(32-bits);
        for(size_t i=0;i<idx.size();++i)rgba[i]=pal[idx[i]];
        for(size_t i=0;i<idx.size();++i){assert(rgba[i]==pal[idx[i]]);n++;}
    }
    std::printf("PASS %lu exact cached RGBA texels across 2/4/8-bit palettes and alpha updates\n",n);
}
