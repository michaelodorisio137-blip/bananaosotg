#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

// Original functional model of the PIF RAM command packets. Device input is
// snapshotted independently of the CPU and rendering; no host mapping yet.
struct Joybus {
    struct Controller {
        bool connected=false;
        uint16_t buttons=0;
        int8_t x=0,y=0;
    };
    static constexpr std::size_t Size=64, Control=Size-1;
    using Packet=std::array<uint8_t,Size>;
    Packet pif{};
    std::array<Controller,4> ports{};

    void exchange() {
        // 01 is the normal command-execute transaction. IPL/CIC commands and
        // serial timing deliberately aren't approximated by this fixture.
        if(pif[Control]!=1)throw std::runtime_error("Unsupported PIF control byte");
        unsigned port=0;
        for(std::size_t cursor=0; cursor<Control;){
            const unsigned tx=pif[cursor++];
            if(tx==0xfe)break;
            if(tx==0xff)continue;
            if(tx==0){++port;continue;}
            if(tx>63 || cursor>=Control)
                throw std::runtime_error("Unsupported PIF packet descriptor");
            auto& status=pif[cursor++];
            const unsigned rx=status&63;
            if(tx+rx>Control-cursor)
                throw std::runtime_error("PIF packet crosses control byte");
            auto* const out=pif.data()+cursor+tx;
            status=uint8_t(rx);
            if(port>=ports.size() || !ports[port].connected){
                status|=0x80;
            }else{
                const auto& pad=ports[port];
                const unsigned cmd=pif[cursor];
                if(tx==1 && rx==3 && (cmd==0 || cmd==0xff)){
                    out[0]=5;out[1]=0;out[2]=2; // standard pad, no accessory
                }else if(tx==1 && rx==4 && cmd==1){
                    out[0]=uint8_t(pad.buttons>>8);
                    out[1]=uint8_t(pad.buttons);
                    out[2]=uint8_t(pad.x);
                    out[3]=uint8_t(pad.y);
                }else{
                    status|=0x80; // no device reply for unimplemented commands
                }
            }
            cursor+=tx+rx;
            ++port;
        }
        pif[Control]=0;
    }
};
