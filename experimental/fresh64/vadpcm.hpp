#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
// N64 VADPCM Q11 format: https://www.moria.us/vadpcm/codec
// ADP5 wire packing documented by Zelda's sampleconv reconstruction:
// https://github.com/zeldaret/oot/blob/main/tools/audio/sampleconv/src/codec/vadpcm.c
namespace fresh64::audio {
enum class VadpcmPacking : unsigned { Adp5=2, Adp9=4 };
using VadpcmHistory=std::array<std::int16_t,8>;
using VadpcmFrame=std::array<std::int16_t,16>;
constexpr bool decodeVadpcm(VadpcmPacking pack,const std::uint8_t* data,std::size_t bytes,
                            const std::int16_t* book,std::size_t coefficients,
                            unsigned order,unsigned predictors,VadpcmHistory& history,VadpcmFrame& out){
    const unsigned bits=static_cast<unsigned>(pack);
    if((bits!=2 && bits!=4) || !data || bytes!=1+2*bits ||
       order>8 || !predictors || predictors>16 ||
       coefficients!=std::size_t(order)*predictors*8 || (coefficients && !book))return false;
    const unsigned index=data[0]&15u,scale=data[0]>>4;
    if(index>=predictors || scale>16-bits)return false;
    const unsigned perByte=8/bits,levels=1u<<bits;
    const std::size_t base=std::size_t(index)*order*8;
    for(unsigned block=0;block<2;++block){
        std::array<std::int32_t,8> residual{};
        for(unsigned i=0;i<8;++i){
            const unsigned j=block*8+i;
            const unsigned u=(data[1+j/perByte]>>(8-bits*(1+j%perByte)))&(levels-1);
            residual[i]=(int(u)-int((u>=levels/2)?levels:0))*int(1u<<scale);
            std::int64_t q11=std::int64_t(residual[i])*2048;
            for(unsigned k=0;k<order;++k)q11+=std::int64_t(history[8-order+k])*book[base+k*8+i];
            if(order)for(unsigned k=0;k<i;++k)q11+=std::int64_t(residual[k])*book[base+(order-1)*8+i-1-k];
            const auto sample=q11/2048-(q11%2048<0?1:0);
            out[j]=static_cast<std::int16_t>(sample<-32768?-32768:sample>32767?32767:sample);
        }
        for(unsigned i=0;i<8;++i)history[i]=out[8*block+i];
    }
    return true;
}
}
