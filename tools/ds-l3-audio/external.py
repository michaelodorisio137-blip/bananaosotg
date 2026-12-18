#!/usr/bin/env python3
"""Hotplug USB/Bluetooth evdev pads without replacing built-in DS devices."""
from pathlib import Path
import sys
p=Path(sys.argv[1])/'bananads/src/frontend_kms.cpp'
s=p.read_text()
def rep(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b,1)
rep('#include "cheats.h"','#include <sys/inotify.h>\n#include "cheats.h"')
rep('struct InputDev {\n    int fd = -1;','''struct InputDev {
    int fd = -1;
    std::string node;
    bool external_pad=false, disconnected=false;
    uint32_t held_pad=0, held_stick=0;''')
rep('        dv.fd = fd;\n        bool mt', '''        dv.fd = fd;
        dv.node = e->d_name;
        input_id id{};
        const bool portable_bus=ioctl(fd,EVIOCGID,&id)>=0 &&
            (id.bustype==BUS_USB || id.bustype==BUS_BLUETOOTH);
        dv.external_pad=portable_bus &&
            (bit(keys,BTN_SOUTH)||bit(keys,BTN_EAST)||bit(keys,BTN_GAMEPAD)) &&
            (bit(abs,ABS_HAT0X)||bit(abs,ABS_X)||bit(keys,BTN_DPAD_UP));
        bool mt''')
# Confirmed gamepads can expose multitouch (e.g. DualShock); their gamepad
# node must not be mistaken for a built-in panel touchscreen node.
rep('        if (mt || st) {','        if ((mt || st) && !dv.external_pad) {')
rep('    std::vector<InputDev> devs = open_inputs(touch);','''    int pad_watch=inotify_init1(IN_NONBLOCK|IN_CLOEXEC);
    if(pad_watch>=0 && inotify_add_watch(pad_watch,"/dev/input",
            IN_CREATE|IN_MOVED_TO|IN_DELETE|IN_MOVED_FROM|IN_ATTRIB)<0){
        ::close(pad_watch);pad_watch=-1;
    }
    std::vector<InputDev> devs = open_inputs(touch);''')
rep('        pad_down = 0;\n        hot = false;', '''        pad_down = 0;
        for(auto& d:devs) d.held_pad=d.held_stick=0;
        hot = false;''')
rep('    std::vector<pollfd> pfd;\n    long shown_mark', '''    auto device_pad_set=[&](InputDev& d,int p,bool down){
        const uint32_t mask=1u<<p;
        if(down) d.held_pad|=mask; else d.held_pad&=~mask;
        bool held=false;
        for(const auto& pad:devs) if(!pad.disconnected && (pad.held_pad&mask)){held=true;break;}
        pad_set(p,held);
    };
    std::vector<pollfd> pfd;
    long shown_mark''')
rep('        for (auto& d : devs) pfd.push_back({d.fd, POLLIN, 0});\n        int timeout = 250;', '''        for (auto& d : devs) pfd.push_back({d.fd, POLLIN, 0});
        pfd.push_back({pad_watch,POLLIN,0});
        int timeout = 250;''')
rep('        for (size_t i = 2; i < 2 + devs.size(); i++) {\n            if (!(pfd[i].revents & POLLIN)) continue;\n            InputDev& d = devs[i - 2];', '''        bool pads_changed=false;
        if(pfd.back().revents&POLLIN){
            alignas(inotify_event) char events[4096];
            while(read(pad_watch,events,sizeof events)>0){}
            pads_changed=true;
        }
        for (size_t i = 2; i < 2 + devs.size(); i++) {
            InputDev& d = devs[i - 2];
            if(d.external_pad && (pfd[i].revents&(POLLHUP|POLLERR|POLLNVAL))){
                d.disconnected=true;
                pads_changed=true;
                continue;
            }
            if (!(pfd[i].revents & POLLIN)) continue;''')
rep('                        stick_keys = stick_dpad(d.x, d.y, d.stick);','                        d.held_stick = stick_dpad(d.x, d.y, d.stick);')
rep('''                        pad_set(P_LEFT, x.value < 0);
                        pad_set(P_RIGHT, x.value > 0);''','''                        device_pad_set(d,P_LEFT, x.value < 0);
                        device_pad_set(d,P_RIGHT, x.value > 0);''')
rep('''                        pad_set(P_UP, x.value < 0);
                        pad_set(P_DOWN, x.value > 0);''','''                        device_pad_set(d,P_UP, x.value < 0);
                        device_pad_set(d,P_DOWN, x.value > 0);''')
rep('                    pad_set(p, x.value != 0);','                    device_pad_set(d,p, x.value != 0);')
cpad_pinned = "int cpad_fd=-1;" in s
# Keep pinned analog fds open after a disconnect to prevent an fd-number reuse
# from routing an unrelated new USB/BT device into the emulation thread.
if cpad_pinned:
    rep("pfd.push_back({d.fd, POLLIN, 0});\n        pfd.push_back({pad_watch", 
        "pfd.push_back({d.disconnected?-1:d.fd, POLLIN, 0});\n        pfd.push_back({pad_watch")
in_prefix = "        in_keys = hot ? 0 : keys;" if cpad_pinned else "        in_keys = hot ? 0 : keys | stick_keys;"
rep(in_prefix, '''        if(pads_changed){
            uint32_t lost=0;
            for(auto it=devs.begin();it!=devs.end();){
                if(!it->disconnected){++it;continue;}
                lost|=it->held_pad;
                RETAIN_CPAD_FD
                ::close(it->fd);
                it=devs.erase(it);
            }
            for(int b=0;b<P_COUNT;++b) if(lost&(1u<<b)){
                bool held=false;
                for(const auto& d:devs) if(d.held_pad&(1u<<b)){held=true;break;}
                pad_set(b,held);
            }
            for(auto& d:open_inputs(touch)){
                bool known=false;
                for(const auto& old:devs) if(!old.disconnected && old.node==d.node){known=true;break;}
                if(d.external_pad && !known) devs.push_back(std::move(d));
                else ::close(d.fd);
            }
        }
        stick_keys=0;
        for(const auto& d:devs) if(!d.disconnected) stick_keys|=d.held_stick;
''' + in_prefix)
rep("                RETAIN_CPAD_FD", 
    "                if(it->fd==cpad_fd || it->fd==cpad_right_fd){it->held_pad=it->held_stick=0;++it;continue;}" if cpad_pinned else "")

rep('    for (auto& d : devs) ::close(d.fd);','    if(pad_watch>=0) ::close(pad_watch);\n    for (auto& d : devs) ::close(d.fd);')
p.write_text(s)
