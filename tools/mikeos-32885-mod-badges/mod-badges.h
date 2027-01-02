#pragma once
#include "json.h"
#include <filesystem>
#include <sys/stat.h>
#include <fstream>
#include <ctime>
#include <set>
#include <cctype>
#include <algorithm>
namespace banana::modbadge {
inline std::string ns(const timespec& ts){
    return std::to_string((long long)ts.tv_sec*1000000000LL+ts.tv_nsec);
}
inline std::set<std::string> read(const std::string& data) {
    std::set<std::string> out;
    std::error_code ec;
    size_t count=0;
    for(std::filesystem::directory_iterator it(data+"/mod-badges",ec),end; !ec&&it!=end; it.increment(ec)){
        if(++count>8192)break;
        const auto p=it->path();
        if(p.extension()!=".json"||!it->is_regular_file(ec)||it->is_symlink(ec)||it->file_size(ec)>8192){ec.clear();continue;}
        auto j=readJsonFile(p.string()); if(!j||!j->isObj())continue;
        auto path=j->str("path"), sha=j->str("sha1"), kind=j->str("kind");
        if(path.empty()||path[0]!='/'||sha.size()!=40||
           !std::all_of(sha.begin(),sha.end(),[](unsigned char c){return std::isxdigit(c);}))continue;
        if(kind=="plaza"){
            const auto expiry=j->num("expires");
            if(expiry<=std::time(nullptr)||expiry>std::time(nullptr)+7*86400+60)continue;
        }else if(kind!="color-source"&&kind!="color-target")continue;
        auto s=j->get("stamp"); if(!s||!s->isArr()||s->arr.size()!=5)continue;
        struct stat st{};if(stat(path.c_str(),&st)||!S_ISREG(st.st_mode)||st.st_size<=0)continue;
        const std::string v[]={std::to_string(st.st_dev),std::to_string(st.st_ino),std::to_string(st.st_size),ns(st.st_mtim),ns(st.st_ctim)};
        bool ok=true;for(unsigned i=0;i<5;i++)if(!s->arr[i]||!s->arr[i]->isStr()||s->arr[i]->s!=v[i])ok=false;
        if(ok)out.insert(path);
    }
    return out;
}
}
