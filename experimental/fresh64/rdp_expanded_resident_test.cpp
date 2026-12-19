#include "rdp_resident.hpp"
#include <iostream>
using namespace fresh64::rdp;
static void require(bool b,const char* why){if(!b)throw std::runtime_error(why);}
static void run(unsigned guestSize){
    Pipeline ref;
    ref.expanded.begin(0x1000,256,192,false,guestSize);
    ref.color={0,guestSize,256,0x1000};
    ResidentTarget gpu;gpu.start(320,240,guestSize+2,2,true);
    std::vector<ResidentTarget::Fragment> commands;
    // Test all margins; some samples fall beyond the original rectangular
    // native clip yet are legitimately inside the expanded GPU viewport.
    constexpr unsigned modes[]={0x30,0x10,0x4000|0x00200000,0x2000|0x1000,0x4000|0x0c400000};
    for(unsigned pass=0;pass<5;++pass){
        commands.clear();
        for(unsigned y=0;y<240;++y)for(unsigned x=0;x<320;++x){
            if(((x+3*y+pass)%13)>3)continue;
            const U32 rgba8=(x*1818329u+y*82981u+pass*274191u)|16;
            const auto z=(x*595u+y*233u+pass*500u)&0x3ffff;
            const unsigned cv=(x+y+pass)%9,cycle=pass%3;
            ref.modes=(U64(cycle)<<52)|modes[pass];ref.blend=19;
            ref.projectedPixel(int(x),int(y),rgba(rgba8),true,z,false,cv);
            commands.push_back({y*320+x,rgba8,z,cv,modes[pass],cycle|4u|(19u<<8)});
        }
        gpu.apply(commands);
    }
    gpu.renderScanout();
    require(gpu.guestReadbackBytes()==0,"Expanded display read guest framebuffer");
    const auto view=gpu.verifyTexture();
    const auto guest=gpu.readGuest(0,320*240);
    for(unsigned i=0;i<320*240;++i){
        const auto c=rgba(guest[2*i]);
        require((c[3]!=0)==bool(ref.expanded.coverage[i])&&guest[2*i+1]==ref.expanded.depth[i],
                "Expanded coverage or depth differs");
        for(unsigned k=0;k<3;++k){
            require(c[k]==ref.expanded.rgb[3*i+k],"Expanded color differs");
            const auto x=i%320,y=i/320,at=((y*2)*640+x*2)*4+k;
            require(view[at]==c[k]&&view[at+4]==c[k]&&view[at+2560]==c[k]&&view[at+2564]==c[k],
                    "Expanded panel lost exact 2x coverage");
        }
    }
}
int main(){
    run(2);run(3);
    std::cout<<"PASS: expanded GPU color, full depth, coverage and exact 2x presentation match the reference\n";
}
