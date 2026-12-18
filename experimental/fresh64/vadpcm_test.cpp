#include "vadpcm.hpp"
using namespace fresh64::audio;
constexpr bool checkVadpcm(){
    VadpcmHistory h{}; VadpcmFrame out{};
    const std::array<std::uint8_t,9> four{0x20,0x87,0xf0,0x12,0x34,0x56,0x78,0x9a,0xbc};
    if(!decodeVadpcm(VadpcmPacking::Adp9,four.data(),four.size(),nullptr,0,0,1,h,out))return false;
    const VadpcmFrame expected{-32,28,-4,0,4,8,12,16,20,24,28,-32,-28,-24,-20,-16};
    for(unsigned i=0;i<16;++i)if(out[i]!=expected[i])return false;
    const std::array<std::uint8_t,5> two{0xe0,0xe4,0xe4,0xe4,0xe4};
    if(!decodeVadpcm(VadpcmPacking::Adp5,two.data(),two.size(),nullptr,0,0,1,h,out))return false;
    const std::array<int,4> signedPair{-16384,-32768,16384,0};
    for(unsigned i=0;i<16;++i)if(out[i]!=signedPair[i%4])return false;
    if(decodeVadpcm(VadpcmPacking::Adp5,two.data(),two.size()-1,nullptr,0,0,1,h,out))return false;
    const std::array<std::uint8_t,9> predictorOne{1,0,0,0,0,0,0,0,0};
    std::array<std::int16_t,32> q{};
    q[16]=2048; q[24]=1024; q[31]=2048;
    h={}; h[6]=20; h[7]=-11;
    if(!decodeVadpcm(VadpcmPacking::Adp9,predictorOne.data(),9,q.data(),q.size(),2,2,h,out))return false;
    if(out[0]!=14 || out[7]!=-11 || out[8]!=-6 || out[15]!=-11)return false;
    if(!decodeVadpcm(VadpcmPacking::Adp9,predictorOne.data(),9,q.data(),q.size(),2,2,h,out))return false;
    if(out[0]!=-6 || h[7]!=-11)return false;
    return !decodeVadpcm(VadpcmPacking::Adp9,predictorOne.data(),9,q.data(),16,2,1,h,out);
}
static_assert(checkVadpcm(),"VADPCM format and history fixture");
int main(){return checkVadpcm()?0:1;}
