#include "linux_pad.hpp"
#include <stdexcept>
#include <iostream>

using namespace fresh64::linux_input;
static void require(bool ok,const char* what){if(!ok)throw std::runtime_error(what);}
static input_event evt(unsigned type,unsigned code,int value=0){
    input_event e{};
    e.type=std::uint16_t(type);e.code=std::uint16_t(code);e.value=value;
    return e;
}
static input_absinfo axis(int min,int max,int value=0,int flat=0){
    input_absinfo a{};a.minimum=min;a.maximum=max;a.value=value;a.flat=flat;return a;
}
int main(){
    const auto report=evt(EV_SYN,SYN_REPORT);
    PadEvents handheld;
    handheld.connect(true);
    handheld.axis(ABS_X,axis(-32768,32767));
    handheld.axis(ABS_Y,axis(-32768,32767));
    handheld.axis(ABS_RX,axis(-32768,32767));
    handheld.axis(ABS_RY,axis(-32768,32767));
    handheld.axis(ABS_HAT0X,axis(-1,1));
    handheld.axis(ABS_HAT0Y,axis(-1,1));
    handheld.feed(evt(EV_KEY,BTN_EAST,1));
    handheld.feed(evt(EV_KEY,BTN_TL2,1));
    handheld.feed(evt(EV_KEY,BTN_TR2,1));
    handheld.feed(evt(EV_KEY,BTN_THUMBR,1));
    handheld.feed(evt(EV_ABS,ABS_X,-32768));
    handheld.feed(evt(EV_ABS,ABS_Y,-32768));
    handheld.feed(evt(EV_ABS,ABS_RX,32767));
    handheld.feed(evt(EV_ABS,ABS_RY,-32768));
    handheld.feed(evt(EV_ABS,ABS_HAT0X,-1));
    require(handheld.snapshot().connected && handheld.snapshot().buttons==0,
            "partial kernel packet should not be published");
    handheld.feed(report);
    auto s=handheld.snapshot();
    require(handheld.takeMenu()&&!handheld.takeMenu(),"R3 opens the host menu exactly once");
    handheld.feed(evt(EV_KEY,BTN_THUMBR,0));handheld.feed(report);
    handheld.feed(evt(EV_KEY,BTN_MODE,1));handheld.feed(report);
    handheld.feed(evt(EV_KEY,BTN_MODE,0));handheld.feed(report);
    require(handheld.takeMenu()&&s.buttons==handheld.snapshot().buttons,"Menu tap survives one polling interval without a Joybus bit");
    handheld.feed(evt(EV_KEY,KEY_F1,1));handheld.feed(report);
    require(handheld.takeMenu(),"Alternate menu key");
    handheld.feed(evt(EV_KEY,KEY_F1,2));handheld.feed(report);
    require(!handheld.takeMenu(),"Menu key repeat suppressed");
    handheld.feed(evt(EV_KEY,KEY_F1,0));handheld.feed(report);
    handheld.endMenu();
    require(!(handheld.snapshot().buttons&A),"Resume must consume A");
    handheld.feed(report);require(!(handheld.snapshot().buttons&A),"Held A leaked on resume");
    handheld.feed(evt(EV_KEY,BTN_EAST,0));handheld.feed(report);
    handheld.feed(evt(EV_KEY,BTN_EAST,1));handheld.feed(report);
    require(handheld.snapshot().buttons==s.buttons,"Fresh A must work after resuming");
    require(s.buttons==(A|Z|CRight|CUp|Left) && s.x==-80 && s.y==80,"RG DS wire mapping");
    handheld.feed(evt(EV_KEY,BTN_TR2,0));handheld.feed(report);
    require(handheld.snapshot().buttons&CRight,"right stick still holds C-right after R2 release");
    handheld.feed(evt(EV_ABS,ABS_RX,0));handheld.feed(report);
    require(!(handheld.snapshot().buttons&CRight),"C-right releases when right stick centers");
    handheld.feed(evt(EV_KEY,BTN_TL2,0));handheld.feed(evt(EV_KEY,BTN_TR2,1));handheld.feed(report);
    require((handheld.snapshot().buttons&Z)&&!(handheld.snapshot().buttons&CRight),"R2 is Z, never C-right");
    handheld.feed(evt(EV_KEY,BTN_WEST,1));handheld.feed(evt(EV_KEY,BTN_TR2,0));handheld.feed(report);
    require(handheld.snapshot().buttons&Z,"Y independently maps to Z");
    handheld.feed(evt(EV_KEY,BTN_WEST,0));handheld.feed(report);
    require(!(handheld.snapshot().buttons&Z),"all Z sources released");
    handheld.feed(evt(EV_KEY,BTN_SOUTH,1));handheld.feed(evt(EV_KEY,BTN_NORTH,1));handheld.feed(report);
    require(handheld.snapshot().buttons&B,"B and X map to B");
    handheld.feed(evt(EV_KEY,BTN_NORTH,0));handheld.feed(report);
    require(handheld.snapshot().buttons&B,"releasing X preserves held B");
    handheld.feed(evt(EV_KEY,BTN_SOUTH,0));handheld.feed(evt(EV_ABS,ABS_RX,-32768));handheld.feed(evt(EV_ABS,ABS_RY,32767));
    handheld.feed(evt(EV_KEY,BTN_TL,1));handheld.feed(evt(EV_KEY,BTN_TR,1));handheld.feed(report);
    require((handheld.snapshot().buttons&(B|L|R|CUp|CDown|CLeft|CRight))==(L|R|CDown|CLeft),"L/R pass-through and all C directions");
    handheld.feed(evt(EV_KEY,BTN_DPAD_LEFT,1));
    handheld.feed(evt(EV_ABS,ABS_HAT0X,0));handheld.feed(report);
    require(handheld.snapshot().buttons&Left,"D-pad sources must also be independent");
    handheld.feed(evt(EV_SYN,SYN_DROPPED));
    handheld.feed(evt(EV_KEY,BTN_EAST,0));
    require(handheld.feed(report),"lost evdev events require a new kernel snapshot");
    require(handheld.snapshot().buttons&A,"must ignore events after overrun");
    handheld.key(BTN_EAST,false);handheld.axis(ABS_X,axis(-32768,32767,3500));
    handheld.resynced();
    require(!(handheld.snapshot().buttons&A) && handheld.snapshot().x==0,"kernel resync and dead zone");
    const auto prior=handheld.snapshot().buttons;
    handheld.feed(evt(EV_KEY,BTN_SELECT,1));handheld.feed(report);
    require(handheld.snapshot().gs && handheld.snapshot().buttons==prior && handheld.takeGsPresses()==1,"Select emits GS without a Joybus bit");
    handheld.feed(evt(EV_KEY,BTN_SELECT,2));handheld.feed(report);
    require(handheld.takeGsPresses()==0,"held Select does not repeat GS presses");
    handheld.feed(evt(EV_KEY,BTN_SELECT,0));handheld.feed(report);
    handheld.feed(evt(EV_KEY,BTN_SELECT,1));handheld.feed(report);
    handheld.feed(evt(EV_KEY,BTN_SELECT,0));handheld.feed(report);
    require(!handheld.snapshot().gs && handheld.takeGsPresses()==1,"short GS tap is latched until consumed");
    handheld.feed(evt(EV_KEY,BTN_THUMBL,1));handheld.feed(report);
    require(handheld.takeFilterPresses()==1&&handheld.snapshot().buttons==prior,"L3 latched filter change without Joybus bit");
    handheld.feed(evt(EV_KEY,BTN_THUMBL,2));handheld.feed(report);
    require(handheld.takeFilterPresses()==0,"held L3 does not repeat");
    handheld.disconnect();
    require(!handheld.snapshot().connected && !handheld.snapshot().buttons && !handheld.snapshot().y,
            "disconnect must clear analog and digital state");
    handheld.feed(evt(EV_KEY,BTN_EAST,1));handheld.feed(report);
    require(!handheld.snapshot().connected && !handheld.snapshot().buttons,"disconnected events ignored");
    PadEvents external;
    external.connect(false);
    external.axis(ABS_X,axis(0,255,127));
    external.axis(ABS_Y,axis(0,255,127));
    external.axis(ABS_Z,axis(0,255,0));
    external.feed(evt(EV_KEY,BTN_SOUTH,1));
    external.feed(evt(EV_KEY,BTN_EAST,1));
    external.feed(evt(EV_ABS,ABS_Z,180));
    external.feed(evt(EV_ABS,ABS_X,255));
    external.feed(evt(EV_ABS,ABS_Y,255));
    external.feed(report);
    const auto e=external.snapshot();
    require(e.buttons==(A|B|Z) && e.x==80 && e.y==-80,
            "external face buttons, analog Z, and unsigned axes");
    LinuxPads none("/nonexistent/fresh64-evdev-dev");
    none.poll();
    for(const auto& empty : none.snapshot())require(!empty.connected,"no false connection");
    require(!none.set_rumble(0,true) && !none.set_rumble(4,true),"no fake rumble support");
    std::cout<<"PASS: evdev input snapshots, stock RG DS face binds, C-stick, resync, hot removal state\n";
}
