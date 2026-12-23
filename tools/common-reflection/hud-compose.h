#pragma once
#include <stdint.h>
/* Straight alpha RGBA8, little endian. Blend text over panel without
 * drawing through magenta transparency key. Used only on dirty HUD. */
static inline uint32_t rf_hud_over(uint32_t dst,uint32_t src){
    unsigned sa=src>>24,da=dst>>24;
    if(!sa)return dst;
    if(sa==255||!da)return src;
    unsigned oa=sa+(da*(255-sa)+127)/255;
    uint32_t out=oa<<24;
    for(unsigned shift=0;shift<24;shift+=8){
        unsigned s=(src>>shift)&255,d=(dst>>shift)&255;
        unsigned n=s*sa*255+d*da*(255-sa),den=oa*255;
        unsigned v=(n+den/2)/den;if(v>255)v=255;
        out|=(uint32_t)v<<shift;
    }
    return out;
}
