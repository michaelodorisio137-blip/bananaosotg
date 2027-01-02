#include "GPU_ExpandedBG.h"
#include <array>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <random>
using namespace melonDS::expandedbg;
struct Memory {
    std::array<std::array<uint16_t,8192>,32> a{},b{};
    unsigned mode[32]{};
    explicit Memory(std::mt19937& r) {
        for(unsigned p=0;p<32;++p){
            mode[p]=r()%3;
            for(unsigned i=0;i<8192;++i){a[p][i]=r();b[p][i]=r();}
        }
    }
    const uint8_t* page(unsigned addr,unsigned mask)const{
        unsigned p=(addr>>14)&mask;
        return mode[p]==1?reinterpret_cast<const uint8_t*>(a[p].data()):nullptr;
    }
    bool mapped(unsigned addr,unsigned mask)const{return mode[(addr>>14)&mask]!=0;}
    uint16_t read(unsigned addr,unsigned mask)const{
        unsigned p=(addr>>14)&mask,i=(addr&0x3fff)>>1;
        return mode[p]==2?(a[p][i]|b[p][i]):a[p][i];
    }
    uint64_t fast(unsigned addr,uint16_t* dst,unsigned n,unsigned mask)const{
        return span(addr,dst,n,[&](unsigned x){return page(x,mask);},
                    [&](unsigned x){return mapped(x,mask);},
                    [&](unsigned x){return read(x,mask);});
    }
};
int main(){
    std::mt19937 rnd(32886);
    static Memory m(rnd);
    uint64_t checks=0;
    for(unsigned mask:{7u,31u}){
        for(unsigned i=0;i<100000;++i){
            unsigned x=(rnd()&0x7ffff)&~1u,n=1+rnd()%33;
            if(i%3==0)x=((rnd()%32)<<14)+0x3ff0+(rnd()%8)*2;
            uint16_t a[33],b[33];std::fill_n(a,33,0xdead);std::fill_n(b,33,0xdead);
            uint64_t expected=0;
            for(unsigned j=0;j<n;++j)if(m.mapped(x+j*2,mask)){a[j]=m.read(x+j*2,mask);expected|=uint64_t(1)<<j;}
            assert(m.fast(x,b,n,mask)==expected);
            assert(std::equal(a,a+33,b));checks+=n;
        }
        for(unsigned bc:{0u,0x4000u,0x8000u,0xc000u}){
            unsigned xm=(bc&0x4000)?511:255,ym=(bc&0x8000)?511:255;
            for(unsigned sx=0;sx<512;++sx)for(unsigned sy=0;sy<512;sy+=7){
                unsigned nx=((sx&7u)+255u)/8u+1, map=(rnd()&0xffu)*2048;
                auto address=[&](unsigned xx){return map+((xx>>8)+((sy&ym)>>8)*((bc&0x4000)?2:1))*2048+(((sy&ym)&255)>>3)*64+((xx&255)>>3)*2;};
                uint16_t a[33]{},b[33]{};uint64_t expected=0;
                for(unsigned tx=0;tx<nx;++tx){
                    auto addr=address(((sx&~7u)+tx*8u)&xm);
                    if(m.mapped(addr,mask)){a[tx]=m.read(addr,mask);expected|=uint64_t(1)<<tx;}
                }
                auto got=textRow(sx,xm,nx,b,address,[&](unsigned addr,uint16_t* dst,unsigned n){return m.fast(addr,dst,n,mask);});
                assert(got==expected);assert(std::equal(a,a+33,b));checks+=nx;
            }
        }
    }
    std::printf("PASS %llu exact tile words, mask bits, bank overlaps, both engine address domains, page and screenblock wrap\n",(unsigned long long)checks);
}
