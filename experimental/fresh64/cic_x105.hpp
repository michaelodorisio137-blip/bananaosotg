#pragma once
#include <array>
#include <cstdint>
namespace fresh64::cic {
// Original implementation of the published X-Scale X105 nibble state machine.
// Reference: https://www.emutalk.net/threads/n64-pif-cic-nus-6105-algorithm-finally-reversed.53217/
// The tables are functional hardware-response data, not a game-specific patch.
inline void challenge(std::array<std::uint8_t,64>& pif){
    // High-to-low packed nibble lookup tables.
    constexpr std::uint64_t keys[2]={0x47a7e5e1cf8f6369ull,0x41a7e5e1c98563c9ull};
    unsigned key=11,bank=0;
    for(unsigned i=0;i<30;++i){
        const unsigned shift=(i&1)?0:4,at=0x30+i/2;
        const unsigned digit=(pif[at]>>shift)&15;
        const unsigned reply=(key+5*digit)&15;
        pif[at]=std::uint8_t((pif[at]&~(15u<<shift))|(reply<<shift));
        key=unsigned((keys[bank]>>(4*(15-reply)))&15);
        const bool neg=(reply&8)!=0;
        const unsigned magnitude=(neg?15-reply:reply)&7;
        bool next=(magnitude%3==1)?neg:!neg;
        if(bank&&(reply==1||reply==9))next=true;
        if(bank&&(reply==11||reply==14))next=false;
        bank=unsigned(next);
    }
    pif[0x2e]=pif[0x2f]=pif[0x3f]=0;
}
}
