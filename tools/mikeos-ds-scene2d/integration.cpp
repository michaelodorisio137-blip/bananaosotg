#include <cassert>
#include <cstdio>
#include <cstring>
#include <memory>
#include <ctime>
#include "NDS.h"
#include "GPU_Banana.h"
extern "C" void AzLayerSet(int,int);
using namespace melonDS;
static void fixture(GPU& gpu){
    gpu.MapVRAM_AB(0,0x81);gpu.MapVRAM_AB(1,0x82);
    gpu.MapVRAM_CD(2,0x84);gpu.MapVRAM_CD(3,0x84);
    gpu.ScreensEnabled=true;
    gpu.ScreenSwap=false;
    for(unsigned engine=0;engine<2;++engine){
        auto& g=engine?gpu.GPU2D_B:gpu.GPU2D_A;
        g.Enabled=true;g.DispCnt=0x11100;g.LayerEnable=1;g.OBJEnable=1;g.BlendCnt=0;
        g.BGCnt[0]=0x4800; // 512x256 text map at 0x4000, priority 0
        auto write=[&](unsigned a,u16 v){if(engine)gpu.WriteVRAM_BBG<u16>(a,v);else gpu.WriteVRAM_ABG<u16>(a,v);};
        for(unsigned i=0;i<64;++i)write(0x20+i*2,0x1111);
        for(unsigned block=0;block<2;++block)for(unsigned y=0;y<32;++y)for(unsigned x=0;x<32;++x)
            write(0x4000+block*2048+y*64+x*2,(block==0&&x==2)?2:1);
        // tile 1 red; tile 2 green
        for(unsigned i=0;i<16;++i)write(64+i*2,0x2222);
        gpu.WritePalette<u16>(engine*0x400+2,0x1f);
        gpu.WritePalette<u16>(engine*0x400+4,0x3e0);
        gpu.WritePalette<u16>(engine*0x400+0x202,0x7c00);
        for(unsigned i=0;i<128;++i)gpu.WriteOAM<u16>(engine*0x400+i*8,0x200);
        gpu.WriteOAM<u16>(engine*0x400,20);
        gpu.WriteOAM<u16>(engine*0x400+2,252);
        gpu.WriteOAM<u16>(engine*0x400+4,0);
        for(unsigned i=0;i<32;++i)if(engine)gpu.WriteVRAM_BOBJ<u8>(i,0x11);else gpu.WriteVRAM_AOBJ<u8>(i,0x11);
    }
}
int main(){
    auto nds=std::make_unique<NDS>();
    auto& gpu=nds->GPU;
    auto r=std::make_unique<BananaRenderer>(*nds);
    auto* ren=r.get();
    gpu.SetRenderer(std::move(r));
    fixture(gpu);
    auto frame=[&](int sx){
        gpu.GPU2D_A.BGXPos[0]=gpu.GPU2D_B.BGXPos[0]=sx;
        for(unsigned y=0;y<192;++y){gpu.VCount=y;ren->AzCaptureExterior(y);}
    };
    auto check=[&](bool on){
        unsigned k=ren->AzFront^1;
        for(unsigned screen=0;screen<2;++screen){
            unsigned color=ren->AzPixels[k][screen][24+20][0];
            unsigned obj=ren->AzPixels[k][screen][24+20][32+256];
            // Scene disabled => original backdrop/base is red. Enabled:
            // verified previously native world location x16 has unique green
            // tile, currently absent from native rectangle.
            assert(color==(on?0xff00ff00u:0xffff0000u));
            assert(obj==(on?0xff0000ffu:0xffff0000u));
            // Exterior pass does not write central raster columns.
            for(unsigned y=24;y<216;++y)for(unsigned x=32;x<288;++x)
                assert(ren->AzPixels[k][screen][y][x]==0x12345678u);
        }
    };
    for(unsigned k=0;k<2;++k)for(unsigned s=0;s<2;++s)for(unsigned y=24;y<216;++y)for(unsigned x=32;x<288;++x)ren->AzPixels[k][s][y][x]=0x12345678u;
    AzLayerSet(10,0);frame(16);frame(48);check(false);
    AzLayerSet(10,1);frame(16);frame(48);check(true);
    AzLayerSet(10,0);frame(48);check(false);
    auto cpu=[](){timespec t;clock_gettime(CLOCK_THREAD_CPUTIME_ID,&t);return t.tv_sec+1e-9*t.tv_nsec;};
    for(int on: {0,1,1,0}){
        AzLayerSet(10,on);
        const auto t=cpu();
        for(int n=0;n<120;n++)frame(48+n%16);
        printf("Host synthetic dual-engine scene=%d %.3f ms/frame (no guest)\n",on,1000*(cpu()-t)/120);
    }
    puts("PASS actual 2-engine production AzCaptureExterior scene toggle, unique observed tile and live edge OBJ, 98,304 center pixels untouched");
}
