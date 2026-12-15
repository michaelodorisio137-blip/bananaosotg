#pragma once
#include <array>
#include <cstdint>
#include <fstream>
#include <string>
#include <vector>
#include <utility>

namespace azcatalog {
struct Entry { std::string name; std::vector<uint32_t> words; };
inline uint32_t le(const uint8_t* x) {
    return uint32_t(x[0]) | uint32_t(x[1])<<8 | uint32_t(x[2])<<16 | uint32_t(x[3])<<24;
}
inline std::vector<Entry> load(const std::string& rom, const std::string& catalog, std::string& key) {
    key.clear();
    std::array<uint8_t,512> h{};
    std::ifstream r(rom,std::ios::binary);
    if(!r.read(reinterpret_cast<char*>(h.data()),h.size())) return {};
    const std::string id(reinterpret_cast<char*>(h.data()+12),4);
    for(char c:id) if(!((c>='A'&&c<='Z')||(c>='0'&&c<='9'))) return {};
    uint32_t crc=0xffffffffu;
    for(uint8_t c:h) {crc^=c; for(int n=0;n<8;++n) crc=(crc>>1)^((crc&1)?0xedb88320u:0u);}
    std::ifstream f(catalog,std::ios::binary|std::ios::ate);
    const auto sz=f.tellg();
    if(sz<272 || sz>1048576) return {};
    std::vector<uint8_t> b(static_cast<size_t>(sz));
    f.seekg(0);
    if(!f.read(reinterpret_cast<char*>(b.data()),b.size()) ||
       std::string(reinterpret_cast<char*>(b.data()),12)!="R4 CheatCode") return {};
    size_t p=0, upper=b.size();
    for(size_t t=256;t+16<=b.size();t+=16) {
        if(!le(&b[t])) break;
        const uint32_t off=le(&b[t+8]);
        if(off<t+16 || off>=b.size() || le(&b[t+12])) return {};
        if(id==std::string(reinterpret_cast<char*>(&b[t]),4) && crc==le(&b[t+4])) {
            p=off;
            if(t+32<=b.size() && le(&b[t+16])) upper=le(&b[t+24]);
            break;
        }
    }
    if(!p || upper>b.size() || upper<=p) return {};
    auto string=[&](std::string& out, size_t limit) {
        const size_t start=p;
        while(p<limit && b[p] && p-start<=512) ++p;
        if(p>=limit || p-start>512) return false;
        out.assign(reinterpret_cast<char*>(&b[start]),p-start);
        ++p;
        return true;
    };
    std::string scratch;
    if(!string(scratch,upper)) return {};
    p=(p+3)&~size_t(3);
    if(p+36>upper) return {};
    const unsigned total=le(&b[p])&0xffff;
    p+=36;
    if(total>32) return {};
    std::vector<Entry> out;
    for(unsigned i=0;i<total;++i) {
        if(p+4>upper) return {};
        const uint32_t flags=le(&b[p]); p+=4;
        const bool folder=flags&0x10000000;
        const size_t end=folder?upper:p+4ull*(flags&0x00ffffff);
        if(end>upper) return {};
        std::string name, desc;
        if(!string(name,end)||!string(desc,end)) return {};
        p=(p+3)&~size_t(3);
        if(p>end) return {};
        if(folder) continue;
        if(p+4>end) return {};
        const size_t count=le(&b[p]); p+=4;
        if(!count || count%2 || count>(end-p)/4 || name.rfind("CPAD",0)!=0 ||
           name.size()>120 || name.find_first_of("\r\n")!=std::string::npos) return {};
        Entry e{name,{}};
        for(size_t w=0;w<count;++w,p+=4) e.words.push_back(le(&b[p]));
        p=end;
        out.push_back(std::move(e));
    }
    key=id+"-"+std::to_string(crc);
    return out;
}
}
