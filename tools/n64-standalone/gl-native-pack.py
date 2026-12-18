from pathlib import Path
import sys
src=Path(sys.argv[1])/'src/BufferCopy'
(src/'NativeRgba16.h').write_text(r'''#pragma once
#include <cstdint>
#include "BlueNoiseTexture.h"
#if defined(__aarch64__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#include <arm_neon.h>
namespace nativeRgba16 {
struct NoiseRows {
    BlueNoiseItem rows[8][64][64];
    NoiseRows() {
        for(unsigned f=0;f<8;++f)
            for(unsigned y=0;y<64;++y)
                for(unsigned x=0;x<64;++x)
                    rows[f][y][x]=blueNoiseTex[f][x][y];
    }
};
inline uint16x8_t rgb5(uint8x8_t p,int8x8_t n) {
    const int16x8_t sum=vaddq_s16(vreinterpretq_s16_u16(vmovl_u8(p)),vmovl_s8(n));
    return vmovl_u8(vshr_n_u8(vqmovun_s16(sum),3));
}
inline void packBlueNoise(const uint32_t* pixels,uint16_t* out,unsigned width,unsigned height,unsigned phase) {
    static_assert(sizeof(BlueNoiseItem)==3,"packed byte RGB dithering");
    static const NoiseRows noise;
    for(unsigned y=0;y<height;++y) {
        const auto* offsets=noise.rows[phase&7][y&63];
        for(unsigned x=0;x<width;x+=8) {
            const auto c=vld4_u8(reinterpret_cast<const uint8_t*>(pixels+x));
            const auto n=vld3_s8(reinterpret_cast<const int8_t*>(offsets+(x&63)));
            auto v=vshlq_n_u16(rgb5(c.val[0],n.val[0]),11);
            v=vorrq_u16(v,vshlq_n_u16(rgb5(c.val[1],n.val[1]),6));
            v=vorrq_u16(v,vshlq_n_u16(rgb5(c.val[2],n.val[2]),1));
            v=vorrq_u16(v,vmovl_u8(vshr_n_u8(vcgt_u8(c.val[3],vdup_n_u8(0)),7)));
            vst1q_u16(out+x,vrev32q_u16(v));
        }
        pixels+=width;
        out+=width;
    }
}
}
#endif
''')
p=src/'ColorBufferToRDRAM.cpp'
s=p.read_text()
inc='#include "BlueNoiseTexture.h"'
assert s.count(inc)==1
s=s.replace(inc,inc+'\n#include "NativeRgba16.h"')
a='''\t\t} else
\t\t\twriteToRdram<u32, u16>(ptr_src, ptr_dst, &ColorBufferToRDRAM::_RGBAtoRGBA16, dummyTester<u32>, 1, width, height, numPixels, _startAddress, m_pCurFrameBuffer->m_startAddress, m_pCurFrameBuffer->m_size);'''
b='''\t\t} else {
#if defined(__aarch64__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
            // Keep native ordering and dither; only complete, aligned rows can use the vector path.
            const bool nativePack = m_pCurFrameBuffer->m_scale == 1.0f &&
                config.frameBufferEmulation.nativeResFactor == 1 && width >= 8 && !(width & 7) &&
                _startAddress == m_pCurFrameBuffer->m_startAddress && !(numPixels % width) &&
                numPixels / width == height && config.generalEmulation.enableDitheringPattern == 0 &&
                config.generalEmulation.rdramImageDitheringMode == Config::bdmBlueNoise &&
                !(config.generalEmulation.hacks & hack_paper_mario_subscreen);
            if (nativePack)
                nativeRgba16::packBlueNoise(ptr_src,ptr_dst,width,height,m_blueNoiseIdx);
            else
#endif
                writeToRdram<u32, u16>(ptr_src, ptr_dst, &ColorBufferToRDRAM::_RGBAtoRGBA16, dummyTester<u32>, 1, width, height, numPixels, _startAddress, m_pCurFrameBuffer->m_startAddress, m_pCurFrameBuffer->m_size);
        }'''
assert s.count(a)==1
p.write_text(s.replace(a,b))
