#include "vi_geometry.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
using namespace fresh64::vi;
static void require(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static Registers fixture(unsigned stride,bool pal,bool interlace,bool high,bool fullPal,unsigned bytes=2){
    Registers v{};
    v[Control]=(bytes==2?2:3)|(interlace?0x40:0);
    v[Origin]=0x100000;
    v[Width]=stride;
    v[VSync]=(pal?625:525)-unsigned(interlace);
    v[HSync]=pal?3177:3093;
    v[HVideo]=(108u<<16)|748;
    const unsigned lines=fullPal?288:240;
    v[VVideo]=(37u<<16)|(37+lines*2);
    v[XScale]=stride*1024/640;
    v[YScale]=high?2048:1024;
    return v;
}
int main(){
    auto n=decode(fixture(320,false,false,false,false));
    require(n.visible() && n.stride==320 && n.xVideo.size()==640 &&
            n.activeFieldLines()==240 && n.activeFrameLines()==240 &&
            n.x.span(640)==320 && n.y.span(240)==240,"NTSC low geometry");
    require(n.sourceAddress(639,239)==0x100000+2*(239*320+319),"NTSC final source pixel");
    require(n.containsPointField(0x100000+320*240*2) &&
           !n.containsPointField(0x100000+320*240*2-1),"N64 DMA bounds");
    require(std::abs(nominalFieldRate(n,Television::Ntsc)-59.826)<0.001,"NTSC progressive nominal cadence");

    auto pal=decode(fixture(320,true,false,false,true));
    require(pal.activeFrameLines()==288 && pal.fieldHalflines==626 &&
        std::abs(nominalFieldRate(pal,Television::Pal)-49.920)<0.001,"FPAL low/cadence");
    auto p=fixture(640,true,true,true,true,4);
    p[Current]=17;p[Origin]+=4*640;p[YScale]|=0x2000000;
    const auto high=decode(p);
    require(high.interlaced && high.field==1 && high.activeFieldLines()==288 &&
            high.activeFrameLines()==576 && high.bytesPerPixel()==4 &&
            high.y.offset==512 && high.y.step==2048 &&
            high.sourceAddress(0,1)==0x100000+4*640*3,"FPAL 32-bit interlaced field origin");
    auto m=fixture(320,false,false,false,false);m[HSync]=3089;
    require(std::abs(nominalFieldRate(decode(m),Television::Mpal)-59.837)<0.001,"MPAL cadence");

    // Unlike the SDK presets, these geometry values are deliberately independent.
    auto game=fixture(384,false,false,false,false);
    game[HVideo]=(141u<<16)|747;game[VVideo]=(69u<<16)|467;
    game[XScale]=0x2800000|512;game[YScale]=0x1400000|1024;
    const auto d=decode(game);
    require(d.stride==384 && d.xVideo.size()==606 && d.activeFieldLines()==199 &&
        d.x.span(606)==304 && d.y.span(199)==199 && d.x.offset==640,"custom active/scaled source");
    game[Control]=1;require(!decode(game).visible(),"reserved pixel format");
    game[Control]=2;game[VVideo]=(500u<<16)|20;require(!decode(game).visible(),"reversed window");
    game[Origin]=0xffffff;game[VVideo]=(20u<<16)|500;
    require(!decode(game).containsPointField(0x800000),"out-of-bounds frame");
    std::cout<<"PASS: VI NTSC, PAL, MPAL, FPAL, field-dependent 32-bit origin, custom register geometry and bounds\n";
}
