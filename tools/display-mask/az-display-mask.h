#pragma once
#include <algorithm>
#include <cstdint>
#include <fstream>
#include <string>
namespace azmask {
enum Mode { Clean, Grid, Scanlines };
inline Mode load(const char* path="/data/banana/settings.conf") {
    std::ifstream f(path);
    std::string line;
    Mode m=Clean;
    auto trim=[](std::string s) {
        const auto l=s.find_first_not_of(" \t\r");
        return l==s.npos?std::string():s.substr(l,s.find_last_not_of(" \t\r")-l+1);
    };
    while(std::getline(f,line)) {
        auto p=line.find('=');
        if(p==line.npos || trim(line.substr(0,p))!="display_shader") continue;
        const auto val=trim(line.substr(p+1));
        m=val=="lcd_grid"?Grid:val=="scanlines"?Scanlines:Clean;
    }
    return m;
}
inline Mode active() { static const Mode mode=load(); return mode; }
// Independent multiplication of two interleaved 8-bit channels.
template<unsigned N,unsigned SHIFT>
inline uint32_t dim(uint32_t v) {
    return (v&0xff000000u)
        | ((((v&0x00ff00ffu)*N)>>SHIFT)&0x00ff00ffu)
        | ((((v&0x0000ff00u)*N)>>SHIFT)&0x0000ff00u);
}
inline void row(uint32_t* p,int y,Mode mode) {
    if(mode==Grid) {
        for(int x=(y&1)?0:1;x<640;x+=(y&1)?1:2) p[x]=dim<7,3>(p[x]);
    } else if(mode==Scanlines && (y&1)) {
        for(int x=0;x<640;++x) p[x]=dim<3,2>(p[x]);
    }
}
inline void canvas(uint8_t* map,unsigned pitch,int w,int h,Mode mode) {
    if(!map || mode==Clean || w!=640 || h!=480 || pitch<640*4 || (pitch%4)!=0) return;
    for(int y=0;y<h;++y) row(reinterpret_cast<uint32_t*>(map+y*pitch),y,mode);
}
}
