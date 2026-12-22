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
    static bool approved(bool panel, const std::string& system, const std::string& exe) {
        const char* opt = std::getenv("MIKEOS_EXPERIMENTAL_WATER");
        return panel && opt && !std::strcmp(opt,"1") &&
            (system=="nes" || system=="md" || system=="genesis" || system=="megadrive") &&
            (exe=="/usr/libexec/banana/run-bananafront" || exe=="run-bananafront");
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
