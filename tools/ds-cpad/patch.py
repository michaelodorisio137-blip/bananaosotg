#!/usr/bin/env python3
from pathlib import Path
import shutil
import sys
root = Path(sys.argv[1]) / 'bananads/src'
shutil.copyfile(Path(__file__).with_name('az-cpad.h'), root/'az-cpad.h')
def rep(file, anchor, replacement):
    p = root/file
    s = p.read_text()
    if s.count(anchor) != 1:
        raise SystemExit(f'CPAD integration anchor mismatch: {file}: {anchor[:100]}')
    p.write_text(s.replace(anchor, replacement, 1))
rep('emu.h', '#pragma once', '#pragma once\n#include "az-cpad.h"')
rep('emu.h', '    void set_keys(uint32_t pressed);', '''    void set_keys(uint32_t pressed);
    azcpad::Mode cpad_mode() const { return cpad_.load(std::memory_order_relaxed); }
    void set_cpad_axes(azcpad::Axes left, azcpad::Axes right) { cpad_left_=left; cpad_right_=right; }
    void set_cpad_profile(azcpad::Mode mode) { cpad_profile_=mode; if(!dsi_ && cpad_mode()==azcpad::Off)cpad_.store(mode); }''')
rep('emu.h', '    std::string rom_path_, save_path_, game_;', '''    std::string rom_path_, save_path_, game_;
    std::atomic<azcpad::Mode> cpad_{azcpad::Off};
    azcpad::Mode cpad_prev_=azcpad::Off, cpad_profile_=azcpad::Off;
    azcpad::Axes cpad_left_{}, cpad_right_{};''')
rep('emu.cpp', '\n    nds_->RunFrame();', '''
    const auto azmode=cpad_mode();
    if(azmode!=azcpad::Off || cpad_prev_!=azcpad::Off) {
        // Write on the emulator thread before the guest frame; clear once
        // on disable or layout change so neither stick can get stuck.
        auto w16=[this](uint32_t a,uint32_t v){nds_->ARM9Write16(a,v);};
        auto w32=[this](uint32_t a,uint32_t v){nds_->ARM9Write32(a,v);};
        if(azmode!=cpad_prev_ && cpad_prev_!=azcpad::Off)
            azcpad::write(cpad_prev_,{},{},w16,w32);
        azcpad::write(azmode,cpad_left_,cpad_right_,w16,w32);
    }
    cpad_prev_=azmode;
    nds_->RunFrame();''')
rep('emu.cpp', 'void Emu::set_cheats(std::vector<melonDS::ARCode> codes) { nds_->AREngine.Cheats = std::move(codes); }', '''void Emu::set_cheats(std::vector<melonDS::ARCode> codes) {
    const auto candidate=azcpad::detect(codes);
    const auto mode=dsi_?azcpad::Off:candidate!=azcpad::Off?candidate:cpad_profile_;
    if(cpad_.exchange(mode)!=mode) Log(LogLevel::Info,"[az-cpad] mode %d\\n",int(mode));
    nds_->AREngine.Cheats = std::move(codes);
}''')
rep('frontend_kms.cpp', '    int stick = 0;', '    bool internal_cpad = false;\n    int stick = 0;')
rep('frontend_kms.cpp', '                any = any || dv.stick > 0;', '''                any = any || dv.stick > 0;
                char name[128]{};
                dv.internal_cpad=ioctl(fd, EVIOCGNAME(sizeof(name)-1),name)>=0 && !strcmp(name,"retrogame_joypad");''')
rep('frontend_kms.cpp', '    start_mark("inputs");', '''    int cpad_fd=-1;
    for (const auto& d:devs) if(!d.touch && d.stick>0) {
        if(cpad_fd<0 || d.internal_cpad) cpad_fd=d.fd;
        if(d.internal_cpad) break;
    }
    // The right stick option only changes the source for an enabled CPAD patch.
    const bool cpad_want_right=cfg.str("input.cpad_stick","left")=="right";
    const auto right_info=[](int fd, input_absinfo (&a)[2]) {
        return ioctl(fd,EVIOCGABS(ABS_RX),&a[0])==0 && ioctl(fd,EVIOCGABS(ABS_RY),&a[1])==0 &&
            a[0].maximum-a[0].minimum>=16 && a[1].maximum-a[1].minimum>=16;
    };
    int cpad_right_fd=-1;
    input_absinfo cpad_right_range[2]{};
    // Discover the right pair even in normal (left movement/right aim) mode.
    // Prefer the same pad, but allow a separately exposed right-stick node.
    if(cpad_fd>=0 && right_info(cpad_fd,cpad_right_range)) cpad_right_fd=cpad_fd;
    if(cpad_right_fd<0) {
        for(const auto& d:devs) {
            if(d.touch) continue;
            input_absinfo a[2]{};
            if(!right_info(d.fd,a)) continue;
            if(cpad_right_fd<0 || d.internal_cpad) {
                cpad_right_fd=d.fd; cpad_right_range[0]=a[0]; cpad_right_range[1]=a[1];
            }
            if(d.internal_cpad) break;
        }
    }
    const bool cpad_swap=cpad_want_right && cpad_right_fd>=0;
    std::atomic<int> cpad_right_live[2]{cpad_right_range[0].value,cpad_right_range[1].value};
    bool cpad_right_events=false, cpad_right_lost=false;
    std::atomic<bool> cpad_right_event_source{false};
    if(cpad_want_right) Log(LogLevel::Info,"[az-cpad] right stick %s\\n",cpad_swap?"selected":"unavailable, using left");
    Log(LogLevel::Info,"[az-cpad] right axis device: %s\\n",cpad_right_fd>=0?"present":"not found");
    {
        const char* original=getenv("BANANA_ROM");
        std::ifstream f(std::string(original && *original ? original : emu.rom_path().c_str())+".cpad");
        std::string mode, extra;
        if(f >> mode && !(f >> extra)) {
            emu.set_cpad_profile(azcpad::profile(mode));
            if(emu.cpad_mode()!=azcpad::Off) Log(LogLevel::Info,"[az-cpad] per-ROM %s profile\\n",mode.c_str());
        }
    }
    start_mark("inputs");''')
