#include "patch.h"
#include <cassert>
using namespace azeez::mods;
static Bytes patch(const Bytes& in,const Bytes& out, Bytes body){
    Bytes result={'U','P','S','1',static_cast<uint8_t>(0x80|in.size()),static_cast<uint8_t>(0x80|out.size())};
    result.insert(result.end(),body.begin(),body.end());
    auto le=[&](uint32_t n){for(int i=0;i<4;++i)result.push_back(uint8_t(n>>(8*i)));};
    le(crc(in,in.size()));le(crc(out,out.size()));le(crc(result,result.size()));
    return result;
}
int main(){
    const Bytes in={1,2,3},out={1,7,3,8};
    assert(azeez::mods::apply(in,patch(in,out,{0x81,5,0,0x80,8,0}))==out);
    assert(azeez::mods::apply(in,patch(in,{1},{0x81,2,3,0}))==Bytes({1}));
    for(const auto& invalid:{Bytes{0x81,5},Bytes{0x84,1,0},Bytes{0x82,1,1,0}}){
        bool rejected=false;
        try {azeez::mods::apply(in,patch(in,{1},invalid));} catch(const std::runtime_error&){rejected=true;}
        assert(rejected);
    }
}
