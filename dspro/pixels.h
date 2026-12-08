// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <cstddef>
#if defined(__aarch64__)
#include <arm_neon.h>
#endif
namespace dspro {
template<bool GBA> inline uint32_t scalar(uint32_t v) {
    constexpr unsigned shift=GBA?5:6, mask=GBA?31:63;
    const auto channel=[](unsigned c) {return (c*(GBA?2:1))*255/63;};
    return 0xff000000u | channel(v&mask) | (channel((v>>shift)&mask)<<8)
        | (channel((v>>(2*shift))&mask)<<16);
}
#if defined(__aarch64__)
inline uint32x4_t expand6(uint32x4_t x) {
    // Exactly floor(x*255/63), not approximate bit replication.
    // Exact for all 64 input values; no approximate bit replication.
    return vshrq_n_u32(vmulq_n_u32(x,4145),10);
}
template<bool GBA> inline uint32x4_t convert(uint32x4_t v) {
    const auto mask=vdupq_n_u32(GBA?31:63);
    auto r=vandq_u32(v,mask);
    auto g=vandq_u32(vshrq_n_u32(v,GBA?5:6),mask);
    auto b=vandq_u32(vshrq_n_u32(v,GBA?10:12),mask);
    // Fold RGB5-to-RGB6 doubling into the exact expansion multiplier.
    const auto expand=[](uint32x4_t c) {
        if constexpr (GBA) return vshrq_n_u32(vmulq_n_u32(c,8290),10);
        else return expand6(c);
    };
    return vorrq_u32(vdupq_n_u32(0xff000000u),vorrq_u32(expand(r),
      vorrq_u32(vshlq_n_u32(expand(g),8),vshlq_n_u32(expand(b),16))));
}
#endif
template<bool GBA, bool Double=false> inline void row(uint32_t* dst,const uint32_t* src,size_t n) {
    size_t i=0;
#if defined(__aarch64__)
    for(;i+4<=n;i+=4){
        auto c=convert<GBA>(vld1q_u32(src+i));
        if constexpr (Double) {
            const uint32x4x2_t pair = {{c,c}};
            vst2q_u32(dst+2*i,pair);
        }
        else vst1q_u32(dst+i,c);
    }
#endif
    for(;i<n;++i){const auto c=scalar<GBA>(src[i]);if(Double){dst[2*i]=c;dst[2*i+1]=c;}else dst[i]=c;}
}
struct Layout { unsigned width,height,x,y; };
// Geometry contract only; missing exterior pixels must come from real scene data.
constexpr Layout layout(bool gba,unsigned scale) {
    return {320*scale,240*scale,(gba?40u:32u)*scale,(gba?40u:24u)*scale};
}
}