rep('frontend_kms.cpp', '    std::atomic<uint32_t> in_keys{0};', '''    std::atomic<uint32_t> in_keys{0}, in_stick_keys{0};
    std::atomic<bool> in_cpad_mute{false};''')
rep('frontend_kms.cpp', '            if (!script.empty() && emu_frames <= script_end) {', '''            const auto analog_mode=emu.cpad_mode();
            const bool analog=analog_mode!=azcpad::Off;
            const auto axes_from=[&](int x,int y) -> azcpad::Axes {
                input_absinfo ax{},ay{};
                if(in_cpad_mute.load(std::memory_order_relaxed)) return {};
                const bool right=x==ABS_RX && y==ABS_RY;
                const int fd=right?cpad_right_fd:cpad_fd;
                if(fd<0) return {};
                if(right && cpad_right_event_source.load(std::memory_order_acquire)) {
                    return azcpad::axes(
                        azcpad::normalize(cpad_right_live[0].load(std::memory_order_relaxed),cpad_right_range[0].minimum,cpad_right_range[0].maximum),
                        azcpad::normalize(cpad_right_live[1].load(std::memory_order_relaxed),cpad_right_range[1].minimum,cpad_right_range[1].maximum));
                }
                if(ioctl(fd, EVIOCGABS(x), &ax)<0 || ioctl(fd, EVIOCGABS(y), &ay)<0)
                    return {};
                return azcpad::axes(azcpad::normalize(ax.value,ax.minimum,ax.maximum),
                                    azcpad::normalize(ay.value,ay.minimum,ay.maximum));
            };
            if(analog) {
                const auto sticks=azcpad::sample(analog_mode,cpad_swap,[&](bool right) {
                    return right?axes_from(ABS_RX,ABS_RY):axes_from(ABS_X,ABS_Y);
                });
                emu.set_cpad_axes(sticks.primary,sticks.nub);
            }
            const uint32_t game_keys=in_keys.load(std::memory_order_relaxed) |
                (analog?0:in_stick_keys.load(std::memory_order_relaxed));
            if (!script.empty() && emu_frames <= script_end) {''')
rep('frontend_kms.cpp', 'emu.set_keys(in_keys.load(std::memory_order_relaxed) | keys);','emu.set_keys(game_keys | keys);')
rep('frontend_kms.cpp', 'emu.set_keys(in_keys.load(std::memory_order_relaxed));','emu.set_keys(game_keys);')
rep('frontend_kms.cpp', '        in_keys = 0;','        in_keys = 0;\n        in_stick_keys = 0;\n        cpad_right_event_source.store(false,std::memory_order_release);')
rep('frontend_kms.cpp', '        in_keys = hot ? 0 : keys | stick_keys;  // while F is held the game sees no buttons', '''        in_keys = hot ? 0 : keys;  // D-pad and buttons remain available for a compatible ROM
        in_stick_keys = hot ? 0 : stick_keys;
        in_cpad_mute = hot;''')

rep('frontend_kms.cpp', '                    if (x.type == EV_ABS && d.stick > 0 && (x.code == ABS_X || x.code == ABS_Y)) {\n                        if (x.code == ABS_X) d.x = x.value - d.minx;\n                        else d.y = x.value - d.miny;\n                        stick_keys = stick_dpad(d.x, d.y, d.stick);', '                    // Same ABS_RX/ABS_RY evdev events as the launcher.\n                    if(d.fd==cpad_right_fd) {\n                        if(x.type==EV_SYN && x.code==SYN_DROPPED) {\n                            cpad_right_lost=true;\n                            cpad_right_event_source.store(false,std::memory_order_release);\n                        } else if(cpad_right_lost && x.type==EV_SYN && x.code==SYN_REPORT) {\n                            input_absinfo a[2]{};\n                            if(right_info(d.fd,a)) {\n                                for(int k=0;k<2;++k) cpad_right_live[k].store(a[k].value,std::memory_order_relaxed);\n                                cpad_right_event_source.store(true,std::memory_order_release);\n                            }\n                            cpad_right_lost=false;\n                        } else if(!cpad_right_lost && x.type==EV_ABS && (x.code==ABS_RX || x.code==ABS_RY)) {\n                            if(!cpad_right_event_source.load(std::memory_order_relaxed)) {\n                                input_absinfo a[2]{};\n                                if(right_info(d.fd,a))\n                                    for(int k=0;k<2;++k) cpad_right_live[k].store(a[k].value,std::memory_order_relaxed);\n                            }\n                            cpad_right_live[x.code==ABS_RY].store(x.value,std::memory_order_relaxed);\n                            cpad_right_event_source.store(true,std::memory_order_release);\n                            if(!cpad_right_events) {\n                                cpad_right_events=true;\n                                Log(LogLevel::Info,"[az-cpad] right-stick events received\\n");\n                            }\n                        }\n                    }\n                    if (x.type == EV_ABS && d.stick > 0 && (x.code == ABS_X || x.code == ABS_Y)) {\n                        if (x.code == ABS_X) d.x = x.value - d.minx;\n                        else d.y = x.value - d.miny;\n                        stick_keys = stick_dpad(d.x, d.y, d.stick);')
