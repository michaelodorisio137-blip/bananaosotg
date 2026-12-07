// SPDX-License-Identifier: GPL-3.0-or-later
#include "core.h"
#include "pixels.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <memory>
#include <vector>
#include <stdexcept>
static uint64_t hashFrame(const std::vector<uint32_t>& v){
    uint64_t h=14695981039346656037ull;
    for(uint32_t x:v){h^=x;h*=1099511628211ull;}return h;
}
template<bool GBA> static bool pixels(){
    const unsigned n=GBA?32768:262144;
    std::vector<uint32_t> in(n),out(n),dbl(n*2);
    for(unsigned i=0;i<n;++i) in[i]=i|0xa4000000u;
    dspro::row<GBA>(out.data(),in.data(),n);
    dspro::row<GBA,true>(dbl.data(),in.data(),n);
    for(unsigned i=0;i<n;++i){
        unsigned s=GBA?5:6,m=GBA?31:63;
        uint32_t expected=0xff000000;
        for(unsigned j=0;j<3;++j)
            expected|=(((in[i]>>(s*j))&m)*(GBA?2:1)*255/63)<<(8*j);
        if(out[i]!=expected||dbl[i*2]!=expected||dbl[i*2+1]!=expected)return false;
    }
    for(unsigned n2=0;n2<12;++n2){
        std::fill(out.begin(),out.end(),0xdeadbeef);
        dspro::row<GBA>(out.data()+1,in.data()+1,n2);
        if(out[0]!=0xdeadbeef||out[n2+1]!=0xdeadbeef)return false;
        for(unsigned i=1;i<=n2;++i)if(out[i]!=dspro::scalar<GBA>(in[i]))return false;
    }
    return true;
}
int main(int argc,char**argv){
    if(argc==2&&std::string(argv[1])=="--self-test"){
        const auto a=dspro::layout(false,2),b=dspro::layout(true,2);
        if(!pixels<false>()||!pixels<true>()||a.width!=640||a.height!=480||a.x!=64||a.y!=48||b.x!=80||b.y!=80)return 1;
        std::cout<<"PASS DSPro exact RGB5/RGB6, integer expansion, tail bounds and viewport geometry\n";return 0;
    }
    if(argc!=5||std::string(argv[1])!="--benchmark"){
        std::cerr<<"DSPro development core: --self-test or --benchmark ROM FRAMES 240p|480p\n";return 2;
    }
    const std::string rom=argv[2],mode=argv[4];
    const bool gba=rom.size()>=4&&rom.substr(rom.size()-4)==".gba";
    if(!gba&&(rom.size()<4||rom.substr(rom.size()-4)!=".nds"))return 2;
    const int frames=std::atoi(argv[3]);
    if(frames<1||frames>100000||(mode!="240p"&&mode!="480p"))return 2;
    const bool hd=mode=="480p";
    Settings::directBoot=1; Settings::fpsLimiter=0; Settings::frameskip=0;
    Settings::threaded2D=1; Settings::threaded3D=2; Settings::highRes3D=hd;
    Settings::screenFilter=0; Settings::screenGhost=0;
    Settings::emulateAudio=1; Settings::arm7Hle=0;
    // Independent experimental saves/states/cheats; never overwrite production files.
    Settings::basePath="."; Settings::savesFolder=1; Settings::statesFolder=1; Settings::cheatsFolder=1;
    try{
        auto core=std::unique_ptr<Core>(new Core(gba?"":rom,gba?rom:""));
        if(core->gbaMode!=gba)throw std::runtime_error("wrong console");
        const unsigned w=(gba?240:256)*(hd?2:1),h=(gba?160:384)*(hd?2:1);
        std::vector<uint32_t> frame(size_t(w)*h);
        const auto start=std::chrono::steady_clock::now();
        for(int i=0;i<frames;++i){
            core->runCore();
            if(!core->gpu.getFrame(frame.data(),gba))throw std::runtime_error("missing frame");
        }
        const double seconds=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        std::cout<<"DSPro "<<(gba?"GBA":"DS")<<" frames="<<frames<<" stock-raster="<<w<<"x"<<h
            <<" fps="<<frames/seconds<<" hash="<<std::hex<<hashFrame(frame)<<"\n";
        return 0;
    }catch(CoreError e){std::cerr<<"core error "<<e<<"\n";return 1;}
    catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}
}
