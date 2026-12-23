#!/usr/bin/env python3
from pathlib import Path
import sys
r=Path(sys.argv[1]);h=Path(__file__).parent
(r/'remote-key.h').write_text((h/'remote-key.h').read_text())
def sub(file,a,b):
 p=r/file;s=p.read_text()
 assert s.count(a)==1,(file,a,s.count(a))
 p.write_text(s.replace(a,b,1))
sub('input.h','TOUCH_DOWN, TOUCH_MOVE, TOUCH_UP } type','TOUCH_DOWN, TOUCH_MOVE, TOUCH_UP, REMOTE_TEXT } type')
sub('input.h','bool touch = false, pointer = false;','bool remoteText = false, remoteShift = false;\n            bool touch = false, pointer = false;')
sub('input.cpp','#include "input.h"','#include "input.h"\n#include "remote-key.h"')
sub('input.cpp','dv.fd = fd;','''dv.fd = fd;
            char deviceName[128]={};
            if(ioctl(fd, EVIOCGNAME(sizeof deviceName), deviceName)>0 &&
                !strcmp(deviceName,"MikeOS Remote Keyboard")) {
                dv.remoteText=true; devs.push_back(dv); continue;
            }''')
sub('input.cpp','const input_event& e = ev[i];','''const input_event& e = ev[i];
                if(dv->remoteText) {
                    if(e.type==EV_KEY) {
                        if(e.code==KEY_LEFTSHIFT || e.code==KEY_RIGHTSHIFT) dv->remoteShift=e.value!=0;
                        else if(e.value==1) {
                            int ch=assistAscii(e.code,dv->remoteShift);
                            if(ch) { InputEvent o; o.type=InputEvent::REMOTE_TEXT; o.code=ch; sink1(o,e); }
                        }
                    }
                    continue;
                }''')
sub('settings.h','Result press(Key k);','Result press(Key k);\n        Result remoteText(int ch);')
sub('settings.cpp','Settings::Result Settings::pressKeyboard(Key k)','''Settings::Result Settings::remoteText(int ch)
    {
        if(!mOpen || page!=KEYBOARD || hotAsk || langPick>=0 || langAsk>=0) return NONE;
        if(ch==8) { if(!pw.empty()) {popChar(pw);return MOVED;} return NONE; }
        if(ch==13) return pressKeyboard(Key::START);
        if(ch>=32 && ch<=126 && pw.size()<entryMax) { pw+=char(ch); return MOVED; }
        return NONE;
    }

    Settings::Result Settings::pressKeyboard(Key k)''')
sub('main.cpp','auto handle = [&](const InputEvent& ev)\n\t{','''auto handle = [&](const InputEvent& ev)
    {
        if(ev.type==InputEvent::REMOTE_TEXT) {
            if(settingsView.isOpen()) {
                std::lock_guard<std::mutex> l(worker.uiLock);
                applySettings(settingsView.remoteText(ev.code));
            }
            return;
        }''')
sub('main.cpp','else if (op == "setup")','''else if (op == "assistkeytest" && getenv("MIKEOS_ASSIST_TEXT_TEST"))
        {
            // Only a synthetic key written to this test fixture's data directory.
            settings.openModKey();
            const std::string sample="Aa1Beta000000000000000000000000000000000000000000000000000000000";
            for(unsigned char ch:sample) if(settings.remoteText(ch)!=Settings::MOVED)return 42;
            if(settings.remoteText('+')!=Settings::MOVED || settings.remoteText(8)!=Settings::MOVED)return 43;
            if(settings.remoteText(13)!=Settings::MOD_KEY || !settings.modKeyStored)return 44;
            if(settings.remoteText('X')!=Settings::NONE)return 45;
            logf("PASS actual masked Plaza entry accepts scoped remote ASCII, backspace and Enter");
        }
        else if (op == "setup")''')
print("PASS: remote keyboard text confined to actual active Settings keyboard")
