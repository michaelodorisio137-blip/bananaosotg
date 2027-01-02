#include "az-bin-index.h"
#include "az-copy2.h"
#include <cstdio>
#include <cassert>
#include <chrono>
#include <random>
#include <cstring>
#include <array>
using namespace azbin;
using Clock=std::chrono::steady_clock;
static void ref(std::array<std::vector<unsigned>,MaxBins>& r,const std::vector<uint32_t>& yr,unsigned bl,unsigned h,unsigned nb) {
    for(unsigned b=0;b<nb;b++){
        r[b].clear();unsigned y=b*bl,t=y?y-1:0,e=std::min(y+bl+1,h);
        for(unsigned i=0;i<yr.size();i++)if((yr[i]>>16)>t&&(yr[i]&65535)<e)r[b].push_back(i);
    }
}
int main(){
    std::mt19937 rng(95284);unsigned long long overlaps=0;
    for(unsigned scale:{1,2}){
        unsigned h=240*scale,bl=16*scale;Index idx;
        std::array<std::vector<unsigned>,MaxBins> r;
        std::vector<uint32_t> yr(2048);
        for(unsigned frame=0;frame<2000;frame++){
            unsigned op=rng()%2049;
            for(auto& v:yr){unsigned t=rng()%(h+45),e=rng()%(h+45);if(frame&1)e=t+rng()%24;v=t|(e<<16);}
            idx.build(yr.data(),yr.size(),op,bl,h,15);ref(r,yr,bl,h,15);
            for(unsigned b=0;b<15;b++){
                assert(idx.bins[b]==r[b]);
                assert(idx.opaque[b]==std::lower_bound(r[b].begin(),r[b].end(),op)-r[b].begin());
                overlaps+=r[b].size();
            }
        }
        double old=0,fast=0;unsigned long long check=0;
        for(unsigned f=0;f<1600;f++){
            for(auto& v:yr){unsigned t=rng()%h,e=t+1+rng()%20;v=t|(e<<16);}
            auto s=Clock::now();ref(r,yr,bl,h,15);auto m=Clock::now();
            idx.build(yr.data(),yr.size(),1024,bl,h,15);auto e=Clock::now();
            old+=std::chrono::duration<double,std::milli>(m-s).count();
            fast+=std::chrono::duration<double,std::milli>(e-m).count();
            for(unsigned b=0;b<15;b++){assert(idx.bins[b]==r[b]);check+=idx.bins[b].size();}
        }
        printf("INDEX %up baseline %.3f ms indexed %.3f ms ratio %.3f exact %llu\n",scale*240,old,fast,old/fast,check);
    }
    for(unsigned n=0;n<=320;n++){
        std::array<uint32_t,322> src;std::array<uint32_t,644> a,b,c,d;
        for(auto& v:src)v=rng();
        a.fill(0xdeadbeef);b=a;c=a;d=a;
        azcopy::duplicate(src.data()+1,a.data()+1,b.data()+1,n);
        for(unsigned i=0;i<n;i++)c[1+2*i]=c[2+2*i]=d[1+2*i]=d[2+2*i]=src[i+1];
        assert(a==c&&b==d);
    }
    printf("PASS %llu exact overlapping polygon records, opaque/translucent order, 321 expanded scanline lengths\n",overlaps);
}
