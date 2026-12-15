#include "az-display-mask.h"
#include <cassert>
int main(){
    using namespace azmask;
    uint32_t buf[480][644];
    for(auto& row:buf) for(auto& pix:row) pix=0xabff0080;
    canvas(reinterpret_cast<uint8_t*>(buf),sizeof(buf[0]),640,480,Grid);
    assert(buf[0][0]==0xabff0080 && buf[0][1]==0xabdf0070);
    assert(buf[1][0]==0xabdf0070 && buf[1][1]==0xabdf0070);
    assert(buf[479][639]==0xabdf0070 && buf[479][640]==0xabff0080);
    for(auto& row:buf) for(auto& pix:row) pix=0xabff0080;
    canvas(reinterpret_cast<uint8_t*>(buf),sizeof(buf[0]),640,480,Scanlines);
    assert(buf[0][1]==0xabff0080 && buf[1][0]==0xabbf0060 && buf[1][1]==0xabbf0060);
    assert(buf[479][640]==0xabff0080);
    const auto old=buf[1][1];
    canvas(reinterpret_cast<uint8_t*>(buf),sizeof(buf[0]),640,400,Grid);
    assert(buf[1][1]==old);
}
