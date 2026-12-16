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
    void set_cpad_profile(azcpad::Mode mode) { cpad_profile_=mode; if(!dsi_)cpad_.store(mode); }''')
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
    const auto mode=dsi_?azcpad::Off:cpad_profile_!=azcpad::Off?cpad_profile_:candidate;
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
    const auto has_cpad_right=[](int fd) {
        input_absinfo x{}, y{};
        return ioctl(fd,EVIOCGABS(ABS_RX),&x)==0 && ioctl(fd,EVIOCGABS(ABS_RY),&y)==0 &&
            x.minimum<x.maximum && y.minimum<y.maximum;
    };
    bool cpad_swap=cpad_want_right && cpad_fd>=0 && has_cpad_right(cpad_fd);
    if(cpad_want_right && !cpad_swap) for(const auto& d:devs)
        if(!d.touch && d.stick>0 && has_cpad_right(d.fd)) {
            cpad_fd=d.fd; cpad_swap=true; break;
        }
    if(cpad_want_right) Log(LogLevel::Info,"[az-cpad] right stick %s\\n",cpad_swap?"selected":"unavailable, using left");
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
                if(cpad_fd<0 || in_cpad_mute.load(std::memory_order_relaxed) ||
                   ioctl(cpad_fd, EVIOCGABS(x), &ax)<0 || ioctl(cpad_fd, EVIOCGABS(y), &ay)<0)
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
rep('frontend_kms.cpp', '        in_keys = 0;','        in_keys = 0;\n        in_stick_keys = 0;')
rep('frontend_kms.cpp', '        in_keys = hot ? 0 : keys | stick_keys;  // while F is held the game sees no buttons', '''        in_keys = hot ? 0 : keys;  // D-pad and buttons remain available for a compatible ROM
        in_stick_keys = hot ? 0 : stick_keys;
        in_cpad_mute = hot;''')
