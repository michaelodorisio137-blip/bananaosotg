#include "rdp_resident.hpp"
#include <iostream>
using namespace fresh64::rdp;
static void require(bool value,const char* why){if(!value)throw std::runtime_error(why);}
static void frame(unsigned w,unsigned h,unsigned format,unsigned scale){
    ComputeDevice display;display.start(residentShader,true);
    display.createResidentOutput(w*scale,h*scale);
    ResidentTarget gpu;
    display.withCurrent([&]{gpu.start(w,h,format,scale,true,true);});
    constexpr U32 base=0x1000,zBase=0x200000;
    const unsigned n=w*h,bpp=format==2?2:4;
    const U32 initial=format==2?0x1285:0x254e78ff;
    Pipeline cpu;cpu.expandedActive=false;cpu.color={0,format,w,base};
    cpu.scissor={0,0,int(w),int(h)};cpu.zBase=zBase;cpu.zSet=true;
    Memory ram(4u<<20);
    for(unsigned i=0;i<n;++i){
        require(store(ram,base+i*bpp,bpp,initial)&&store(ram,zBase+i*2,2,65535),"fixture range");
        if(format==2)cpu.hidden.set(base+i*2,3);
    }
    gpu.clear(initial,65535,format==2?3u:0u);
    U32 state=39;
    auto random=[&]{state^=state<<13;state^=state>>17;state^=state<<5;return state;};
    constexpr U32 mode[]={0,0x30,0x10,0x24,0x2000|0x1000|1,0x4000|0x00200000,
                           0x4000|0x0c400000,0x4000|0x0c000000,1,0x10|0x30|0x4000|0x00200000};
    for(unsigned pass=0;pass<4;++pass){
        std::vector<ResidentTarget::Fragment> draw;
        for(unsigned j=0;j<18000;++j){
            const unsigned pos=j%3?random()%n:202;
            const U32 color=random(),z=random()&0x3ffff,coverage=j%9,m=mode[j%10];
            const unsigned cycle=j%3,alpha=random()&255u;
            cpu.modes=(U64(cycle)<<52)|m;cpu.blend=alpha;
            cpu.pixel(ram,int(pos%w),int(pos/w),rgba(color),j%7!=0,z,false,coverage);
            draw.push_back({pos,color,z,coverage,m,cycle|(j%7?4u:0u)|(alpha<<8)});
        }
        gpu.apply(draw);
        std::vector<ResidentTarget::FlatSpan> spans;
        for(unsigned k=0;k<160;++k){
            const unsigned y=k%3?random()%h:0, left=k%3?random()%(w-21):0, right=left+20;
            const auto col=random(),z=random()&0x3ffff,m=mode[k%10];
            const unsigned cycle=k%3;
            const std::array<U32,4> edges{3u|(120u<<16),7u|(145u<<16),6u|(149u<<16),17u|(151u<<16)};
            cpu.modes=(U64(cycle)<<52)|m;cpu.blend=128;
            for(unsigned x=left;x<right;++x){
                unsigned cv=0;
                for(unsigned row=0;row<4;++row){
                    const unsigned lo=edges[row]&65535u,hi=edges[row]>>16,t=(x-left)*8+1+(row&1)*2;
                    cv+=(t>=lo&&t<hi)+(t+4>=lo&&t+4<hi);
                }
                cpu.pixel(ram,int(x),int(y),rgba(col),true,z,false,cv);
            }
            spans.push_back({y,left,right,col,z,m,cycle|4u|(128u<<8),edges});
        }
        gpu.applySpans(spans);
        gpu.renderScanout();
        require(gpu.guestReadbackBytes()==0,"Display unexpectedly copied data to CPU");
        const auto snap=display.verifyResidentBlit([&]{gpu.blitToDisplay(false);});
        // Diagnostic read is of the final GPU-to-GPU output, not guest RAM.
        const unsigned outW=w*scale,outH=h*scale;
        require(snap.size()==outW*outH*4,"Scanout extent");
        for(unsigned y=0;y<outH;++y)for(unsigned x=0;x<outW;++x){
            U32 expected=0;
            require(load(ram,base+((y/scale)*w+x/scale)*bpp,bpp,expected),"Reference scanout address");
            const auto c=format==2?rgba16(expected):rgba(expected);
            const auto k=(y*outW+x)*4;
            for(unsigned channel=0;channel<3;++channel)
                require(snap[k+channel]==c[channel],"GPU scanout RGB disagrees");
            require(snap[k+3]==255,"Scanout alpha");
        }
    }
    // Only an actual guest framebuffer consumer reads an addressed range.
    constexpr unsigned first=197,len=12;
    const auto selected=gpu.readGuest(first,len);
    require(gpu.guestReadbackBytes()==len*8&&gpu.frames()==4,"Targeted read accounting");
    for(unsigned i=0;i<len;++i){
        U32 color=0,z=0;
        require(load(ram,base+(first+i)*bpp,bpp,color)&&load(ram,zBase+(first+i)*2,2,z),"Reference read address");
        require(selected[2*i]==color&&(selected[2*i+1]&65535u)==z,"Guest color or depth differs");
        const unsigned coverage=format==2?cpu.hidden.get(base+(first+i)*2):0;
        require((selected[2*i+1]>>16)==coverage,"Hidden coverage differs");
    }
}
int main(){
    frame(320,240,2,2);
    frame(640,480,3,1);
    std::cout<<"PASS: resident GPU color, depth, blend, coverage and 640x480 scanout; only explicit guest range readback\n";
}
