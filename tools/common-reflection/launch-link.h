/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include <sys/socket.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include <string>

// No fd inheritance or frontend selection changes unless explicitly enabled.
struct MirrorLink {
    int owner = -1, child = -1;
    MirrorLink() = default;
    MirrorLink(const MirrorLink&) = delete;
    MirrorLink& operator=(const MirrorLink&) = delete;
    static bool approved(bool panel, const std::string& system, const std::string& route, bool ra_candidate=access("/usr/libexec/banana/retroarch-reflection-bin",X_OK)==0) {
        const char* opt = std::getenv("MIKEOS_EXPERIMENTAL_WATER");
        const bool sat=system=="saturn"&&ra_candidate, nes=system=="nes", md=system=="md"||system=="genesis"||system=="megadrive";
        if(!panel || !opt || std::strcmp(opt,"1") || !(nes||md||sat))return false;
        const auto split=route.find(' ');
        std::string exe=route.substr(0,split);
        if(exe=="/usr/libexec/banana/run-bananafront"||exe=="run-bananafront")return nes||md;
        if(exe!="/usr/libexec/banana/run-retroarch"&&exe!="run-retroarch")return false;
        // OTA27 wrapper conditionally execs BananaFront for these exact pairs.
        // Offering a socket cannot select or change the renderer: it stays inert
        // unless the patched, actual frontend submits a valid fenced frame.
        if(split==std::string::npos)return false;
        const auto i=route.find_first_not_of(' ',split);
        if(i==std::string::npos)return false;
        const auto core=route.substr(i,route.find(' ',i)-i);
        return sat?core=="yabasanshiro":nes?core=="banananes":core=="picodrive";
    }
    bool open() {
        int fds[2];
        if (owner>=0 || child>=0 || socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,fds)<0) return false;
        owner=fds[0]; child=fds[1]; return true;
    }
    void parent() { drop(child); }
    void execChild() {
        if (owner<0 || child<0) return;
        drop(owner);
        const auto value=std::to_string(child);
        if (fcntl(child,F_SETFD,0)<0 || setenv("BANANA_REFLECTION_FD",value.c_str(),1)<0) drop(child);
    }
    int takeOwner(){int fd=owner;owner=-1;return fd;}
    ~MirrorLink(){drop(owner);drop(child);}
    static void drop(int& fd){if(fd>=0){close(fd);fd=-1;}}
};
