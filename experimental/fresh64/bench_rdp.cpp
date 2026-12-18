#include "rdp_reference.hpp"
#include <chrono>
#include <iostream>
using namespace fresh64::rdp;
static U64 p(unsigned op,U32 a,U32 b){return (U64(op<<24|a)<<32)|b;}
static U64 pair(U32 a,U32 b){return (U64(a)<<32)|b;}
int main(){
    Pipeline pipe;Memory ram(8<<20);pipe.color={0,2,320,0x500000};pipe.scissor={0,0,320,240};
    pipe.expanded.begin(pipe.color.base,320,240);
    // Fully covered original triangle in RGBA5551, with interpolated shade.
    pipe.execute(ram,0x3c,std::array<U64,1>{p(0x3c,0,(4<<6)|4)}.data());
    U64 tr[12]={};
    tr[0]=p(0x0c,240*4,0);tr[1]=pair(320<<16,U32(-65536));tr[2]=0;tr[3]=pair(320<<16,U32(-65536));
    tr[4]=(U64(255)<<48)|(U64(128)<<32)|(U64(64)<<16)|255;
    const auto start=std::chrono::steady_clock::now();
    for(unsigned i=0;i<150;++i)pipe.execute(ram,0x0c,tr);
    const double secs=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
    uint64_t hash=14695981039346656037ull;
    for(auto x:pipe.expanded.rgb)hash=(hash^x)*1099511628211ull;
    for(auto x:ram)hash=(hash^x)*1099511628211ull;
    std::cout<<secs<<" seconds "<<hash<<" checksum\n";
}
