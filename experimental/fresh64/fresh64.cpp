#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>
#include "joybus.hpp"
#include "cartridge_pi.hpp"
#include "cartridge_profile.hpp"
#include "cartridge_sram.hpp"
#include "flash_ram.hpp"
#include "native_ai.hpp"
#include "vi_geometry.hpp"
#include "rsp_sp.hpp"
#include "rsp_core.hpp"
#ifdef __linux__
#include "linux_pad.hpp"
#endif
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
    GameStorage storage;
    CartridgePi pi;
    fresh64::Sp sp;
    fresh64::RspCore rsp;
    CartridgeSram sram;
    fresh64::FlashRam flash;
    CartridgeProfile profile;
    mutable michael64::NativeAi ai;
    michael64::AiRegion audioRegion=michael64::AiRegion::Ntsc;
    mutable uint64_t aiLastStep=0,aiPhase=0;
    uint64_t guestSteps=0;
    unsigned rspClockPhase=0;
    void (*audioSink)(michael64::AiPcmFrame,void*)=nullptr;
    void* audioContext=nullptr;
#ifdef __linux__
    fresh64::linux_input::LinuxPads* linuxInput=nullptr;
#endif
    u32 siAddress=0;
    static constexpr u32 miBase=0x04300000u, miSi=2, miPi=16;
    static constexpr u32 rcpIp=1u<<10, exl=2, erl=4, bev=1u<<22;
    // Bring-up scheduler ticks are CPU steps, not measured SI bus cycles.
    static constexpr unsigned siDmaTicks=64;
    unsigned siRemaining=0;
    u32 siLatchedAddress=0, miMask=0;
    bool siToPif=false, siInterrupt=false, siDmaError=false;
    bool delaySlot=false;
    u32 status=0, cause=0, epc=0, errorEpc=0;
    std::array<u32,14> vi{};
    std::array<u64,32> r{};
    u32 pc=0,next=0;
    static constexpr u32 dpcBase=0x04100000u;
    u32 dpcStart=0,dpcEnd=0,dpcFlags=0,colorBase=0,fill=0;
    bool dpInterrupt=false;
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
    void configureCartridge(CartridgeProfile hardware){
        profile=hardware;
        using Kind=CartridgeSram::Kind;
        sram.configure(hardware.save==SaveHardware::Sram32KiB ? Kind::K32 :
                       hardware.save==SaveHardware::Sram96KiB ? Kind::BankedK96 :
                       hardware.save==SaveHardware::Sram128KiB ? Kind::ContiguousK128 : Kind::None);
        flash.bytes.fill(0xff);flash.dirty=false;
        auto model=fresh64::FlashRam::Model::MX29L1100;
        if(hardware.rtc && cart.size()>=64 && cart[0x3c]=='A' && cart[0x3d]=='F')
            model=fresh64::FlashRam::Model::MN63F8MPN;
        flash.select(model);
        joybus.eepromSize=hardware.save==SaveHardware::Eeprom4Kbit?512:
                         hardware.save==SaveHardware::Eeprom16Kbit?2048:0;
        joybus.eeprom.fill(0xff);joybus.eepromDirty=false;
        joybus.rtc.present=hardware.rtc;
    }
    void setConsoleRegion(michael64::AiRegion region){
        audioRegion=region;
        ai=michael64::NativeAi(region);
        aiLastStep=guestSteps;aiPhase=0;
    }
    void load(Bytes c,bool directTrace=false){
        cart=normalize(std::move(c));
        storage.setTitle(cart);
        configureCartridge(cartridgeProfile(cart));
        pc=word(cart,8);next=pc+4;
        u32 dst=phys(pc);
        const size_t count=directTrace?std::min<size_t>(cart.size()-0x1000,1u<<20):cart.size()-0x1000;
        if((pc&3)||dst>=ram.size()||count>ram.size()-dst)
            throw std::runtime_error("Direct-boot copy does not fit RDRAM");
        std::copy_n(cart.begin()+0x1000,count,ram.begin()+dst);
        if(directTrace){
            put(ram,0x300,audioRegion==michael64::AiRegion::Pal?0u:
                audioRegion==michael64::AiRegion::Mpal?2u:1u,4);
            put(ram,0x304,0,4);
            put(ram,0x308,0xb0000000u,4);
            put(ram,0x30c,0,4);
            put(ram,0x318,4u<<20,4);
        }
        // This bounded diagnostic deliberately does not pretend to emulate the
        // IPL/PIF boot chain or its register state.
    }
    static constexpr u32 romBase=0x10000000u, flashBase=0x08000000u;
    bool readRom(u32 address,Byte* out,size_t n) const {
        if(address<romBase || address>=0x1fc00000u)return false;
        const auto pos=size_t(address-romBase);
        if(pos>cart.size() || n>cart.size()-pos)return false;
        std::copy_n(cart.data()+pos,n,out);
        return true;
    }
    bool dmaReadCart(u32 address,Byte* out,size_t n){
        if(profile.save==SaveHardware::Flash128KiB && address>=flashBase &&
           address-flashBase<fresh64::FlashRam::Size)
            return flash.dmaRead(address-flashBase,out,n);
        return readRom(address,out,n) || sram.read(address,out,n);
    }
    bool dmaWriteCart(u32 address,const Byte* in,size_t n){
        if(profile.save==SaveHardware::Flash128KiB && address>=flashBase &&
           address-flashBase<fresh64::FlashRam::Size)
            return flash.dmaWrite(address-flashBase,in,n);
        return sram.write(address,in,n);
    }
    void syncAudio() const {
        // Time adapter for the bring-up interpreter: one CPU step per call,
        // not a claim of calibrated instruction or memory timing.
        if(aiLastStep==guestSteps)return;
        uint64_t ticks=(guestSteps-aiLastStep)*michael64::NativeAi::clockHz(audioRegion)+aiPhase;
        aiLastStep=guestSteps;
        aiPhase=ticks%93750000u;
        ai.advance(ticks/93750000u,[this](u32 addr){return addr<=ram.size()-4?word(ram,addr):0u;},
            [this](michael64::AiPcmFrame frame){if(audioSink)audioSink(frame,audioContext);});
    }
    u32 pendingMi() const {return (siInterrupt?miSi:0)|(pi.irq()?miPi:0)|
        (ai.irqPending()?michael64::NativeAi::miBit:0)|(sp.interrupt()?1u:0)|(dpInterrupt?32u:0);}
    fresh64::vi::Geometry nativeVideo() const {return fresh64::vi::decode(vi);}
    struct NativeField {unsigned width=0,height=0;Bytes rgb;};
    NativeField scanoutNativeField() const {
        const auto v=nativeVideo();
        if(!v.visible())return {};
        if(!v.containsPointField(ram.size()))throw std::runtime_error("VI field exceeds RDRAM");
        NativeField f;
        f.width=v.xVideo.size();f.height=v.activeFieldLines();
        f.rgb.resize(3u*f.width*f.height);
        auto* out=f.rgb.data();
        for(unsigned y=0;y<f.height;++y)for(unsigned x=0;x<f.width;++x){
            const auto p=size_t(v.sourceAddress(x,y));
            if(v.pixel==fresh64::vi::Pixel::Rgba8888){
                *out++=ram[p];*out++=ram[p+1];*out++=ram[p+2];
            }else{
                const unsigned rgba=(unsigned(ram[p])<<8)|ram[p+1];
                for(unsigned shift:{11u,6u,1u}){
                    const unsigned c=(rgba>>shift)&31u;
                    *out++=Byte((c<<3)|(c>>2));
                }
            }
        }
        return f;
    }
    u32 read(u32 a,unsigned n){
        if(a&(n-1))throw std::runtime_error("Unaligned CPU read");
        a=phys(a);
        if(a<ramSize && n<=ramSize-a){
            u32 v=0;
            for(unsigned i=0;i<n;++i)v=(v<<8)|ram[a+i];
            return v;
        }
        if(a>=fresh64::Sp::DmemBase && a<fresh64::Sp::DmemBase+8192)
            return sp.readMem(a-fresh64::Sp::DmemBase,n);
        if(n==4 && a>=fresh64::Sp::RegBase && a<fresh64::Sp::RegBase+32)
            return sp.readReg((a-fresh64::Sp::RegBase)/4);
        if(n==4 && a==fresh64::Sp::PcBase)return sp.readPc();
        if(n==4 && a>=dpcBase && a<dpcBase+32)return readDp((a-dpcBase)/4);
        if(n==4 && a>=viBase && (a-viBase)/4<vi.size())return vi[(a-viBase)/4];
        if(a>=pifRamBase && a-pifRamBase<Joybus::Size && n<=Joybus::Size-(a-pifRamBase)){
            u32 value=0;
            for(unsigned i=0;i<n;++i)value=(value<<8)|joybus.pif[a-pifRamBase+i];
            return value;
        }
        if(n==4 && a==siBase)return siAddress;
        if(n==4 && a==siBase+0x18)
            return (siRemaining?1u:0u)|(siDmaError?8u:0u)|(siInterrupt?0x1000u:0u);
        if(n==4 && a>=CartridgePi::Base && a<CartridgePi::Base+CartridgePi::RegBytes)
            return pi.read(a-CartridgePi::Base);
        if(n==4 && a>=michael64::NativeAi::base && a<michael64::NativeAi::base+32){
            syncAudio();return ai.read(a-michael64::NativeAi::base);
        }
        if(n==4 && a==miBase+8)return pendingMi();
        u32 flashWord=0;
        if(n==4 && profile.save==SaveHardware::Flash128KiB && a>=flashBase &&
           a-flashBase<fresh64::FlashRam::Size && flash.read32(a-flashBase,flashWord))return flashWord;
        std::array<Byte,4> data{};
        if(readRom(a,data.data(),n) || sram.read(a,data.data(),n)){
            u32 value=0;for(unsigned i=0;i<n;++i)value=(value<<8)|data[i];
            return value;
        }
        if(n==4 && a==miBase+0xc)return miMask;
        throw std::runtime_error("Unmapped CPU read");
    }
    static unsigned coord(u32 v){return (v&0xfffu)>>2;}
    void runRdp(u32 end) {
        const bool xbus=(dpcFlags&1)!=0;
        if(xbus){
            const auto startBank=dpcStart&~0xfffu;
            if(end<dpcStart || end-startBank>4096)throw std::runtime_error("Wrapped XBUS RDP range not implemented");
        }
        if(end<dpcStart || (end|dpcStart)&7u || (!xbus && end>ram.size()))
            throw std::runtime_error("Invalid RDP range");
        for(u32 k=dpcStart;k<end;k+=8){
            const auto a=xbus?sp.readMem(k&0xfffu,4):word(ram,k);
            const auto b=xbus?sp.readMem((k+4)&0xfffu,4):word(ram,k+4);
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
                    if(colorWidth==320 && bottom<=240 && (xbus || last<=dpcStart || first>=end)){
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
            case 0xe9:dpInterrupt=true;break; // FullSync on the synchronous reference path.
            default:throw std::runtime_error("Unsupported RDP command");
            }
        }
#ifdef FRESH64_GLES
        if(gles)gles->flush(ram);
#endif
        dpcStart=end;
    }
    u32 readDp(unsigned reg) const {
        switch(reg){
        case 0:case 2:return dpcStart;
        case 1:return dpcEnd;
        case 3:return dpcFlags;
        default:return 0; // counters are not modelled
        }
    }
    void writeDp(unsigned reg,u32 v){
        switch(reg){
        case 0:dpcStart=v&0x00fffff8u;break;
        case 1:
            dpcEnd=v&0x00fffff8u;
            if(!(dpcFlags&6))runRdp(dpcEnd);
            break;
        case 3:{
            const bool frozen=dpcFlags&2;
            for(unsigned i=0;i<3;++i){
                const unsigned bits=(v>>(2*i))&3;
                if(bits==1)dpcFlags&=~(1u<<i);
                if(bits==2)dpcFlags|=1u<<i;
            }
            if(frozen && !(dpcFlags&6) && dpcEnd>dpcStart)runRdp(dpcEnd);
            break;
        }
        default:break;
        }
    }
    void siDma(bool toPif,u32 address){
        if(siRemaining){siDmaError=true;return;}
        if(address!=pifRamBase || (siAddress&7) || siAddress>ramSize-Joybus::Size)
            throw std::runtime_error("Unsupported SI DMA address");
        siDmaError=false;
        siLatchedAddress=siAddress;
        siToPif=toPif;
        siRemaining=siDmaTicks;
    }
    void attachStorage(const std::filesystem::path& folder){
        storage.bind(folder);
        joybus.loadStorage(storage);
        if(!sram.image().empty()){
            Bytes image(sram.image().size());
            if(storage.read("cartridge.sra",image.data(),image.size()))sram.loadImage(image);
        }
        if(profile.save==SaveHardware::Flash128KiB)
            storage.read("cartridge.fla",flash.bytes.data(),flash.bytes.size());
    }
    void flushStorage(){
        if(!storage.available())return;
        joybus.flushStorage(storage);
        if(sram.dirty()){
            storage.write("cartridge.sra",sram.image().data(),sram.image().size());
            sram.markClean();
        }
        if(flash.dirty){
            storage.write("cartridge.fla",flash.bytes.data(),flash.bytes.size());
            flash.dirty=false;
        }
    }
    void clockSi(){
        if(!siRemaining || --siRemaining)return;
        auto rdram=ram.begin()+siLatchedAddress;
        if(siToPif){
            std::copy_n(rdram,Joybus::Size,joybus.pif.begin());
            if(joybus.pif.back()&1u){
#ifdef __linux__
                if(linuxInput){
                    linuxInput->poll();
                    const auto ports=linuxInput->snapshot();
                    for(unsigned i=0;i<ports.size();++i){
                        const auto& pad=ports[i];
                        joybus.ports[i]={pad.connected,pad.buttons,pad.x,pad.y};
                        if(!pad.connected)joybus.paks[i].motor=false;
                    }
                }
#endif
                joybus.exchange();
#ifdef __linux__
                if(linuxInput)for(unsigned i=0;i<joybus.ports.size();++i){
                    const auto& pak=joybus.paks[i];
                    linuxInput->set_rumble(i,pak.type==Joybus::Accessory::RumblePak && pak.motor);
                }
#endif
            }
        }else{
            std::copy(joybus.pif.begin(),joybus.pif.end(),rdram);
        }
        siInterrupt=true;
    }
    u32 readCause() const {
        return cause|((pendingMi()&miMask)?rcpIp:0);
    }
    void interruptEntry(){
        epc=delaySlot?pc-4:pc;
        cause=(cause&~0x8000007cu)|(delaySlot?0x80000000u:0u);
        status|=exl;
        pc=(status&bev)?0xbfc00380u:0x80000180u;
        next=pc+4;
        delaySlot=false;
    }
    void cop0(u32 ins,unsigned op,unsigned b,unsigned d){
        if(ins==0x42000018u){
            if(status&erl){pc=errorEpc;status&=~erl;}
            else {pc=epc;status&=~exl;}
            next=pc+4;
            delaySlot=false;
            return;
        }
        if((ins&0x7ffu) || (op!=0 && op!=4))
            throw std::runtime_error("Unsupported COP0 opcode");
        if(d==13){
            if(op==0)r[b]=s32(readCause());
            else cause=(cause&~0x300u)|(u32(r[b])&0x300u);
            return;
        }
        u32* reg=d==12?&status:d==14?&epc:d==30?&errorEpc:nullptr;
        if(!reg)throw std::runtime_error("Unsupported COP0 register");
        if(op==0)r[b]=s32(*reg);
        else *reg=u32(r[b]);
    }
    void write(u32 a,u32 v,unsigned n){
        if(a&(n-1))throw std::runtime_error("Unaligned CPU write");
        a=phys(a);
        if(a<ramSize && n<=ramSize-a){put(ram,a,v,n);return;}
        if(a>=fresh64::Sp::DmemBase && a<fresh64::Sp::DmemBase+8192){
            sp.writeMem(a-fresh64::Sp::DmemBase,v,n);return;
        }
        if(n==4 && a>=fresh64::Sp::RegBase && a<fresh64::Sp::RegBase+32){
            sp.writeReg((a-fresh64::Sp::RegBase)/4,v);return;
        }
        if(n==4 && a==fresh64::Sp::PcBase){sp.writePc(v);rsp.pcWritten();return;}
        if(n==4 && a>=viBase && (a-viBase)/4<vi.size()){vi[(a-viBase)/4]=v;return;}
        if(n==4 && a>=dpcBase && a<dpcBase+32){writeDp((a-dpcBase)/4,v);return;}
        if(a>=pifRamBase && a-pifRamBase<Joybus::Size && n<=Joybus::Size-(a-pifRamBase)){
            for(unsigned i=0;i<n;++i)joybus.pif[a-pifRamBase+i]=Byte(v>>(8*(n-i-1)));
            return;
        }
        if(n==4 && a==siBase){siAddress=v&0x00ffffffu;return;}
        if(n==4 && a==siBase+0x10){siDma(true,v);return;}
        if(n==4 && a==siBase+0x04){siDma(false,v);return;}
        if(n==4 && a==siBase+0x18){siInterrupt=false;return;}
        if(n==4 && a>=CartridgePi::Base && a<CartridgePi::Base+CartridgePi::RegBytes){
            pi.write(a-CartridgePi::Base,v);return;
        }
        if(n==4 && a>=michael64::NativeAi::base && a<michael64::NativeAi::base+32){
            syncAudio();ai.write(a-michael64::NativeAi::base,v);return;
        }
        if(n==4 && profile.save==SaveHardware::Flash128KiB && a>=flashBase &&
           a-flashBase<fresh64::FlashRam::Size && flash.write32(a-flashBase,v))return;
        std::array<Byte,4> data{};
        for(unsigned i=0;i<n;++i)data[i]=Byte(v>>(8*(n-i-1)));
        if(sram.write(a,data.data(),n))return;
        if(n==4 && a==miBase){if(v&0x800u)dpInterrupt=false;return;}
        if(n==4 && a==miBase+0xc){
            for(unsigned i=0;i<6;++i){
                if(v&(1u<<(2*i)))miMask&=~(1u<<i);
                if(v&(2u<<(2*i)))miMask|=1u<<i;
            }
            return;
        }
        throw std::runtime_error("Unmapped CPU write");
    }
    void step(){
        clockSi();
        ++guestSteps;
        // Only advance devices with work pending. AI uses batches so empty
        // queues do not impose one oscillator update per interpreted opcode.
        if(pi.active())pi.tick(ram.data(),ram.size(),
            [this](u32 a,Byte* out,size_t n){return dmaReadCart(a,out,n);},
            [this](u32 a,const Byte* in,size_t n){return dmaWriteCart(a,in,n);});
        sp.tick(ram.data(),ram.size());
        // RCP/RSP nominal clock is 2/3 of CPU clock. This interpreter's
        // step is one nominal CPU cycle, not a bus-contention timing model.
        rspClockPhase+=2;
        if(rspClockPhase>=3){
            rspClockPhase-=3;
            if(!sp.halted())rsp.step(sp,[this](unsigned i){return readDp(i);},
                                         [this](unsigned i,u32 v){writeDp(i,v);});
        }
        if((guestSteps&63u)==0)syncAudio();
        if((status&7)==1 && (readCause()&status&0xff00u)){
            interruptEntry();
            return;
        }
        const u32 here=pc, ins=read(here,4), op=ins>>26;
        const unsigned a=(ins>>21)&31,b=(ins>>16)&31,d=(ins>>11)&31,shift=(ins>>6)&31;
        const u32 imm=ins&65535u, addr=u32(r[a])+u32(s16(imm));
        pc=next;next+=4;delaySlot=false;
        switch(op){
        case 0:
            switch(ins&63u){
            case 0:r[d]=s32(u32(r[b])<<shift);break;
            case 2:r[d]=s32(u32(r[b])>>shift);break;
            case 8:next=u32(r[a]);delaySlot=true;break;
            case 0x21:r[d]=s32(u32(r[a])+u32(r[b]));break;
            case 0x24:r[d]=r[a]&r[b];break;
            case 0x25:r[d]=r[a]|r[b];break;
            case 0x26:r[d]=r[a]^r[b];break;
            default:throw std::runtime_error("Unsupported SPECIAL opcode");
            }break;
        case 2:case 3:
            if(op==3)r[31]=s32(here+8);
            next=((here+4)&0xf0000000u)|((ins&0x03ffffffu)<<2);delaySlot=true;break;
        case 4:case 5:
            delaySlot=true;
            if((r[a]==r[b])==(op==4))next=here+4+u32(s16(imm)*4);
            break;
        case 8:{
            const u32 before=u32(r[a]);
            if(((before^addr)&(u32(s16(imm))^addr)&0x80000000u)!=0)
                throw std::runtime_error("ADDI overflow exception not implemented");
            r[b]=s32(addr);break;
        }
        case 9:r[b]=s32(addr);break;
        case 0xc:r[b]=r[a]&imm;break;
        case 0xd:r[b]=r[a]|imm;break;
        case 0xe:r[b]=r[a]^imm;break;
        case 0xf:r[b]=s32(imm<<16);break;
        case 0x10:cop0(ins,a,b,d);break;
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
        0x8d0a0018,0x314c0001,0x1580fffd,0, // wait for write DMA
        0xad090004, // SI_PIF_ADDR_RD64B
        0x8d0a0018,0x314c0001,0x1580fffd,0, // wait for read DMA
        0xad000018,0x8d0b0018,0x1000ffff,0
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
    for(unsigned i=0;i<256;++i)m.step();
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
static void testSerialInterrupt(){
    Machine m;
    constexpr u32 base=0x80000000u;
    for(unsigned i=0;i<4;++i)put(m.ram,0x400+i*4,0,4);
    put(m.ram,0x400,0x10000002u,4); // taken branch to 0x40c
    put(m.ram,0x404,0x24420001u,4); // addiu v0,v0,1 in delay slot
    const u32 handler[]={
        0x40036800, // mfc0 v1,Cause
        0x40047000, // mfc0 a0,EPC
        0x40056000, // mfc0 a1,Status
        0x3c06a430,0x8cc70008, // read MI_INTR
        0x3c06a480,0xacc00018, // acknowledge SI
        0x42000018 // eret
    };
    for(size_t i=0;i<sizeof handler/sizeof *handler;++i)put(m.ram,0x180+i*4,handler[i],4);
    m.pc=base+0x400;m.next=m.pc+4;
    m.ram[0x600]=0xfe;m.ram[0x63f]=1;
    m.write(0xa4800000,0x600,4);
    m.write(0xa4800010,Machine::pifRamBase,4);
    demand(m.read(0xa4800018,4)==1 && m.read(0xa4300008,4)==0,"SI busy/completion order wrong");
    // Time the DMA completion across the taken branch delay slot.
    for(unsigned i=0;i<Machine::siDmaTicks-2;++i)m.clockSi();
    m.write(0xa430000c,8,4);
    demand(m.read(0xa430000c,4)==Machine::miSi,"MI did not set SI mask");
    m.status=0x401;
    m.step();
    m.step();
    demand(m.pc==base+0x180 && m.r[2]==0,"SI interrupt did not enter before delay slot");
    for(unsigned i=0;i<sizeof handler/sizeof *handler;++i)m.step();
    demand(u32(m.r[3])==0x80000400u && u32(m.r[4])==base+0x400 && m.r[5]==0x403,
           "SI interrupt Cause, EPC or Status wrong");
    demand(m.r[7]==Machine::miSi && m.read(0xa4300008,4)==0 && m.readCause()==0x80000000u,
           "MI pending did not follow SI acknowledgment");
    demand(m.pc==base+0x400 && m.status==0x401,"ERET did not restore execution");
    m.step();m.step();
    demand(m.pc==base+0x40c && m.r[2]==1,"ERET replayed delay slot incorrectly");
    m.write(0xa430000c,4,4);
    m.write(0xa4800004,Machine::pifRamBase,4);
    for(unsigned i=0;i<Machine::siDmaTicks;++i)m.clockSi();
    demand(m.read(0xa4300008,4)==Machine::miSi && !(m.readCause()&Machine::rcpIp),
           "MI mask must not erase pending SI IRQ or assert CPU IP2");
    m.write(0xa430000c,8,4);
    demand(m.readCause()&Machine::rcpIp,"MI unmask did not forward pending SI IRQ");
    std::cout<<"PASS: timed SI DMA busy/complete, MI mask, CP0 delay-slot interrupt and guest ERET\n";
}
static void testCartridgeBus(){
    Machine m;
    auto c=fixture();
    c.resize(0x2000,0);
    c[0x3c]='E';c[0x3d]='D';c[0x3f]=0x30; // Explicit homebrew SRAM fixture.
    for(unsigned i=0;i<32;++i)c[0x1800+i]=Byte(i^0xaf);
    m.load(std::move(c));
    demand(m.profile.save==SaveHardware::Sram32KiB,"Homebrew save profile did not apply");
    demand(m.read(0xb0000000,4)==0x80371240,"Uncached cart ROM mapping failed");
    m.write(0xbfc007fc,m.read(0xbfc007fc,4)|8u,4);
    demand(m.read(0xbfc007fc,4)==8u,"CPU PIF boot control bit did not survive the write");
    const auto start=[&](u32 address,u32 io,u32 direction){
        m.write(0xa4600000,address,4);m.write(0xa4600004,io,4);
        m.write(0xa4600000+direction,31,4);
        demand(m.read(0xa4600010,4)==1,"PI did not report busy");
        for(unsigned i=0;i<20;++i)m.step();
        demand(m.read(0xa4600010,4)==8 && m.read(0xa4300008,4)==16,"PI completion/MI IRQ failed");
        m.write(0xa4600010,2,4);
        demand(m.read(0xa4300008,4)==0,"PI acknowledgment did not clear MI");
    };
    start(0x3000,0x10001800,12);
    for(unsigned i=0;i<32;++i)demand(m.ram[0x3000+i]==Byte(i^0xaf),"ROM DMA byte mismatch");
    start(0x3000,0x08000000,8);
    demand(m.read(0xa8000000,4)==0xafaeadacu,"CPU SRAM read does not match bus order");
    start(0x3080,0x08000000,12);
    demand(std::equal(m.ram.begin()+0x3000,m.ram.begin()+0x3020,m.ram.begin()+0x3080),"SRAM DMA did not round-trip");
    m.configureCartridge({SaveHardware::Flash128KiB,false});
    m.write(0xa8010000,0xe1000000u,4); // chip ID
    start(0x3100,0x08000000,12);
    demand(word(m.ram,0x3104)==0x00c2001eu,"FlashRAM chip identity through PI failed");
    std::cout<<"PASS: PI register routing, ROM/SRAM DMA, FlashRAM ID and MI interrupt\n";
}
static void testIntegratedAv(){
    Machine m;
    m.load(fixture());
    put(m.ram,0x3000,0x7fff8000,4);put(m.ram,0x3004,0xffff0001,4);
    m.write(0xa4040000,0x1000,4);m.write(0xa4040004,0x3000,4);
    m.write(0xa4040008,7,4);
    demand(m.read(0xa4040018,4)==1,"SP DMA did not report busy");
    m.step();
    demand(m.read(0xa4001000,4)==0x7fff8000 && m.read(0xa4040018,4)==0,
        "SP IMEM DMA did not complete");
    std::vector<michael64::AiPcmFrame> frames;
    m.audioSink=[](michael64::AiPcmFrame f,void* dst){
        static_cast<std::vector<michael64::AiPcmFrame>*>(dst)->push_back(f);
    };
    m.audioContext=&frames;
    m.write(0xa4500000,0x3000,4);
    m.write(0xa4500004,8,4);
    m.write(0xa4500010,1499,4);
    m.write(0xa4500014,15,4);
    m.write(0xa4500008,1,4);
    for(unsigned i=0;i<7000;++i)m.step();
    demand(frames.size()==2 && frames[0].left==32767 && frames[0].right==-32768 &&
        frames[1].left==-1 && frames[1].right==1,"AI sample scheduler or PCM channel order failed");
    demand((m.read(0xa4300008,4)&4)==4,"AI interrupt routing failed");
    m.write(0xa450000c,0,4);
    demand((m.read(0xa4300008,4)&4)==0,"AI acknowledgment failed");
    std::cout<<"PASS: SP IMEM DMA and AI PCM16 output through mapped registers\n";
}
static void testRspFrame([[maybe_unused]] bool useGles){
    Machine gfx;
#ifdef FRESH64_GLES
    std::unique_ptr<GlesRdp> backend;
    if(useGles){
        backend=std::make_unique<GlesRdp>();
        gfx.gles=backend.get();
    }
#endif
    gfx.load(rdpFixture());
    gfx.vi[0]=2;gfx.vi[1]=0x00100000;gfx.vi[2]=320;
    // IMEM code is original. Upload both code and RDP list through SP DMA.
    constexpr u32 code[]={
        0x24010002,0x40815800, // XBUS on via DPC_STATUS
        0x24010500,0x40814000, // start
        0x24010548,0x40814800, // end: dispatch through SP's COP0
        0x0000000d,0
    };
    for(unsigned i=0;i<sizeof code/4;++i)put(gfx.ram,0x3000+4*i,code[i],4);
    // CPU fixture itself is not run: it would send the same list by a second path.
    gfx.pc=0x80004000;gfx.next=gfx.pc+4;
    gfx.write(0xa4040000,0x1000,4);gfx.write(0xa4040004,0x3000,4);gfx.write(0xa4040008,31,4);
    for(unsigned i=0;i<4;++i)gfx.step();
    gfx.write(0xa4040000,0x500,4);gfx.write(0xa4040004,0x500,4);gfx.write(0xa4040008,71,4);
    for(unsigned i=0;i<9;++i)gfx.step();
    gfx.write(0xa4040010,0x101,4); // Interrupt on BREAK, clear HALT
    for(unsigned i=0;i<16;++i)gfx.step();
    demand(gfx.rsp.instructions==7 && gfx.sp.halted(),"RSP execution did not end at BREAK");
    demand((gfx.read(0xa4300008,4)&33u)==33u,"SP BREAK and DP FullSync interrupts not visible");
    gfx.write(0xa4300000,0x800,4);gfx.write(0xa4040010,8,4);
    demand((gfx.read(0xa4300008,4)&33u)==0,"SP/DP IRQ acknowledge failed");
#ifdef FRESH64_GLES
    if(backend)demand(backend->drawCount()==2,"RSP XBUS list did not reach GLES");
#endif
    const auto f=gfx.scanout320x240();
    for(unsigned y=0;y<240;++y)for(unsigned x=0;x<320;++x){
        const auto i=3u*(y*320+x);
        const bool red=x>=40 && x<80 && y>=60 && y<90;
        demand(f[i]==(red?255:0) && f[i+1]==0 && f[i+2]==(red?0:255),"RSP XBUS RDP frame mismatch");
    }
    std::cout<<"PASS: original RSP IMEM program submitted its DMEM display list and drew 76800 correct pixels\n";
}
static void testNativeField(){
    Machine m;
    m.vi={3,0x100,2,0,0,0,525,3093,0,4,2,0,512,1024};
    put(m.ram,0x100,0x123456ff,4);put(m.ram,0x104,0x234567ff,4);
    const auto f=m.scanoutNativeField();
    demand(f.width==4 && f.height==1 &&
        f.rgb==Bytes{0x12,0x34,0x56,0x12,0x34,0x56,0x23,0x45,0x67,0x23,0x45,0x67},
        "VI RGBA8888, stride and scale fixture mismatch");
    m.vi[0]=2;m.vi[1]=0x104;
    put(m.ram,0x104,0xf801003f,4);
    const auto rgb16=m.scanoutNativeField();
    demand(rgb16.rgb==Bytes{255,0,0,255,0,0,0,0,255,0,0,255},"VI RGBA5551 mismatch");
    std::cout<<"PASS: VI register-driven point scanout in RGBA5551 and RGBA8888\n";
}
// Presentation reference for an already complete logical canvas, not a
// substitute for rendering missing edge content or a target GPU path.
static Bytes presentExact2x(const Bytes& rgb){
    constexpr unsigned w=320,h=240,outW=640;
    if(rgb.size()!=w*h*3)throw std::runtime_error("Expected a complete 320x240 canvas");
    Bytes out(outW*h*2*3);
    for(unsigned y=0;y<h;++y){
        auto* row=out.data()+y*2*outW*3;
        for(unsigned x=0;x<w;++x){
            const auto* src=rgb.data()+3*(y*w+x);
            std::copy_n(src,3,row+6*x);std::copy_n(src,3,row+6*x+3);
        }
        std::copy_n(row,outW*3,row+outW*3);
    }
    return out;
}
static int traceRom(const char* path,unsigned steps){
    std::ifstream in(path,std::ios::binary);
    if(!in)throw std::runtime_error("Cannot open cartridge image");
    Bytes rom((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
    Machine m;
    m.load(std::move(rom),true);
    std::cerr<<"Direct-entry diagnostic, not IPL boot; PC=0x"<<std::hex<<m.pc<<std::dec<<'\n';
    struct Entry{u32 pc=0,opcode=0;bool delay=false,readable=false;};
    std::array<Entry,32> history{};
    for(unsigned i=0;i<steps;++i){
        auto& e=history[i%history.size()];
        e={m.pc,0,m.delaySlot,false};
        try{
            if(m.pc>=0x80000000u && m.pc<0xc0000000u){
                const auto p=m.pc&0x1fffffffu;
                if(p<=m.ram.size()-4){e.opcode=word(m.ram,p);e.readable=true;}
            }
            m.step();
        }catch(const std::exception& ex){
            std::cerr<<"Stopped at step "<<i<<": "<<ex.what()<<'\n';
            for(unsigned j=i>=31?i-31:0;j<=i;++j){
                const auto& row=history[j%history.size()];
                std::cerr<<std::hex<<std::setfill('0')<<std::setw(8)<<row.pc<<"  ";
                if(row.readable)std::cerr<<std::setw(8)<<row.opcode;
                else std::cerr<<"????????";
                if(row.delay)std::cerr<<"  delay";
                std::cerr<<'\n';
            }
            std::cerr<<std::hex<<"CP0 status="<<m.status<<" cause="<<m.readCause()
                     <<" epc="<<m.epc<<" MI mask="<<m.miMask<<" pending="<<m.pendingMi()
                     <<" PI dram="<<m.pi.dram<<" cart="<<m.pi.bus
                     <<" SP pc="<<m.sp.readPc()<<" op="<<m.sp.readMem(4096+m.sp.readPc(),4)
                     <<" SP status="<<m.sp.readReg(4)<<" DP current="<<m.readDp(2)
                     <<" DP end="<<m.readDp(1)<<std::dec<<'\n';
            return 2;
        }
    }
    std::cout<<"Diagnostic reached the requested step limit; no gameplay verified\n";
    return 0;
}
int main(int argc,char**argv){
    try{
        if(argc==4 && std::string(argv[1])=="--trace-rom"){
            const auto limit=std::stoul(argv[3]);
            if(!limit || limit>100000000u)throw std::runtime_error("Use a step limit from 1 to 100000000");
            return traceRom(argv[2],unsigned(limit));
        }
        bool useGles=argc>1 && std::string(argv[1])=="--gles";
        int output=useGles?2:1;
        if(argc>output+1)throw std::runtime_error("usage: fresh64 [--gles] [path-to-fixture.ppm]");
#ifndef FRESH64_GLES
        demand(!useGles,"This executable was built without OpenGL ES");
#endif
        testJoybus();
        testSerialInterrupt();
        testCartridgeBus();
        testNativeField();
        testIntegratedAv();
        testRspFrame(useGles);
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
        const auto doubled=presentExact2x(frame);
        for(unsigned y=0;y<480;++y)for(unsigned x=0;x<640;++x){
            const auto i=3u*(y*640+x);
            const bool inside=x>=80 && x<160 && y>=120 && y<180;
            demand(doubled[i]==(inside?255:0) && doubled[i+1]==0 && doubled[i+2]==(inside?0:255),
                "Exact 2x presentation pixel mismatch");
        }
        std::cout<<"PASS: guest RDP fill/scissor, exact 2x output comparison across 307200 pixels\n";
        if(argc>output){
            std::ofstream f(argv[output],std::ios::binary);
            f<<"P6\n320 240\n255\n";f.write(reinterpret_cast<const char*>(frame.data()),frame.size());
            demand(bool(f),"Cannot write PPM");
        }
        std::cout<<"PASS: three cartridge byte orders, MIPS delay slot, and all 76800 guest-written pixels\n";
        return 0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}

