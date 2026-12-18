#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>
#include "joybus.hpp"
#ifdef FRESH64_GLES
#include "rdp_gles.hpp"
#include <memory>
#endif
using u32=uint32_t;
using u64=uint64_t;
using Byte=uint8_t;
using Bytes=std::vector<Byte>;
static u32 word(const Bytes& b,size_t at){
    return (u32(b.at(at))<<24)|(u32(b.at(at+1))<<16)|(u32(b.at(at+2))<<8)|b.at(at+3);
}
static void put(Bytes& b,size_t at,u32 v,unsigned n){
    for(unsigned i=0;i<n;++i)b.at(at+i)=Byte(v >> (8*(n-i-1)));
}
static Bytes normalize(Bytes b){
    if(b.size()<0x1004 || b.size()%4)throw std::runtime_error("Invalid cartridge length");
    const auto m=word(b,0);
    if(m==0x37804012u){ for(size_t i=0;i<b.size();i+=2)std::swap(b[i],b[i+1]);}
    else if(m==0x40123780u){for(size_t i=0;i<b.size();i+=4){std::swap(b[i],b[i+3]);std::swap(b[i+1],b[i+2]);}}
    else if(m!=0x80371240u)throw std::runtime_error("Unknown cartridge byte order");
    return b;
}
struct Machine{
    static constexpr u32 ramSize=8u<<20, viBase=0x04400000u;
    static constexpr u32 siBase=0x04800000u, pifRamBase=0x1fc007c0u;
    Bytes ram=Bytes(ramSize,0),cart;
    Joybus joybus;
    u32 siAddress=0;
    bool siInterrupt=false;
    std::array<u32,14> vi{};
    std::array<u64,32> r{};
    u32 pc=0,next=0;
    u32 dpcStart=0, colorBase=0, fill=0;
    unsigned colorWidth=0, cycleMode=0;
#ifdef FRESH64_GLES
    GlesRdp* gles=nullptr;
#endif
    std::array<unsigned,4> scissor{0,0,0,0};
    static u32 phys(u32 a){
        if(a>=0x80000000u && a<0xc0000000u)return a&0x1fffffffu;
        throw std::runtime_error("TLB or special virtual address not implemented");
    }
    static u64 s32(u32 x){return (x&0x80000000u)?(0xffffffff00000000ull|x):x;}
    static int32_t s16(u32 x){return int32_t(x&65535u)-((x&32768u)?65536:0);}
    void load(Bytes c){
        cart=normalize(std::move(c));
        pc=word(cart,8);next=pc+4;
        u32 dst=phys(pc);
        if((pc&3)||dst>=ram.size()||cart.size()-0x1000>ram.size()-dst)
            throw std::runtime_error("Direct-boot fixture does not fit RDRAM");
        std::copy(cart.begin()+0x1000,cart.end(),ram.begin()+dst);
    }
    u32 read(u32 a,unsigned n)const{
        if(a&(n-1))throw std::runtime_error("Unaligned CPU read");
        a=phys(a);
        if(a<ramSize && n<=ramSize-a){
            u32 v=0;
            for(unsigned i=0;i<n;++i)v=(v<<8)|ram[a+i];
            return v;
        }
        if(n==4 && a>=viBase && (a-viBase)/4<vi.size())return vi[(a-viBase)/4];
        if(n==4 && a==siBase)return siAddress;
        if(n==4 && a==siBase+0x18)return siInterrupt?0x1000:0;
        throw std::runtime_error("Unmapped CPU read");
    }
    static unsigned coord(u32 v){return (v&0xfffu)>>2;}
    void runRdp(u32 end) {
        // Direct RDRAM display lists only. No SP/DMEM, DMA or interrupt model yet.
        if(end<dpcStart || (end|dpcStart)&7u || end>ram.size())
            throw std::runtime_error("Invalid direct RDP range");
        for(u32 k=dpcStart;k<end;k+=8){
            const auto a=word(ram,k),b=word(ram,k+4);
            switch(a>>24){
            case 0xff:
#ifdef FRESH64_GLES
                if(gles)gles->flush(ram);
#endif
                if(((a>>21)&7)!=0 || ((a>>19)&3)!=2)
                    throw std::runtime_error("RDP fixture only supports RGBA5551");
                colorWidth=(a&1023u)+1;
                colorBase=b&0x00ffffffu;
                if(colorBase&7)throw std::runtime_error("Unaligned RDP color image");
                break;
            case 0xef: cycleMode=(a>>20)&3;break;
            case 0xed:
                if((b>>24)&3)throw std::runtime_error("RDP interlaced scissor not implemented");
                scissor={coord(a>>12),coord(a),coord(b>>12),coord(b)};
                break;
            case 0xf7: fill=b;break;
            case 0xf6: {
                if(cycleMode!=3 || !colorWidth)
                    throw std::runtime_error("RDP fixture requires fill cycle and color image");
                // Integer rectangles: fill-cycle lower-right is inclusive;
                // the independently set scissor is exclusive.
                if((a&0x003003u)||(b&0x003003u))
                    throw std::runtime_error("Fractional RDP rectangle not supported");
                unsigned l=std::max(scissor[0],coord(b>>12)),t=std::max(scissor[1],coord(b));
                unsigned r=std::min({scissor[2],coord(a>>12)+1,colorWidth});
                unsigned bottom=std::min(scissor[3],coord(a)+1);
                if(r<=l || bottom<=t)break;
                const auto last=size_t(colorBase)+2*(size_t(bottom-1)*colorWidth+r);
                if(last>ram.size())throw std::runtime_error("RDP color write outside RDRAM");
#ifdef FRESH64_GLES
                if(gles){
                    // Keep odd strides and self-modifying display lists on the reference path.
                    const auto first=size_t(colorBase)+2*(size_t(t)*colorWidth+l);
                    if(colorWidth==320 && bottom<=240 && (last<=dpcStart || first>=end)){
                        gles->draw(colorBase,l,t,r,bottom,fill);
                        break;
                    }
                    gles->flush(ram);
                }
#endif
                for(unsigned y=t;y<bottom;++y)for(unsigned x=l;x<r;++x){
                    const size_t i=size_t(y)*colorWidth+x;
                    put(ram,colorBase+2*i,(i&1)?fill:fill>>16,2);
                }
                break;
            }
            case 0xe9: // Full sync: this synchronous fixture has no interrupt model.
                break;
            default:throw std::runtime_error("Unsupported RDP command");
            }
        }
#ifdef FRESH64_GLES
        if(gles)gles->flush(ram);
#endif
        dpcStart=end;
    }
    void siDma(bool toPif,u32 address){
        if(address!=pifRamBase || (siAddress&7) || siAddress>ramSize-Joybus::Size)
            throw std::runtime_error("Unsupported SI DMA address");
        auto rdram=ram.begin()+siAddress;
        if(toPif){
            std::copy_n(rdram,Joybus::Size,joybus.pif.begin());
            joybus.exchange();
        }else{
            std::copy(joybus.pif.begin(),joybus.pif.end(),rdram);
        }
        // Synchronous for now: status is visible, but no MI signal or cycle timing.
        siInterrupt=true;
    }
    void write(u32 a,u32 v,unsigned n){
        if(a&(n-1))throw std::runtime_error("Unaligned CPU write");
        a=phys(a);
        if(a<ramSize && n<=ramSize-a){put(ram,a,v,n);return;}
        if(n==4 && a>=viBase && (a-viBase)/4<vi.size()){vi[(a-viBase)/4]=v;return;}
        if(n==4 && a==0x04100000u){dpcStart=v&0x00fffff8u;return;}
        if(n==4 && a==0x04100004u){runRdp(v&0x00fffff8u);return;}
        if(n==4 && a==siBase){siAddress=v&0x00ffffffu;return;}
        if(n==4 && a==siBase+0x10){siDma(true,v);return;}
        if(n==4 && a==siBase+0x04){siDma(false,v);return;}
        if(n==4 && a==siBase+0x18){siInterrupt=false;return;}
        throw std::runtime_error("Unmapped CPU write");
    }
    void step(){
        const u32 here=pc, ins=read(here,4), op=ins>>26;
        const unsigned a=(ins>>21)&31,b=(ins>>16)&31,d=(ins>>11)&31,shift=(ins>>6)&31;
        const u32 imm=ins&65535u, addr=u32(r[a])+u32(s16(imm));
        pc=next;next+=4;
        switch(op){
        case 0:
            switch(ins&63u){
            case 0:r[d]=s32(u32(r[b])<<shift);break;
            case 2:r[d]=s32(u32(r[b])>>shift);break;
            case 8:next=u32(r[a]);break;
            case 0x21:r[d]=s32(u32(r[a])+u32(r[b]));break;
            case 0x24:r[d]=r[a]&r[b];break;
            case 0x25:r[d]=r[a]|r[b];break;
            case 0x26:r[d]=r[a]^r[b];break;
            default:throw std::runtime_error("Unsupported SPECIAL opcode");
            }break;
        case 2:case 3:
            if(op==3)r[31]=s32(here+8);
            next=((here+4)&0xf0000000u)|((ins&0x03ffffffu)<<2);break;
        case 4:case 5:
            if((r[a]==r[b])==(op==4))next=here+4+u32(s16(imm)*4);
            break;
        case 9:r[b]=s32(addr);break;
        case 0xc:r[b]=r[a]&imm;break;
        case 0xd:r[b]=r[a]|imm;break;
        case 0xe:r[b]=r[a]^imm;break;
        case 0xf:r[b]=s32(imm<<16);break;
        case 0x21:r[b]=u64(int64_t(s16(read(addr,2))));break;
        case 0x23:r[b]=s32(read(addr,4));break;
        case 0x25:r[b]=read(addr,2);break;
        case 0x28:write(addr,u32(r[b]),1);break;
        case 0x29:write(addr,u32(r[b]),2);break;
        case 0x2b:write(addr,u32(r[b]),4);break;
        default:throw std::runtime_error("Unsupported primary opcode");
        }
        r[0]=0;
    }
    Bytes scanout320x240() const {
        // This first VI slice supports progressive fixtures configured as RGBA5551
        // with exactly 320 pixels per row; it does not simulate VI filters/timing.
        const size_t org=vi[1]&0x00ffffffu;
        if((vi[0]&3u)!=2 || (vi[0]&0x40u) || vi[2]!=320 || (org&1) ||
           org>=ram.size() || 320u*240u*2>ram.size()-org)
            throw std::runtime_error("Not a supported 320x240 VI fixture");
        Bytes rgb(320u*240u*3);
        for(size_t i=0;i<320u*240u;++i){
            const auto p=(u32(ram[org+2*i])<<8)|ram[org+2*i+1];
            for(unsigned j=0;j<3;++j){const auto v=(p>>(11-5*j))&31;rgb[3*i+j]=Byte((v<<3)|(v>>2));}
        }
        return rgb;
    }
};
static Bytes fixture(){
    // Original test program, ROM bytes only; no Nintendo IPL, code or assets.
    constexpr u32 code[] = {
        0x3c08a440, 0x34090002, 0xad090000, // VI control = RGBA5551
        0x3c090010, 0xad090004, 0x34090140, 0xad090008, // origin, width
        0x3c0a8010, 0x3c0b0001, 0x356b2c00, 0x340c07c1, // ptr, 76800 px, green
        0xa54c0000, 0x256bffff, 0x1560fffd, 0x254a0002, // store, loop, delay advances ptr
        0x1000ffff, 0x00000000 // idle loop
    };
    Bytes rom(0x1000+sizeof code,0);
    put(rom,0,0x80371240u,4);put(rom,8,0x80000400u,4);
    for(size_t i=0;i<sizeof code/4;++i)put(rom,0x1000+i*4,code[i],4);
    return rom;
}
static Bytes rdpFixture(){
    constexpr u32 code[]={
        0x3c08a440,0x34090002,0xad090000,
        0x3c090010,0xad090004,0x34090140,0xad090008,
        0x3c08a410,0x34090500,0xad090000,0x34090548,0xad090004,
        0x1000ffff,0
    };
    const auto xy=[](u32 x,u32 y){return (x<<14)|(y<<2);};
    const u32 list[]={
        0xff10013f,0x00100000, // image 320 wide, RGBA5551
        0xef300000,0, // fill cycle
        0xed000000,xy(320,240),
        0xf7000000,0x003f003fu,
        0xf6000000|xy(319,239),xy(0,0),
        0xed000000|xy(40,60),xy(80,90),
        0xf7000000,0xf801f801u,
        0xf6000000|xy(110,110),xy(20,20),
        0xe9000000,0
    };
    Bytes rom(0x1000+0x100+sizeof list,0);
    put(rom,0,0x80371240u,4);put(rom,8,0x80000400u,4);
    for(size_t i=0;i<sizeof code/4;++i)put(rom,0x1000+4*i,code[i],4);
    for(size_t i=0;i<sizeof list/4;++i)put(rom,0x1100+4*i,list[i],4);
    return rom;
}
static void demand(bool ok,const char* s){if(!ok)throw std::runtime_error(s);}
static void testJoybus(){
    // A direct-boot guest sends an ordinary 64-byte PIF request through SI,
    // reads completion, fetches the reply, and acknowledges SI status.
    constexpr u32 code[]={
        0x3c08a480,0x34090600,0xad090000, // SI_DRAM_ADDR=600
        0x3c091fc0,0x352907c0,0xad090010, // SI_PIF_ADDR_WR64B
        0x8d0a0018,0xad090004,0xad000018, // status, RD64B, ack
        0x8d0b0018,0x1000ffff,0
    };
    const Joybus::Packet request={
        0xff,1,3,0,0x55,0x55,0x55, // padding, port 1 identify
        1,4,1,0x55,0x55,0x55,0x55, // port 2 read
        1,4,1,0x55,0x55,0x55,0x55, // port 3 disconnected
        1,4,1,0x55,0x55,0x55,0x55, // port 4 read
        1,3,0,0x55,0x55,0x55,0xfe   // cartridge channel, end
    };
    Bytes rom(0x1240,0);
    put(rom,0,0x80371240u,4);put(rom,8,0x80000400u,4);
    for(size_t i=0;i<sizeof code/4;++i)put(rom,0x1000+4*i,code[i],4);
    std::copy(request.begin(),request.end(),rom.begin()+0x1200);
    rom.back()=1;
    Machine m;
    m.joybus.ports={Joybus::Controller{true,0,0,0},Joybus::Controller{true,0x800f,-73,61},
                    Joybus::Controller{},Joybus::Controller{true,0x2030,43,-82}};
    m.load(std::move(rom));
    for(unsigned i=0;i<10;++i)m.step();
    auto expected=request;
    expected[4]=5;expected[5]=0;expected[6]=2;
    expected[10]=0x80;expected[11]=0x0f;expected[12]=183;expected[13]=61;
    expected[15]=0x84;
    expected[24]=0x20;expected[25]=0x30;expected[26]=43;expected[27]=174;
    expected[29]=0x83;
    demand(std::equal(expected.begin(),expected.end(),m.ram.begin()+0x600),"Joybus reply differs from golden bytes");
    demand(m.r[10]==0x1000 && m.r[11]==0,"SI completion or acknowledge failed");
    Joybus malformed;
    malformed.pif[0]=63;malformed.pif[1]=63;malformed.pif.back()=1;
    bool blocked=false;
    try{malformed.exchange();}catch(const std::runtime_error&){blocked=true;}
    demand(blocked,"Joybus packet escaped PIF RAM");
    std::cout<<"PASS: guest SI DMA and four controller ports, analog and C-buttons, disconnected device status\n";
}
int main(int argc,char**argv){
    try{
        bool useGles=argc>1 && std::string(argv[1])=="--gles";
        int output=useGles?2:1;
        if(argc>output+1)throw std::runtime_error("usage: fresh64 [--gles] [path-to-fixture.ppm]");
#ifndef FRESH64_GLES
        demand(!useGles,"This executable was built without OpenGL ES");
#endif
        testJoybus();
        Bytes ref;
        for(unsigned order=0;order<3;++order){
            auto rom=fixture();
            if(order==1)for(size_t i=0;i<rom.size();i+=2)std::swap(rom[i],rom[i+1]);
            if(order==2)for(size_t i=0;i<rom.size();i+=4){std::swap(rom[i],rom[i+3]);std::swap(rom[i+1],rom[i+2]);}
            Machine m;m.load(std::move(rom));
            for(unsigned i=0;i<11+76800u*4;++i)m.step();
            demand(m.r[0]==0 && m.r[10]==0xffffffff80125800ull && m.r[11]==0,"CPU loop or delay slot failed");
            auto rgb=m.scanout320x240();
            for(size_t i=0;i<rgb.size();i+=3)demand(rgb[i]==0&&rgb[i+1]==255&&rgb[i+2]==0,"Missing guest-drawn pixel");
            if(order==0)ref=std::move(rgb);else demand(rgb==ref,"Byte order changed the image");
            bool stopped=false;
            try{(void)m.read(0x80100001u,2);}catch(const std::runtime_error&){stopped=true;}
            demand(stopped,"Unaligned CPU read did not trap");
        }
        Machine gfx;
#ifdef FRESH64_GLES
        std::unique_ptr<GlesRdp> backend;
        if(useGles){
            backend=std::make_unique<GlesRdp>();
            gfx.gles=backend.get();
            std::cout<<"OpenGL ES renderer: "<<backend->renderer()<<'\n';
        }
#endif
        gfx.load(rdpFixture());
        for(unsigned i=0;i<12;++i)gfx.step();
        auto frame=gfx.scanout320x240();
#ifdef FRESH64_GLES
        if(backend){
            demand(backend->drawCount()==2,"Guest did not issue both OpenGL ES draws");
            // Exercise a nonzero origin, odd starting x, unequal guest halfwords,
            // and the unwritten gap between two GPU draws.
            Bytes patterned(2*320*240+128,0x5a);
            backend->draw(128,1,2,3,3,0x1234abcdu);
            backend->draw(128,5,2,7,3,0xf03f8074u);
            backend->flush(patterned);
            for(size_t i=0;i<patterned.size();i+=2){
                u32 wanted=0x5a5a;
                if(i==128+2*(2*320+1))wanted=0xabcd;
                if(i==128+2*(2*320+2))wanted=0x1234;
                if(i==128+2*(2*320+5))wanted=0x8074;
                if(i==128+2*(2*320+6))wanted=0xf03f;
                demand((u32(patterned[i])<<8|patterned[i+1])==wanted,"GLES fill halfwords or coverage mask failed");
            }
            std::cout<<"PASS: OpenGL ES RDP fill byte order and untouched pixels\n";
        }
#endif
        for(unsigned y=0;y<240;++y)for(unsigned x=0;x<320;++x){
            const auto i=3u*(y*320+x);
            const bool inside=x>=40 && x<80 && y>=60 && y<90;
            demand(frame[i]==(inside?255:0) && frame[i+1]==0 && frame[i+2]==(inside?0:255),
                   "RDP scissor or fill rectangle produced an incorrect pixel");
        }
        std::cout<<"PASS: guest-triggered RDP list, full 320x240 fill, 40x30 clipped rectangle\n";
        if(argc>output){
            std::ofstream f(argv[output],std::ios::binary);
            f<<"P6\n320 240\n255\n";f.write(reinterpret_cast<const char*>(frame.data()),frame.size());
            demand(bool(f),"Cannot write PPM");
        }
        std::cout<<"PASS: three cartridge byte orders, MIPS delay slot, and all 76800 guest-written pixels\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

