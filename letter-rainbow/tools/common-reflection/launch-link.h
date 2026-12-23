/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <sys/socket.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include <string>

// Default only for audited routes and owned panel; opt out with 0.
struct MirrorLink {
    int owner = -1, child = -1;
    MirrorLink() = default;
    MirrorLink(const MirrorLink&) = delete;
    MirrorLink& operator=(const MirrorLink&) = delete;
    static bool approved(bool panel, const std::string& system, const std::string& route, bool ra_candidate=access("/usr/libexec/banana/retroarch-reflection-bin",X_OK)==0,
                         bool native_pico=access("/data/roms/pico-8/pico8_64",F_OK)==0) {
        const char* opt = std::getenv("MIKEOS_EXPERIMENTAL_WATER");
        if(!panel || (opt && std::strcmp(opt,"1")))return false;
        const bool nes=system=="nes", md=system=="md"||system=="genesis"||system=="megadrive", sega8=system=="mastersystem"||system=="gamegear";
        const auto split=route.find(' ');
        std::string exe=route.substr(0,split);
        if(exe=="/usr/libexec/banana/run-bananafront"||exe=="run-bananafront"){
            if(nes||md)return true;
            if(!sega8||split==std::string::npos)return false;
            const auto i=route.find_first_not_of(' ',split);
            return i!=std::string::npos&&route.substr(i,route.find(' ',i)-i)=="genesis_plus_gx_wide";
        }
        if(exe=="/usr/libexec/banana/run-pico8"||exe=="run-pico8") {
            const auto arg=route.find_first_not_of(' ',split);
            return ra_candidate && !native_pico && system=="pico-8" && arg!=std::string::npos && route.substr(arg)=="%ROM%";
        }
        if(exe=="/usr/libexec/banana/run-ps1"||exe=="run-ps1") {
            const auto arg=route.find_first_not_of(' ',split);
            return ra_candidate && system=="psx" && arg!=std::string::npos && route.substr(arg)=="%ROM%";
        }
        if(exe!="/usr/libexec/banana/run-retroarch"&&exe!="run-retroarch")return false;
        if(split==std::string::npos)return false;
        const auto i=route.find_first_not_of(' ',split);
        if(i==std::string::npos)return false;
        const auto core=route.substr(i,route.find(' ',i)-i);
        // The exact stock Auto wrapper may dispatch NES/MD to the patched
        // BananaFront without the separate RetroArch candidate installed.
        if(nes||md)return nes?core=="banananes":core=="picodrive";
        if(sega8)return core=="genesis_plus_gx_wide";
        if(!ra_candidate)return false;
        struct Pair{const char* system; const char* core;};
        static constexpr Pair verified[]={
            {"snes","snes9x"}, {"c64","vice_x64sc"}, {"zxspectrum","fuse"},
            {"virtualboy","mednafen_vb"}, {"pcengine","mednafen_pce_fast"},
            {"ngpc","mednafen_ngp"}, {"saturn","yabasanshiro"}, {"psp","ppsspp_azeez"},
            {"n64","mupen64plus_next"}, // existing Mupen RA only; producer safely declines non-GLES contexts
        };
        for(auto row:verified)if(system==row.system&&core==row.core)return true;
        return false;
    }
    bool open() {
        int fds[2];
        if (owner>=0 || child>=0 || socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,fds)<0) return false;
        // Shell launchers reserve small descriptor numbers (notably 4); keep the
        // inherited frame transport outside those fixed assignments.
        int privateFd=fcntl(fds[1],F_DUPFD_CLOEXEC,32);
        if(privateFd<0){close(fds[0]);close(fds[1]);return false;}
        close(fds[1]);owner=fds[0];child=privateFd; return true;
    }
    void parent() { drop(child); }
    void execChild() {
        // A stale or absent inherited fd never selects a different core binary.
        unsetenv("BANANA_REFLECTION_FD");
        if (owner<0 || child<0) return;
        drop(owner);
        const auto value=std::to_string(child);
        if (fcntl(child,F_SETFD,0)<0 || setenv("BANANA_REFLECTION_FD",value.c_str(),1)<0 ||
            setenv("MIKEOS_EXPERIMENTAL_WATER","1",1)<0) {
            unsetenv("BANANA_REFLECTION_FD"); drop(child);
        }
    }
    int takeOwner(){int fd=owner;owner=-1;return fd;}
    ~MirrorLink(){drop(owner);drop(child);}
    static void drop(int& fd){if(fd>=0){close(fd);fd=-1;}}
};
