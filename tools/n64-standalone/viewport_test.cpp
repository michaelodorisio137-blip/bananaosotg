#include "viewport.hpp"
#include <cassert>
#include <cstdio>
using namespace azn64;
static VI mode(unsigned w,unsigned h,unsigned stride,bool pal=false) {
    return {2,0x1000,stride,(100u<<16)|(100+2*w),(40u<<16)|(40+2*h),512,1024,pal?625u:525u};
}
int main() {
    std::array<uint8_t,64> z{};
    z[0]=0x80;z[1]=0x37;z[2]=0x12;z[3]=0x40;
    z[0x10]=0x12;z[0x11]=0x34;z[0x12]=0x56;z[0x13]=0x78;
    z[0x14]=0x9a;z[0x15]=0xbc;z[0x16]=0xde;z[0x17]=0xf0;
    std::memcpy(z.data()+0x20,"TEST CARTRIDGE",14);std::memcpy(z.data()+0x3b,"NABE",4);z[0x3f]=2;
    for(unsigned mask:{0u,1u,3u}) {
        std::array<uint8_t,64> b{};
        for(unsigned j=0;j<64;j++)b[j^mask]=z[j];
        auto r=identify(b.data(),b.size());
        assert(r.valid&&r.crc1==0x12345678&&r.crc2==0x9abcdef0&&r.revision==2);
        assert(std::strcmp(r.id.data(),"NABE")==0&&std::strncmp(r.title.data(),"TEST CARTRIDGE",14)==0);
    }
    assert(!identify(z.data(),63).valid);
    auto a=classify(mode(320,240,320));assert(a.mode==Mode::Progressive&&a.w==320&&a.h==240);
    auto c=plan(a);assert(c.valid&&c.scale==2&&c.w==320&&c.h==240&&!needs_expansion(c));
    auto b=classify(mode(256,224,320));c=plan(b);
    assert(c.valid&&c.scale==2&&c.left==32&&c.top==8&&needs_expansion(c));
    c=plan(320,288);assert(c.valid&&c.scale==1&&c.left==160&&c.top==96);
    c=plan(640,480);assert(c.valid&&c.scale==1&&!needs_expansion(c));
    c=plan(512,240);assert(c.valid&&c.scale==1&&c.left==64&&c.top==120);
    assert(!plan(641,480).valid&&!plan(319,239).valid&&!plan(0,240).valid);
    VI v=mode(320,240,320);v.control|=0x40;
    assert(classify(v).mode==Mode::Interlaced&&!plan(classify(v)).valid);
    v=mode(320,240,320);v.x_scale=511;assert(classify(v).mode==Mode::Fractional);
    v=mode(320,240,320);v.origin=0;assert(classify(v).mode==Mode::Blank);
    v=mode(320,240,256);assert(classify(v).mode==Mode::Invalid);
    // Exhaustively check every raster up to the output limit: never crop, zoom,
    // stretch, round the center, or produce a noninteger pixel scale.
    unsigned accepted=0,rejected=0;
    for(unsigned w=1;w<=640;w++)for(unsigned h=1;h<=480;h++) {
        const auto p=plan(w,h);
        if(!p.valid){++rejected;continue;}
        ++accepted;
        assert(p.scale==1||p.scale==2);
        assert(p.w*p.scale==640&&p.h*p.scale==480);
        assert(p.left==p.right&&p.top==p.bottom);
        assert(p.left+w+p.right==p.w&&p.top+h+p.bottom==p.h);
        assert(2*p.left*p.scale+w*p.scale==640);
        assert(2*p.top*p.scale+h*p.scale==480);
    }
    std::printf("PASS: ROM byte orders, dynamic VI mode classification and all 307200 raster dimensions (%u exactly centered, %u unsupported)\n",accepted,rejected);
    std::puts("Geometry tests only; actual expanded scene pixels and Vulkan device validation still required.");
}
