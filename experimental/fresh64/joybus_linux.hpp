#pragma once
#include "joybus.hpp"
#include "linux_pad.hpp"
namespace fresh64::linux_input {
// Wire data stays in Joybus: only controller snapshots and Pak motor states
// cross this adapter. No fabricated controllers or button presses.
inline unsigned pollJoybus(Joybus& bus,LinuxPads& host){
    host.poll();const auto ports=host.snapshot();
    for(unsigned i=0;i<ports.size();++i){
        const auto& pad=ports[i];bus.ports[i]={pad.connected,pad.buttons,pad.x,pad.y};
        if(!pad.connected)bus.paks[i].motor=false;
    }
    return host.takeGsPresses(0); // GS belongs to the host/cheat handler, never Joybus bits.
}
inline void forwardRumble(const Joybus& bus,LinuxPads& host){
    for(unsigned i=0;i<bus.ports.size();++i){
        const auto& pak=bus.paks[i];
        host.set_rumble(i,bus.ports[i].connected && pak.type==Joybus::Accessory::RumblePak && pak.motor);
    }
}
}
