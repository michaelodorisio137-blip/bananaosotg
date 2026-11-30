#!/usr/bin/env python3
"""Enable evdev relative USB/Bluetooth mice in the original native UI."""
from pathlib import Path
import sys
root=Path(sys.argv[1])/"ui/src"
def replace(name,a,b):
    p=root/name;s=p.read_text()
    if b in s:return
    if s.count(a)!=1:raise SystemExit("Input source mismatch: "+name+" "+repr(a))
    p.write_text(s.replace(a,b,1))
replace("input.h","bool touch = false, pointer = false;","bool touch = false, pointer = false, relative = false;")
replace("input.cpp","\t\t\tDev dv;","\t\t\tunsigned long rel[REL_MAX / (8 * sizeof(long)) + 1] = {};\n\t\t\tioctl(fd, EVIOCGBIT(EV_REL, sizeof rel), rel);\n\t\t\tDev dv;")
replace("input.cpp","\t\t\tif (mt || st)","""            bool mouse = !mt && !st && testBit(rel, REL_X) && testBit(rel, REL_Y) && testBit(keys, BTN_LEFT);
            if (mouse) {
                dv.touch = dv.pointer = dv.relative = true;
                dv.screen = 1;
                dv.minX = dv.minY = 0;
                dv.maxX = pw-1; dv.maxY = ph-1;
                dv.x = pw/2; dv.y = ph/2;
            }
            else if (mt || st)""")
replace("input.cpp","\t\t\t\t\tif (e.type == EV_ABS && (e.code == ABS_MT_POSITION_X || e.code == ABS_X))","""                    if (dv->relative && e.type == EV_REL && e.code == REL_X) {
                        dv->x = std::max(0,std::min(pw-1,dv->x+e.value)); dv->moved=true;
                    }
                    else if (dv->relative && e.type == EV_REL && e.code == REL_Y) {
                        dv->y = std::max(0,std::min(ph-1,dv->y+e.value)); dv->moved=true;
                    }
                    else if (dv->relative && e.type == EV_REL && e.code == REL_WHEEL && e.value) {
                        InputEvent o; o.key=e.value>0?Key::UP:Key::DOWN;
                        o.type=InputEvent::PRESS; sink1(o,e); o.type=InputEvent::RELEASE; sink1(o,e);
                    }
                    else if (dv->relative && e.type == EV_KEY && e.code == BTN_RIGHT && e.value != 2) {
                        InputEvent o; o.key=Key::B; o.type=e.value?InputEvent::PRESS:InputEvent::RELEASE; sink1(o,e);
                    }
                    else if (e.type == EV_ABS && (e.code == ABS_MT_POSITION_X || e.code == ABS_X))""")
print("RG DS relative mouse evdev: bottom screen clicks/drags, wheel navigation, right-button back.")
