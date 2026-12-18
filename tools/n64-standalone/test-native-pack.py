from pathlib import Path
import os, subprocess, tempfile
src=Path(os.environ.get('GLIDEN64_SOURCE','GLideN64'))/'src/BufferCopy'
full=(src/'ColorBufferToRDRAM.cpp').read_text()
scalar=full[full.index('u16 ColorBufferToRDRAM::_RGBAtoRGBA16('):full.index('u32 ColorBufferToRDRAM::_RGBAtoRGBA32(')]
source=r'''
#include "WriteToRDRAM.h"
#include "NativeRgba16.h"
#include <algorithm>
#include <cstdio>
#include <vector>
struct Config {
    enum BufferDitheringMode { bdmDisable, bdmBayer, bdmMagicSquare, bdmBlueNoise };
    struct { unsigned enableDitheringPattern=0, hacks=0; BufferDitheringMode rdramImageDitheringMode=bdmBlueNoise; } generalEmulation;
    struct { unsigned nativeResFactor=1; } frameBufferEmulation;
} config;
constexpr unsigned hack_paper_mario_subscreen=1;
struct ColorBufferToRDRAM {
    union RGBA { struct {u8 r,g,b,a;}; u32 raw; };
    static unsigned m_blueNoiseIdx;
    static u16 _RGBAtoRGBA16(u32,u32,u32);
};
unsigned ColorBufferToRDRAM::m_blueNoiseIdx;
''' +scalar+r'''
int main(){
    for(unsigned w: {8u,64u,72u,320u,640u}) {
      const unsigned h=131;
      std::vector<u32> pixels(w*h);
      std::vector<u16> expected(w*h+4,0xa5a5), actual(expected);
      u32 state=23;
      for(size_t i=0;i<pixels.size();++i) {
        state=state*1664525u+1013904223u;
        const u32 boundary[]={0,1,2,3,4,7,8,15,248,251,252,253,254,255};
        const auto c=boundary[i%(sizeof(boundary)/sizeof(*boundary))];
        pixels[i]=i%7==0?0:i%7==1?0xffffff00u:(i&1)?state:((state&0xff000000)|c|(c<<8)|(c<<16));
      }
      for(unsigned phase=0;phase<8;++phase) {
        ColorBufferToRDRAM::m_blueNoiseIdx=phase;
        writeToRdram<u32,u16>(pixels.data(),expected.data()+2,&ColorBufferToRDRAM::_RGBAtoRGBA16,dummyTester<u32>,1,w,h,w*h,0,0,2);
        nativeRgba16::packBlueNoise(pixels.data(),actual.data()+2,w,h,phase);
        if(expected!=actual) return 1;
      }
    }
    puts("AArch64 NEON conversion matches original scalar RGBA5551, including phase, byte order and output sentinels.");
}
'''
with tempfile.TemporaryDirectory() as d:
    cpp=Path(d)/'check.cpp'; exe=Path(d)/'check'; cpp.write_text(source)
    subprocess.run([os.environ.get('CXX','aarch64-linux-gnu-g++'),'-std=c++17','-O3','-mcpu=cortex-a55','-static','-I',str(src),str(cpp),str(src/'BlueNoiseTexture.cpp'),'-o',str(exe)],check=True)
    subprocess.run([os.environ.get('QEMU','qemu-aarch64'),str(exe)],check=True)
