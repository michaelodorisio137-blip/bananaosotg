#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

// PI functional bring-up. Transfer latency is an approximation in guest CPU
// steps, not a replacement for the two domains' programmable bus timing.
struct CartridgePi {
    static constexpr uint32_t Base=0x04600000u, RegBytes=0x34;
    static constexpr uint32_t Busy=1, Error=4, Irq=8;
    uint32_t dram=0,bus=0,rd=0,wr=0,status=0;
    std::array<uint32_t,8> domain{};
    bool active() const {return (status&Busy)!=0;}
    bool irq() const {return (status&Irq)!=0;}
    // Only the latched final PI DMA tick accesses this RDRAM span.
    template<class Observe> void beforeTransfer(Observe&& observe)const{
        if(remaining==1)observe(targetDram,unsigned(size),fromCart);
    }
    uint32_t read(uint32_t off) const {
        switch(off){
        case 0:return dram;
        case 4:return bus;
        case 8:return rd;
        case 12:return wr;
        case 16:return status;
        default:return domain.at((off-20)/4);
        }
    }
    void write(uint32_t off,uint32_t value) {
        switch(off){
        case 0:dram=value&0x00ffffffu;return;
        case 4:bus=value&0x1fffffffu;return;
        case 16:
            if(value&1){remaining=0;status&=~(Busy|Error);}
            if(value&2)status&=~Irq;
            return;
        case 8:case 12:
            if(active()){status|=Error;return;}
            (off==8?rd:wr)=value&0x00ffffffu;
            size=std::size_t(value&0x00ffffffu)+1;
            targetDram=dram;targetBus=bus;
            fromCart=(off==12);
            status=(status&~Error)|Busy;
            remaining=8+uint32_t(size/8);
            return;
        default:{
            static constexpr std::array<uint32_t,4> masks{0xff,0xff,0xf,3};
            const auto index=(off-20)/4;
            domain.at(index)=value&masks[index%4];
            return;
        }
        }
    }
    template<class Read,class Write>
    void tick(uint8_t* ram,std::size_t available,Read&& readBus,Write&& writeBus) {
        if(!remaining || --remaining)return;
        status&=~Busy;
        // Initially accept the documented SDK aligned path, and fail closed
        // instead of pretending hardware's misaligned DMA quirks are supported.
        const bool aligned=(targetDram&7)==0 && (targetBus&1)==0 && (size&1)==0;
        if(!aligned || targetDram>available || size>available-targetDram){
            status|=Error|Irq;
            return;
        }
        const bool ok=fromCart?readBus(targetBus,ram+targetDram,size):
                              writeBus(targetBus,ram+targetDram,size);
        if(ok){
            dram=uint32_t(targetDram+size)&0x00ffffffu;
            bus=uint32_t(targetBus+size)&0x1fffffffu;
        }else status|=Error;
        status|=Irq;
    }
private:
    uint32_t remaining=0,targetDram=0,targetBus=0;
    std::size_t size=0;
    bool fromCart=false;
};
