#pragma once
#include "json.h"
#include <algorithm>
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <memory>
#include <mutex>
#include <string>
#include <sstream>
#include <thread>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

namespace banana::modnative {
inline std::string quote(const std::string& v){
    std::string s="'";
    for(char c:v)s+=c=='\''?"'\"'\"'":std::string(1,c);
    return s+"'";
}
// Only uncompressed cartridge formats and explicitly selected, audited cores.
inline std::string cartridgeCore(const std::string& system,const std::string& ext,
        const std::string& run,const std::string& frontend,const std::string& overrideCore){
    if(frontend!="retroarch"&&frontend!="bananafront")return {};
    std::istringstream cmd(run);
    std::string program,core,arg,extra;
    if(!(cmd>>program>>core>>arg)||cmd>>extra||
       program!="/usr/libexec/banana/run-retroarch"||arg!="%ROM%")return {};
    if(!overrideCore.empty())core=overrideCore;
    if(system=="gb" && ext==".gb" && (core=="gambatte"||core=="sameboy"))return core;
    if(system=="gbc" && ext==".gbc" && (core=="gambatte"||core=="sameboy"))return core;
    if(system=="nes" && ext==".nes" && (core=="fceumm"||core=="nestopia"||core=="banananes"))return core;
    if(system=="snes" && (ext==".sfc"||ext==".smc") &&
        (core=="snes9x"||core=="snes9x2005_plus"||core=="snes9x2010"))return core;
    if((system=="megadrive"||system=="genesis")&&(ext==".md"||ext==".gen"||ext==".bin") &&
        (core=="picodrive"||core=="genesis_plus_gx"||core=="genesis_plus_gx_wide"))return core;
    if(system=="mastersystem" && ext==".sms" && (core=="picodrive"||core=="genesis_plus_gx"))return core;
    if(system=="gamegear" && ext==".gg" && core=="genesis_plus_gx")return core;
    if((system=="ngp"||system=="ngpc")&&(ext==".ngp"||ext==".ngc"||ext==".ngpc")&&core=="mednafen_ngp")return core;
    if(system=="pce" && ext==".pce" && core=="mednafen_pce_fast")return core;
    return {};
}
inline bool saveKey(const std::string& state,const std::string& key){
    if(key.empty()||key.size()>1024||
        std::any_of(key.begin(),key.end(),[](unsigned char b){return b<33||b>126;}))return false;
    if(mkdir(state.c_str(),0700)&&errno!=EEXIST)return false;
    int dir=open(state.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(dir<0)return false;
    struct stat st{};
    if(fstat(dir,&st)||st.st_uid!=geteuid()||(st.st_mode&077)){close(dir);return false;}
    std::string tmp=".key."+std::to_string(getpid());
    int fd=openat(dir,tmp.c_str(),O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC|O_NOFOLLOW,0600);
    if(fd<0){close(dir);return false;}
    bool ok=write(fd,key.data(),key.size())==ssize_t(key.size())&&!fsync(fd);
    if(close(fd))ok=false;
    if(ok)ok=renameat(dir,tmp.c_str(),dir,"plaza.key")==0;
    if(!ok)unlinkat(dir,tmp.c_str(),0);
    close(dir);
    return ok;
}
struct Task{
    std::mutex mutex;
    bool done=false, ok=false;
    JPtr json;
};
inline std::shared_ptr<Task> request(std::string cmd){
    auto t=std::make_shared<Task>();
    std::thread([t,cmd]{
        std::string body; int rc=-1;
        if(FILE* pipe=popen(cmd.c_str(),"r")){
            char buffer[1024]; size_t n;
            while((n=fread(buffer,1,sizeof buffer,pipe))){
                if(body.size()<=128*1024)body.append(buffer,n);
            }
            rc=pclose(pipe);
        }
        std::lock_guard<std::mutex> l(t->mutex);
        if(rc==0 && body.size()<=128*1024)t->json=parseJson(body);
        t->ok=bool(t->json);
        t->done=true;
    }).detach();
    return t;
}
}
