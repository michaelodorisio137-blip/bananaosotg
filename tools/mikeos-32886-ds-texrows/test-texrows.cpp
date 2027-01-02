#include "GPU_ExpandedBG.h"
#include <array>
#include <cassert>
#include <cstdio>
#include <random>
using melonDS::expandedbg::TexelRow;
int main(){
    std::mt19937 rng(386);
    std::array<std::array<uint8_t,16384>,3> data{};
    unsigned tested=0,reads=0,oldreads=0;
    for(unsigned iteration=0;iteration<200;++iteration){
        for(auto& b:data)for(auto& x:b)x=rng();
        for(unsigned mask=0;mask<8;++mask){
            auto byte=[&](unsigned a){unsigned v=0;for(unsigned bank=0;bank<3;bank++)if(mask&(1<<bank))v|=data[bank][a&16383];return v;};
            auto read32=[&](unsigned a,uint32_t& v){++reads;v=0;for(unsigned i=0;i<4;i++)v|=uint32_t(byte(a+i))<<(8*i);return mask!=0;};
            auto read64=[&](unsigned a,uint64_t& v){++reads;v=0;for(unsigned i=0;i<8;i++)v|=uint64_t(byte(a+i))<<(8*i);return mask!=0;};
            TexelRow row;
            for(int wide=0;wide<2;wide++){
                for(unsigned n=0;n<50;n++){
                    // Mix regular/flip traversal and boundary rows, revisit
                    // texels and change depth at same address.
                    const unsigned a=n==0?16384-(wide?8:4):((rng()%16384)&~(wide?7u:3u));
                    for(unsigned x=0;x<8;x++){
                        unsigned tx=n&1?7-x:x;
                        unsigned want=byte(a+(wide?tx:tx/2));
                        if(!wide)want=(want>>((tx&1)*4))&15;
                        assert(row.index(a,wide,tx,read32,read64)==want);
                        ++tested;
                    }
                    oldreads+=wide?8:4;
                }
            }
        }
    }
    assert(reads<=oldreads/4);
    printf("PASS %u exact 4/8bpp indices, mapped/unmapped/overlap/flip/boundary; %u vs %u mapped calls\n",tested,reads,oldreads);
}
