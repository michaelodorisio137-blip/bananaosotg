#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <limits>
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
#include "dd_asic.hpp"
#include "presentation_latch.hpp"
#ifdef __linux__
#include "joybus_linux.hpp"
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
    fresh64::dd::Ipl ddIpl;
    fresh64::dd::Asic ddDrive;
    fresh64::dd::Stage bootStage=fresh64::dd::Stage::Off;
    bool cartVisible=true,handoffRequested=false;
    std::array<u32,8> ri{};
    u32 cartEntry=0;
    static constexpr u32 handoffAddress=0x05ff0000u,handoffMagic=0x4d363442u;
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
    u64 gsPresses=0;
    void (*gsButtonSink)(void*)=nullptr;
    void* gsButtonContext=nullptr;
    void pollLinuxInput(){
        if(!linuxInput)return;
        const auto count=fresh64::linux_input::pollJoybus(joybus,*linuxInput);
        gsPresses+=count;
        for(unsigned i=0;i<count && gsButtonSink;++i)gsButtonSink(gsButtonContext);
    }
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
    // R4300 control registers and TLB state. Cache operations do not change
    // memory in this coherent interpreter (no emulated cache is present).
    std::array<u32,32> cp0{};
    struct TlbEntry {u32 mask=0,hi=0,lo0=0,lo1=0;};
    std::array<TlbEntry,32> tlb{};
    u64 hi=0,lo=0;
    std::array<u64,32> fpr{};
    u32 fcsr=0;
    bool timerPending=false;
    u32 countOffset=0;
    u32 countReg() const {return u32(guestSteps/2)+countOffset;}
    static int64_t signed64(u64 v){return v>>63 ? -1-int64_t(~v) : int64_t(v);}
    static int64_t signed32(u32 v){return v>>31 ? -1-int64_t(~v) : int64_t(v);}
    static u64 sar(u64 v,unsigned shift){return shift?((v>>shift)|((v>>63)?(~u64(0)<<(64-shift)):0)):v;}
    static u32 sar32(u32 v,unsigned shift){return u32(sar(s32(v),shift));}
    static bool negative(u64 v){return (v>>63)!=0;}
    bool tlbMatch(const TlbEntry& t,u32 v) const {
        return ((v^t.hi)&~(t.mask|0x1fffu))==0 && ((t.lo0&t.lo1&1u)||((t.hi^cp0[10])&0xffu)==0);
    }
    std::array<u32,14> vi{};
    bool viInterrupt=false;
    unsigned viField=0;
    u64 viNextStep=~u64(0),viRemainder=0,viFields=0;
    void scheduleVi(){
        // Nominal scanline timer, no HSync leap/bus-contention calibration.
        if(!(vi[6]&0x3ffu)||!(vi[7]&0xfffu)){viNextStep=~u64(0);return;}
        const u64 hz=michael64::NativeAi::clockHz(audioRegion);
        const u64 clocks=(vi[7]&0xfffu)+1;
        const u64 total=clocks*93750000u+viRemainder;
        viNextStep=guestSteps+std::max<u64>(1,total/hz);viRemainder=total%hz;
    }
    void tickVi(){
        if(guestSteps<viNextStep)return;
        unsigned line=(vi[4]&0x3feu)+2;
        if(line>=(vi[6]&0x3ffu)+1){line=0;viField=(vi[0]&64u)?viField^1u:0u;++viFields;}
        vi[4]=line|viField;
        if(vi[4]==(vi[3]&0x3ffu))viInterrupt=true;
        scheduleVi();
    }
    std::array<u64,32> r{};
    u32 pc=0,next=0;
    static constexpr u32 dpcBase=0x04100000u;
    u32 dpcStart=0,dpcEnd=0,dpcFlags=0,colorBase=0,fill=0;
    bool dpInterrupt=false;
    unsigned colorWidth=0, cycleMode=0;
    std::array<u64,64> rdpState{};
#ifdef FRESH64_GLES
    GlesRdp* gles=nullptr;
#endif
    std::array<unsigned,4> scissor{0,0,0,0};
    struct TlbFault:std::runtime_error{
        u32 address;bool write,miss,modified;
        TlbFault(u32 a,bool w,bool m,bool d):std::runtime_error("Guest TLB access fault"),address(a),write(w),miss(m),modified(d){}
    };
    u32 phys(u32 a,bool writing=false) const {
        if(a>=0x80000000u && a<0xc0000000u)return a&0x1fffffffu;
        for(const auto& t:tlb){
            if(!tlbMatch(t,a))continue;
            const u32 pageSize=((t.mask|0x1fffu)+1)/2;
            const u32 entry=(a&pageSize)?t.lo1:t.lo0;
            if(!(entry&2u))throw TlbFault(a,writing,false,false);
            if(writing && !(entry&4u))throw TlbFault(a,writing,false,true);
            return (((entry&0x3fffffc0u)<<6)&~(pageSize-1))|(a&(pageSize-1));
        }
        throw TlbFault(a,writing,true,false);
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
    // Functional PIF IPL2 handoff: the original source's 4 KiB header and
    // IPL3 are copied to SP DMEM and executed as guest instructions. The PIF
    // ROM and CIC serial authentication itself are NOT emulated yet.
    void enterIpl3(bool disk){
        const Bytes& src=disk?ddIpl.bytes:cart;
        if(src.size()<4096)throw std::runtime_error("Missing IPL3");
        const uint8_t seed=disk?0xde:fresh64::dd::cartSeed(fresh64::dd::crc32(src.data()+64,4032));
        std::fill(ram.begin(),ram.end(),0);r={};fpr={};cp0={};tlb={};hi=lo=0;
        status=0x34000000u;cause=epc=errorEpc=fcsr=0;delaySlot=false;timerPending=false;
        countOffset=0u-u32(guestSteps/2);cp0[16]=3;
        siAddress=siLatchedAddress=miMask=siRemaining=0;siInterrupt=siDmaError=siToPif=false;
        pi=CartridgePi{};sp=fresh64::Sp{};rsp=fresh64::RspCore{};
        joybus.pif={};ri={};
        // The functional memory controller has initialized all 8 MiB before
        // entering IPL3. This takes IPL3's documented initialized-RI path;
        // analog RDRAM device calibration is outside this HLE boundary.
        ri[3]=0x14;put(ram,0x318,ramSize,4);
        vi={};viInterrupt=false;viField=0;viNextStep=~u64(0);viRemainder=0;
        dpcStart=dpcEnd=dpcFlags=colorBase=fill=0;dpInterrupt=false;colorWidth=cycleMode=0;rdpState={};scissor={};
        setConsoleRegion(audioRegion);
        std::copy_n(src.begin(),4096,sp.dmem.begin());
        r[11]=s32(0xa4000040u);r[19]=disk?1u:0u;
        r[20]=audioRegion==michael64::AiRegion::Pal?0u:audioRegion==michael64::AiRegion::Mpal?2u:1u;
        r[21]=0;r[22]=seed;r[23]=0;r[29]=s32(0xa4001ff0u);
        if(!disk && seed==0x91){
            // CIC X105 IPL3 consumes the residual PIF transfer-loop state in
            // the first eight IMEM words, unlike the X102 family. Express
            // the documented instruction-level hardware state explicitly.
            // No PIF ROM image is packaged; serial challenge remains HLE.
            constexpr u32 pifResidue[]={
                0x3c0dbfc0u,0x8da807fcu,0x25ad07c0u,0x31080080u,
                0x5500fffcu,0x3c0dbfc0u,0x8da80024u,0x3c0bb000u
            };
            for(unsigned i=0;i<8;++i)sp.writeMem(4096+4*i,pifResidue[i],4);
            r[31]=s32(0xa4001554u);
        }
        pc=0xa4000040u;next=pc+4;
        bootStage=disk?fresh64::dd::Stage::DiskIpl3:fresh64::dd::Stage::CartridgeIpl3;
    }
    void startDd(Bytes c,Bytes ipl,Bytes disk){
        cart=normalize(std::move(c));cartEntry=word(cart,8);
        // Preflight the actual IPL3 family, not a per-title selection.
        (void)fresh64::dd::cartSeed(fresh64::dd::crc32(cart.data()+64,4032));
        ddIpl.load(std::move(ipl));fresh64::dd::Disk media;media.load(std::move(disk));
        ddDrive.attach(std::move(media));cartVisible=false;handoffRequested=false;
        configureCartridge({});enterIpl3(true);
    }
    bool launcherBytesMatch()const{
        const auto& disk=ddDrive.media;
        const size_t dst=disk.entry&0x1fffffffu,n=disk.bootBytes();
        return disk.launcher&&dst<=ram.size()&&n<=ram.size()-dst&&
            std::equal(disk.bootData(),disk.bootData()+n,ram.begin()+dst);
    }
    void trackBoot(){
        using Stage=fresh64::dd::Stage;
        if(bootStage==Stage::DiskIpl3&&pc==0x80260000u)bootStage=Stage::DiskIplApplication;
        if(bootStage==Stage::DiskIplApplication&&pc==ddDrive.media.entry&&launcherBytesMatch())bootStage=Stage::Launcher;
        if(bootStage==Stage::CartridgeIpl3&&pc==cartEntry)bootStage=Stage::CartridgeApplication;
    }
    void stageLauncherFixture(){
        // Explicit test boundary: inject only the original NDD's payload to
        // isolate the guest launcher/virtual slot switch from unfinished IPL.
        const auto& disk=ddDrive.media;
        if(!disk.launcher)throw std::runtime_error("Not a Michael64 launcher disk");
        std::copy_n(disk.bootData(),disk.bootBytes(),ram.begin()+(disk.entry&0x1fffffffu));
        pc=disk.entry;next=pc+4;delaySlot=false;bootStage=fresh64::dd::Stage::Launcher;
    }
    void completeHandoff(){
        if(cartVisible||bootStage!=fresh64::dd::Stage::Launcher)throw std::runtime_error("Invalid boot handoff state");
        handoffRequested=false;cartVisible=true;
        storage.setTitle(cart);configureCartridge(cartridgeProfile(cart));
        // Same physical DD device, disk and RTC survive this virtual reset.
        enterIpl3(false);
    }
    static constexpr u32 romBase=0x10000000u, flashBase=0x08000000u;
    bool readRom(u32 address,Byte* out,size_t n) const {
        if(ddIpl.read(address,out,n))return true;
        if(!cartVisible||address<romBase || address>=0x1fc00000u)return false;
        const auto pos=size_t(address-romBase);
        if(pos>cart.size() || n>cart.size()-pos)return false;
        std::copy_n(cart.data()+pos,n,out);
        return true;
    }
    bool dmaReadCart(u32 address,Byte* out,size_t n){
        if(ddDrive.dmaRead(address,out,n))return true;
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
        (ai.irqPending()?michael64::NativeAi::miBit:0)|(sp.interrupt()?1u:0)|(viInterrupt?8u:0)|(dpInterrupt?32u:0);}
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
            if(n==4){
#if !defined(FRESH64_REFERENCE_READ) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
                u32 value;std::memcpy(&value,ram.data()+a,sizeof value);return __builtin_bswap32(value);
#else
                return (u32(ram[a])<<24)|(u32(ram[a+1])<<16)|(u32(ram[a+2])<<8)|ram[a+3];
#endif
            }
            if(n==2)return (u32(ram[a])<<8)|ram[a+1];
            return ram[a];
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
        // No disk drive fitted: the external PI bus echoes the low address
        // halfword on each 16-bit access (not a fabricated ASIC response).
        if(n==4 && a>=0x05000000u && a<0x06000000u){
            if(ddDrive.attached)return ddDrive.read(a);
            return (a&0xffffu)*0x10001u;
        }
        if(n==4&&a>=0x04700000u&&a<0x04700020u)return ri[(a-0x04700000u)/4];
        if(n==4&&a==miBase+4)return 0x02020102u;
        u32 flashWord=0;
        if(n==4 && profile.save==SaveHardware::Flash128KiB && a>=flashBase &&
           a-flashBase<fresh64::FlashRam::Size && flash.read32(a-flashBase,flashWord))return flashWord;
        std::array<Byte,4> data{};
        if(readRom(a,data.data(),n) || sram.read(a,data.data(),n)){
            u32 value=0;for(unsigned i=0;i<n;++i)value=(value<<8)|data[i];
            return value;
        }
        if(n==4 && a==miBase+0xc)return miMask;
        throw std::runtime_error("Unmapped CPU read physical="+std::to_string(a));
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
            const auto command=(a>>24)&63u;
            const auto payload=(u64(a&0xffffffu)<<32)|b;
            switch(command){
            case 0x3f:
#ifdef FRESH64_GLES
                if(gles)gles->flush(ram);
#endif
                if(((a>>21)&7)!=0 || ((a>>19)&3)!=2)
                    throw std::runtime_error("RDP fixture only supports RGBA5551");
                colorWidth=(a&1023u)+1;
                colorBase=b&0x00ffffffu;
                if(colorBase&7)throw std::runtime_error("Unaligned RDP color image");
                break;
            case 0x2f: rdpState[command]=payload;cycleMode=(a>>20)&3;break;
            case 0x2d:
                if((b>>24)&3)throw std::runtime_error("RDP interlaced scissor not implemented");
                scissor={coord(a>>12),coord(a),coord(b>>12),coord(b)};
                break;
            case 0x37: rdpState[command]=payload;fill=b;break;
            case 0x38:case 0x39:case 0x3a:case 0x3b:case 0x3c:
            case 0x3d:case 0x3e: // Store exact register payloads; no textured/depth rendering yet.
                rdpState[command]=payload;break;
            case 0x36: {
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
            case 0x26:case 0x27:case 0x28: // SyncLoad / SyncPipe / SyncTile.
#ifdef FRESH64_GLES
                if(gles)gles->flush(ram);
#endif
                break; // Synchronous reference operations already completed.
            case 0x29:
#ifdef FRESH64_GLES
                if(gles)gles->flush(ram);
#endif
                dpInterrupt=true;break; // FullSync after completion.
            default:throw std::runtime_error("Unsupported RDP command "+std::to_string((a>>24)&63u));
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
                pollLinuxInput();
#endif
                joybus.exchange();
#ifdef __linux__
                if(linuxInput)fresh64::linux_input::forwardRumble(joybus,*linuxInput);
#endif
            }
        }else{
            std::copy(joybus.pif.begin(),joybus.pif.end(),rdram);
        }
        siInterrupt=true;
    }
    u32 readCause() const {
        return cause|((pendingMi()&miMask)?rcpIp:0)|(ddDrive.irq()?0x800u:0)|(timerPending?0x8000u:0);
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
        if(op==16){
            const auto idx=cp0[0]&31u;
            switch(ins){
            case 0x42000001u: {const auto& t=tlb[idx];cp0[5]=t.mask;cp0[10]=t.hi;cp0[2]=t.lo0;cp0[3]=t.lo1;return;}
            case 0x42000002u:case 0x42000006u:{
                const unsigned i=ins==0x42000002u?idx:unsigned(31-(guestSteps% (32-(cp0[6]&31u))));
                tlb[i]={cp0[5]&0x01ffe000u,cp0[10],cp0[2],cp0[3]};return;}
            case 0x42000008u:{cp0[0]=0x80000000u;for(unsigned i=0;i<tlb.size();++i)if(tlbMatch(tlb[i],cp0[10])){cp0[0]=i;break;}return;}
            default:throw std::runtime_error("Unsupported COP0 operation");
            }
        }
        if((ins&0x7ffu) || (op!=0 && op!=4))
            throw std::runtime_error("Unsupported COP0 opcode");
        if(d==13){
            if(op==0)r[b]=s32(readCause());
            else cause=(cause&~0x300u)|(u32(r[b])&0x300u);
            return;
        }
        if(d==9){if(op==0)r[b]=s32(countReg());else countOffset=u32(r[b])-u32(guestSteps/2);return;}
        if(d==1){if(op==0)r[b]=31-(guestSteps%(32-(cp0[6]&31u)));return;}
        if(d==15){if(op==0)r[b]=0x00000b22u;return;}
        if(d==16){if(op==0)r[b]=s32(0x7006e460u|(cp0[16]&0x0fu));else cp0[16]=u32(r[b])&0x0fu;return;}
        u32* reg=d==12?&status:d==14?&epc:d==30?&errorEpc:nullptr;
        if(reg){if(op==0)r[b]=s32(*reg);else *reg=u32(r[b]);return;}
        switch(d){
        case 0:case 2:case 3:case 4:case 5:case 6:case 8:case 10:case 11:
        case 17:case 18:case 19:case 20:case 26:case 27:case 28:case 29:
            if(op==0)r[b]=s32(cp0[d]);
            else {cp0[d]=u32(r[b]);if(d==11)timerPending=false;}
            return;
        default:throw std::runtime_error("Unsupported COP0 register");
        }
    }
    // FR=0 pairs the low halves of the even/odd FGRs (VR4300 manual,
    // p. 557). FR=1 addresses each independent 64-bit FGR.
    u64 fp64(unsigned i)const{
        if(status&(1u<<26))return fpr[i];
        if(i&1u)throw std::runtime_error("Odd FPU double register in FR=0");
        return (u64(u32(fpr[i+1]))<<32)|u32(fpr[i]);
    }
    void setFp64(unsigned i,u64 value){
        if(status&(1u<<26)){fpr[i]=value;return;}
        if(i&1u)throw std::runtime_error("Odd FPU double register in FR=0");
        setFp32(i,u32(value));setFp32(i+1,u32(value>>32));
    }
    void setFp32(unsigned i,u32 value){fpr[i]=(fpr[i]&0xffffffff00000000ull)|value;}
    template<class T,class U>static T bitCopy(U value){static_assert(sizeof(T)==sizeof(U));T out;std::memcpy(&out,&value,sizeof out);return out;}
    template<class T>static bool normalFp(T v){return std::isfinite(v) && std::fpclassify(v)!=FP_SUBNORMAL;}
    template<class T> T checkedFp(T x){
        if(!normalFp(x))throw std::runtime_error("FPU exceptional value handling not implemented");
        return x;
    }
    template<class T> T fpArithmetic(T x,T y,unsigned fn){
        checkedFp(x);if(fn<4)checkedFp(y);
        if(fcsr&3u)throw std::runtime_error("FPU non-nearest rounding not implemented");
        switch(fn){case 0:return checkedFp(T(x+y));case 1:return checkedFp(T(x-y));
        case 2:return checkedFp(T(x*y));case 3:return checkedFp(T(x/y));case 4:return checkedFp(T(std::sqrt(x)));
        default:throw std::runtime_error("Unsupported FPU arithmetic");}
    }
    void cop1(u32 ins,unsigned op,unsigned b,unsigned d,u32 here){
        if((ins&0x7ffu)==0){
            switch(op){
            case 0:r[b]=s32(u32(fpr[d]));return;
            case 1:r[b]=fp64(d);return;
            case 2:if(d==0)r[b]=0x00000a00u;else if(d==31)r[b]=s32(fcsr);else throw std::runtime_error("Unsupported FPU control register");return;
            case 4:setFp32(d,u32(r[b]));return;
            case 5:setFp64(d,r[b]);return;
            case 6:if(d==31)fcsr=u32(r[b]);else throw std::runtime_error("Unsupported FPU control register");return;
            default:break;
            }
        }
        if(op==8 && b<4){
            const bool take=bool(fcsr&(1u<<23))==bool(b&1u);
            if(take)next=here+4+u32(s16(ins)*4);
            if(!take&&(b&2)){pc=next;next+=4;}else delaySlot=true;
            return;
        }
        const unsigned fd=(ins>>6)&31,fn=ins&63;
        if(op==16 || op==17){
            if(fn>=5 && fn<=7){
                if(op==16){u32 x=u32(fpr[d]);if(fn==5)x&=0x7fffffffu;else if(fn==7)x^=0x80000000u;setFp32(fd,x);}
                else {u64 x=fp64(d);if(fn==5)x&=0x7fffffffffffffffull;else if(fn==7)x^=0x8000000000000000ull;setFp64(fd,x);}return;
            }
            if(fn<=4){
                if(op==16)setFp32(fd,bitCopy<u32>(fpArithmetic(bitCopy<float>(u32(fpr[d])),bitCopy<float>(u32(fpr[b])),fn)));
                else setFp64(fd,bitCopy<u64>(fpArithmetic(bitCopy<double>(fp64(d)),bitCopy<double>(fp64(b)),fn)));
                return;
            }
            if(fn>=0x30){
                const double x=op==16?double(checkedFp(bitCopy<float>(u32(fpr[d])))):checkedFp(bitCopy<double>(fp64(d)));
                const double y=op==16?double(checkedFp(bitCopy<float>(u32(fpr[b])))):checkedFp(bitCopy<double>(fp64(b)));
                const bool condition=((fn&2)&&x==y)||((fn&4)&&x<y);
                fcsr=(fcsr&~(1u<<23))|(condition?(1u<<23):0);return;
            }
        }
        if((op==16 || op==17 || op==20 || op==21) && (fn==0x20 || fn==0x21 || fn==0x24 || fn==0x25 || (fn>=8&&fn<=15))){
            const long double x=op==16?static_cast<long double>(checkedFp(bitCopy<float>(u32(fpr[d])))):
                op==17?static_cast<long double>(checkedFp(bitCopy<double>(fp64(d)))):
                op==20?static_cast<long double>(signed32(u32(fpr[d]))):static_cast<long double>(signed64(fp64(d)));
            if(fn==0x20){
                if(fcsr&3u)throw std::runtime_error("FPU directed float conversion not implemented");
                setFp32(fd,bitCopy<u32>(checkedFp(float(x))));return;}
            if(fn==0x21){
                if(fcsr&3u)throw std::runtime_error("FPU directed double conversion not implemented");
                setFp64(fd,bitCopy<u64>(checkedFp(double(x))));return;}
            const unsigned rounding=(fn>=8&&fn<=15)?fn&3u:fcsr&3u;
            const long double result=rounding==1?std::trunc(x):rounding==2?std::ceil(x):rounding==3?std::floor(x):std::nearbyint(x);
            if(fn==0x24||(fn>=12&&fn<=15)){
                if(result < -0x1p31L || result>=0x1p31L)throw std::runtime_error("FPU invalid word conversion");
                setFp32(fd,u32(int64_t(result)));
            }else{
                if(result < -0x1p63L || result>=0x1p63L)throw std::runtime_error("FPU invalid long conversion");
                setFp64(fd,u64(int64_t(result)));
            }
            return;
        }
        throw std::runtime_error("Unsupported COP1 operation");
    }
    void write(u32 a,u32 v,unsigned n){
        if(a&(n-1))throw std::runtime_error("Unaligned CPU write");
        a=phys(a,true);
        if(n==4&&a==handoffAddress&&ddDrive.attached){
            if(v!=handoffMagic||bootStage!=fresh64::dd::Stage::Launcher||cartVisible||!launcherBytesMatch())
                throw std::runtime_error("Rejected Michael64 handoff request");
            handoffRequested=true;return;
        }
        if(n==4&&ddDrive.attached&&a>=fresh64::dd::Asic::Base&&a<fresh64::dd::Asic::End){ddDrive.write(a,v);return;}
        if(n==4&&a>=0x04700000u&&a<0x04700020u){ri[(a-0x04700000u)/4]=v;return;}
        if(a<ramSize && n<=ramSize-a){put(ram,a,v,n);return;}
        if(a>=fresh64::Sp::DmemBase && a<fresh64::Sp::DmemBase+8192){
            sp.writeMem(a-fresh64::Sp::DmemBase,v,n);return;
        }
        if(n==4 && a>=fresh64::Sp::RegBase && a<fresh64::Sp::RegBase+32){
            sp.writeReg((a-fresh64::Sp::RegBase)/4,v);return;
        }
        if(n==4 && a==fresh64::Sp::PcBase){sp.writePc(v);rsp.pcWritten();return;}
        if(n==4 && a>=viBase && (a-viBase)/4<vi.size()){
            const auto index=(a-viBase)/4;
            if(index==4){viInterrupt=false;return;}
            vi[index]=v;
            if(index==6||index==7){viRemainder=0;scheduleVi();}
            return;
        }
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
        throw std::runtime_error("Unmapped CPU write physical="+std::to_string(a));
    }
    void tlbException(const TlbFault& f,u32 here,bool inDelay){
        cp0[8]=f.address;
        cp0[4]=(cp0[4]&0xff800000u)|((f.address>>9)&0x007ffff0u);
        cp0[10]=(cp0[10]&0xffu)|(f.address&0xffffe000u);
        const bool nested=status&exl;
        if(!nested){epc=inDelay?here-4:here;cause=(cause&~0x80000000u)|(inDelay?0x80000000u:0u);}
        cause=(cause&~0x7cu)|((f.modified?1u:f.write?3u:2u)<<2);
        status|=exl;
        const u32 vector=(status&bev)?0xbfc00200u:0x80000000u;
        pc=vector+((f.miss&&!nested)?0u:0x180u);next=pc+4;delaySlot=false;
        r[0]=0;
    }
    void step(){
        const u32 here=pc;const bool inDelay=delaySlot;
        try{trackBoot();stepImpl();if(handoffRequested)completeHandoff();trackBoot();}catch(const TlbFault& f){tlbException(f,here,inDelay);}
    }
    void stepImpl(){
        clockSi();
        ++guestSteps;
        if(ddDrive.attached)ddDrive.tick();
        tickVi();
        if(!(guestSteps&1u) && countReg()==cp0[11])timerPending=true;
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
#ifdef __linux__
        // Hotplug, rumble refresh and GS presses still work between SI polls.
        if(linuxInput && (guestSteps&0x3fffu)==0)pollLinuxInput();
#endif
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
            case 3:r[d]=s32(sar32(u32(r[b]),shift));break;
            case 4:r[d]=s32(u32(r[b])<<(r[a]&31));break;
            case 6:r[d]=s32(u32(r[b])>>(r[a]&31));break;
            case 7:r[d]=s32(sar32(u32(r[b]),r[a]&31));break;
            case 8:next=u32(r[a]);delaySlot=true;break;
            case 9:next=u32(r[a]);r[d]=s32(here+8);delaySlot=true;break;
            case 0x0f:break; // SYNC: memory accesses complete in program order.
            case 0x10:r[d]=hi;break;case 0x11:hi=r[a];break;
            case 0x12:r[d]=lo;break;case 0x13:lo=r[a];break;
            case 0x14:r[d]=r[b]<<(r[a]&63);break;
            case 0x16:r[d]=r[b]>>(r[a]&63);break;
            case 0x17:r[d]=sar(r[b],r[a]&63);break;
            case 0x18:case 0x19:{
                const u64 product=(ins&63)==0x18?u64(signed32(u32(r[a]))*signed32(u32(r[b]))):u64(u32(r[a]))*u32(r[b]);
                hi=s32(u32(product>>32));lo=s32(u32(product));break;}
            case 0x1a:case 0x1b:{
                const bool sign=(ins&63)==0x1a;
                const u32 x=u32(r[a]),y=u32(r[b]);
                if(!y){hi=s32(x);lo=sign&&signed32(x)<0?1:~u64(0);}
                else if(sign){hi=s32(u32(signed32(x)%signed32(y)));lo=s32(u32(signed32(x)/signed32(y)));}
                else {hi=s32(x%y);lo=s32(x/y);}break;}
            case 0x1c:case 0x1d:{
                const auto product=(ins&63)==0x1c?__uint128_t(__int128_t(signed64(r[a]))*signed64(r[b])):__uint128_t(r[a])*r[b];
                hi=u64(product>>64);lo=u64(product);break;}
            case 0x1e:case 0x1f:{
                const bool sign=(ins&63)==0x1e;const u64 x=r[a],y=r[b];
                if(!y){hi=x;lo=sign&&negative(x)?1:~u64(0);}
                else if(sign && x==0x8000000000000000ull && y==~u64(0)){hi=0;lo=x;}
                else if(sign){hi=u64(signed64(x)%signed64(y));lo=u64(signed64(x)/signed64(y));}
                else {hi=x%y;lo=x/y;}break;}
            case 0x20:case 0x22:{
                const auto sum=(ins&63)==0x20?signed32(u32(r[a]))+signed32(u32(r[b])):signed32(u32(r[a]))-signed32(u32(r[b]));
                if(sum<INT32_MIN||sum>INT32_MAX)throw std::runtime_error("Integer overflow exception not implemented");
                r[d]=s32(u32(sum));break;}
            case 0x23:r[d]=s32(u32(r[a])-u32(r[b]));break;
            case 0x21:r[d]=s32(u32(r[a])+u32(r[b]));break;
            case 0x24:r[d]=r[a]&r[b];break;
            case 0x25:r[d]=r[a]|r[b];break;
            case 0x26:r[d]=r[a]^r[b];break;
            case 0x27:r[d]=~(r[a]|r[b]);break;
            case 0x2a:r[d]=signed64(r[a])<signed64(r[b]);break;
            case 0x2b:r[d]=r[a]<r[b];break;
            case 0x2d:r[d]=r[a]+r[b];break;
            case 0x2f:r[d]=r[a]-r[b];break;
            case 0x38:r[d]=r[b]<<shift;break;
            case 0x3a:r[d]=r[b]>>shift;break;
            case 0x3b:r[d]=sar(r[b],shift);break;
            case 0x3c:r[d]=r[b]<<(shift+32);break;
            case 0x3e:r[d]=r[b]>>(shift+32);break;
            case 0x3f:r[d]=sar(r[b],shift+32);break;
            default:throw std::runtime_error("Unsupported SPECIAL opcode");
            }break;
        case 1:{
            if(b!=0 && b!=1 && b!=2 && b!=3 && b!=16 && b!=17 && b!=18 && b!=19)
                throw std::runtime_error("Unsupported REGIMM opcode");
            const bool taken=negative(r[a])==((b&1)==0);
            if(b&16)r[31]=s32(here+8);
            if(taken)next=here+4+u32(s16(imm)*4);
            if(!taken && (b&2)){pc=next;next+=4;}else delaySlot=true;
            break;}
        case 2:case 3:
            if(op==3)r[31]=s32(here+8);
            next=((here+4)&0xf0000000u)|((ins&0x03ffffffu)<<2);delaySlot=true;break;
        case 4:case 5:
            delaySlot=true;
            if((r[a]==r[b])==(op==4))next=here+4+u32(s16(imm)*4);
            break;
        case 6:case 7:case 0x14:case 0x15:case 0x16:case 0x17:{
            bool taken=false;
            switch(op&7){case 4:taken=r[a]==r[b];break;case 5:taken=r[a]!=r[b];break;
                case 6:taken=signed64(r[a])<=0;break;case 7:taken=signed64(r[a])>0;break;}
            if(taken)next=here+4+u32(s16(imm)*4);
            if(!taken && op>=0x14){pc=next;next+=4;}else delaySlot=true;
            break;}
        case 8:{
            const u32 before=u32(r[a]);
            if(((before^addr)&(u32(s16(imm))^addr)&0x80000000u)!=0)
                throw std::runtime_error("ADDI overflow exception not implemented");
            r[b]=s32(addr);break;
        }
        case 9:r[b]=s32(addr);break;
        case 0xa:r[b]=signed64(r[a])<s16(imm);break;
        case 0xb:r[b]=r[a]<u64(int64_t(s16(imm)));break;
        case 0x19:r[b]=r[a]+u64(int64_t(s16(imm)));break;
        case 0xc:r[b]=r[a]&imm;break;
        case 0xd:r[b]=r[a]|imm;break;
        case 0xe:r[b]=r[a]^imm;break;
        case 0xf:r[b]=s32(imm<<16);break;
        case 0x10:cop0(ins,a,b,d);break;
        case 0x11:cop1(ins,a,b,d,here);break;
        case 0x20:{const auto v=read(addr,1);r[b]=u64(int64_t(v)-((v&128u)?256:0));break;}
        case 0x22:{const unsigned sh=(addr&3)*8;const u32 v=read(addr&~3u,4);r[b]=s32((v<<sh)|(u32(r[b])&((u32(1)<<sh)-1)));break;}
        case 0x24:r[b]=read(addr,1);break;
        case 0x26:{const unsigned sh=(3-(addr&3))*8;const u32 v=read(addr&~3u,4);r[b]=s32((v>>sh)|(sh?(u32(r[b])&(~u32(0)<<(32-sh))):0));break;}
        case 0x27:r[b]=read(addr,4);break;
        case 0x2f:break; // CACHE on coherent, uncached backing memory.
        case 0x31:setFp32(b,read(addr,4));break;
        case 0x35:case 0x37:{
            if(addr&7)throw std::runtime_error("Unaligned doubleword read");
            const auto value=(u64(read(addr,4))<<32)|read(addr+4,4);
            if(op==0x35)setFp64(b,value);else r[b]=value;break;}
        case 0x39:write(addr,u32(fpr[b]),4);break;
        case 0x3d:case 0x3f:{
            if(addr&7)throw std::runtime_error("Unaligned doubleword write");
            const auto value=op==0x3d?fp64(b):r[b];write(addr,u32(value>>32),4);write(addr+4,u32(value),4);break;}
        case 0x2a:{const unsigned n=addr&3;for(unsigned i=n;i<4;++i)write((addr&~3u)+i,u32(r[b])>>(24-(i-n)*8),1);break;}
        case 0x2e:{const unsigned n=addr&3;for(unsigned i=0;i<=n;++i)write((addr&~3u)+i,u32(r[b])>>((n-i)*8),1);break;}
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
        0x3f10013f,0x00100000, // image 320 wide, RGBA5551
        0x2f300000,0, // fill cycle, upper two command bits ignored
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
static void testStartupCpu(){
    Machine m;
    auto exec=[&](u32 opcode){m.pc=0x80000400;m.next=m.pc+4;m.delaySlot=false;put(m.ram,0x400,opcode,4);m.step();};
    auto special=[](unsigned a,unsigned b,unsigned d,unsigned fn){return (a<<21)|(b<<16)|(d<<11)|fn;};
    auto imm=[](unsigned op,unsigned a,unsigned b,unsigned i){return (op<<26)|(a<<21)|(b<<16)|(i&0xffff);};
    auto cop=[](unsigned op,unsigned rs,unsigned rt,unsigned rd,unsigned tail){return (op<<26)|(rs<<21)|(rt<<16)|(rd<<11)|tail;};
    m.r[1]=0x8000000000000000ull;m.r[2]=3;
    exec(special(1,2,0,0x1d));demand(m.hi==1 && m.lo==0x8000000000000000ull,"DMULTU product halves");
    m.r[2]=~u64(0);exec(special(1,2,0,0x1e));demand(m.hi==0&&m.lo==m.r[1],"DDIV signed overflow");
    m.r[1]=Machine::s32(0x80000000);exec(imm(0xb,1,3,0xffff));demand(m.r[3]==1,"SLTIU sign extended immediate");
    exec(imm(0x14,1,0,1));demand(m.pc==0x80000408&&!m.delaySlot,"untaken BEQL annul");
    m.r[1]=0x80000500; m.r[2]=0x12345678;put(m.ram,0x500,0xaabbccdd,4);
    exec(imm(0x22,1,2,1));demand(u32(m.r[2])==0xbbccdd78u,"LWL merge");
    exec(imm(0x26,1,2,2));demand(u32(m.r[2])==0xbbaabbccu,"LWR merge");
    m.r[2]=0x12345678;exec(imm(0x2a,1,2,1));demand(word(m.ram,0x500)==0xaa123456u,"SWL merge");
    exec(imm(0x2e,1,2,2));demand(word(m.ram,0x500)==0x34567856u,"SWR merge");
    m.r[2]=0x123456789abcdef0ull;exec(imm(0x3f,1,2,8));exec(imm(0x37,1,3,8));demand(m.r[3]==m.r[2],"LD/SD big endian");
    m.r[2]=0x123400;exec(cop(16,4,2,9,0));exec(cop(16,0,3,9,0));demand(m.r[3]>=m.r[2]&&m.r[3]<=m.r[2]+1,"CP0 Count transfer");
    m.r[2]=0x0000000fu;m.cp0[0]=0; m.cp0[5]=0;m.cp0[10]=0x00400000;m.cp0[2]=0x40|7;m.cp0[3]=0x80|7;
    exec(0x42000002u);demand(m.phys(0x00400123)==0x1123&&m.phys(0x00401123,true)==0x2123,"TLB even/odd mapping");
    m.cp0[10]=0x00400000;exec(0x42000008u);demand(m.cp0[0]==0,"TLB probe");
    m.r[1]=0x00800000;exec(imm(0x23,1,2,0));demand(m.pc==0x80000000 && m.epc==0x80000400 && ((m.cause>>2)&31)==2 && m.cp0[8]==0x00800000,"TLB refill exception");
    m.status=0x20000000;m.setFp64(2,0x0123456789abcdefull);demand(u32(m.fpr[2])==0x89abcdefu&&u32(m.fpr[3])==0x01234567u&&m.fp64(2)==0x0123456789abcdefull,"FR=0 pairing");
    m.setFp32(4,Machine::bitCopy<u32>(1.5f));m.setFp32(6,Machine::bitCopy<u32>(2.0f));
    exec(cop(17,16,6,4,(8u<<6)|0));demand(u32(m.fpr[8])==Machine::bitCopy<u32>(3.5f),"ADD.S");
    m.fcsr=1;exec(cop(17,16,0,8,(10u<<6)|0x24));demand(u32(m.fpr[10])==3,"CVT.W.S toward zero");
    demand(m.read(0xa5000508,4)==0x05080508u,"Unpopulated PI address echo");
    std::cout<<"PASS: retail startup CPU, integer merges, CP0, TLB refill, FP pairing and rounding\n";
    Machine beam;beam.pc=0x80000400;beam.next=beam.pc+4;
    put(beam.ram,0x400,0x1000ffffu,4);put(beam.ram,0x404,0,4);
    beam.write(0xa440000c,2,4);beam.write(0xa4400018,5,4);beam.write(0xa440001c,99,4);
    for(unsigned i=0;i<192;++i)beam.step();
    demand(beam.read(0xa4400010,4)==2 && (beam.pendingMi()&8),"VI scanline and MI interrupt");
    beam.write(0xa4400010,0,4);demand(!(beam.pendingMi()&8) && beam.read(0xa4400010,4)==2,"VI acknowledge must preserve beam");
    for(unsigned i=0;i<400;++i)beam.step();
    demand(beam.viFields==1 && beam.read(0xa4400010,4)==0,"VI nominal field wrap");
    std::cout<<"PASS: VI scanline advancement, interrupt position, acknowledgement and field rollover\n";
    Machine dp;put(dp.ram,0x600,0x39000000,4);put(dp.ram,0x604,0x427689ab,4);
    dp.dpcStart=0x600;dp.runRdp(0x608);demand(dp.rdpState[0x39]==0x427689abu,"RDP six-bit opcode and blend-color state");
    std::cout<<"PASS: RDP command alias and exact blend-color state\n";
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
    c[0x3b]='N';c[0x3e]='E';c[0x3f]=0;
    c[0x3c]='R';c[0x3d]='S';demand(cartridgeProfile(c).save==SaveHardware::Eeprom4Kbit,"Rogue Squadron save hardware");
    c[0x3c]='F';c[0x3d]='U';demand(cartridgeProfile(c).save==SaveHardware::Eeprom16Kbit,"Conker save hardware");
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
    fresh64::presentation::Latch output;
    if(!output.submit(rgb,320,240,true))throw std::runtime_error("Expected a complete 320x240 canvas");
    return *output.current();
}
static Bytes fileBytes(const char* path){
    std::ifstream in(path,std::ios::binary);if(!in)throw std::runtime_error(std::string("Cannot open ")+path);
    return Bytes((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
}
static int traceRom(const char* path,unsigned steps,const char* inputDirectory=nullptr,const char* iplPath=nullptr,const char* diskPath=nullptr,bool fixtureHandoff=false){
    std::ifstream in(path,std::ios::binary);
    if(!in)throw std::runtime_error("Cannot open cartridge image");
    Bytes rom((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
    Machine m;
#ifdef __linux__
    fresh64::linux_input::LinuxPads livePads(inputDirectory?inputDirectory:"/dev/input",true);
    if(inputDirectory){m.linuxInput=&livePads;m.pollLinuxInput();}
#else
    if(inputDirectory)throw std::runtime_error("RG DS evdev input requires Linux");
#endif
    if(iplPath){
        m.startDd(std::move(rom),fileBytes(iplPath),fileBytes(diskPath));
        if(fixtureHandoff)m.stageLauncherFixture();
        std::cerr<<(fixtureHandoff?"ISOLATED NDD launcher handoff fixture (IPL not executed)":"Guest 64DD IPL3 trace (functional PIF IPL2 handoff)")<<"; stage="<<fresh64::dd::stageName(m.bootStage)<<" PC=0x"<<std::hex<<m.pc<<std::dec<<'\n';
    }else{
        m.load(std::move(rom),true);
        std::cerr<<"Direct-entry diagnostic, not IPL boot; PC=0x"<<std::hex<<m.pc<<std::dec<<'\n';
    }
    struct Entry{u32 pc=0,opcode=0;bool delay=false,readable=false;};
    std::array<Entry,32> history{};
    auto lastStage=m.bootStage;
    for(unsigned i=0;i<steps;++i){
        auto& e=history[i%history.size()];
        e={m.pc,0,m.delaySlot,false};
        try{
            // Inspect only instruction-backed memory, including TLB-mapped
            // cartridge fetches; never perform a duplicate peripheral read.
            try {
                const auto p=m.phys(m.pc);
                if(p<=m.ram.size()-4){e.opcode=word(m.ram,p);e.readable=true;}
                else if(p>=fresh64::Sp::DmemBase&&p<fresh64::Sp::DmemBase+8192){e.opcode=m.sp.readMem(p-fresh64::Sp::DmemBase,4);e.readable=true;}
                else{std::array<Byte,4> b{};if(m.readRom(p,b.data(),4)){e.opcode=(u32(b[0])<<24)|(u32(b[1])<<16)|(u32(b[2])<<8)|b[3];e.readable=true;}}
            }catch(const std::runtime_error&){}
            m.step();
            if(m.bootStage!=lastStage){lastStage=m.bootStage;std::cerr<<"Boot stage at step "<<i+1<<": "<<fresh64::dd::stageName(lastStage)<<"; slot="<<(m.cartVisible?"inserted":"empty")<<" DD="<<(m.ddDrive.attached?"attached":"absent")<<'\n';}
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
                     <<" epc="<<m.epc<<" FCSR="<<m.fcsr<<" MI mask="<<m.miMask<<" pending="<<m.pendingMi()
                     <<" PI dram="<<m.pi.dram<<" cart="<<m.pi.bus
                     <<" SP pc="<<m.sp.readPc()<<" op="<<m.sp.readMem(4096+m.sp.readPc(),4)
                     <<" SP status="<<m.sp.readReg(4)<<" DP current="<<m.readDp(2)
                     <<" DP end="<<m.readDp(1)<<std::dec<<" stage="<<fresh64::dd::stageName(m.bootStage)<<'\n';
            return 2;
        }
    }
    std::cout<<"Diagnostic reached the requested step limit; no gameplay verified"
             <<"; PC=0x"<<std::hex<<m.pc<<" VI current="<<m.vi[4]<<" VI fields="<<m.viFields<<" status="<<m.status
             <<" cause="<<m.readCause()<<" DD status="<<m.ddDrive.status<<" DD cmd="<<m.ddDrive.command<<" DD LBA="<<m.ddDrive.lba<<" DD sector="<<m.ddDrive.index<<std::dec<<'\n';
    const auto count=std::min<unsigned>(steps,history.size());
    for(unsigned j=steps-count;j<steps;++j){
        const auto& row=history[j%history.size()];
        std::cout<<std::hex<<std::setfill('0')<<std::setw(8)<<row.pc<<"  ";
        if(row.readable)std::cout<<std::setw(8)<<row.opcode;else std::cout<<"????????";
        if(row.delay)std::cout<<"  delay";
        std::cout<<'\n';
    }
    return 0;
}
int main(int argc,char**argv){
    try{
        if(argc==6&&(std::string(argv[1])=="--trace-dd"||std::string(argv[1])=="--test-dd-handoff")){
            const auto limit=std::stoul(argv[5]);if(!limit||limit>100000000u)throw std::runtime_error("Invalid step limit");
            return traceRom(argv[4],unsigned(limit),nullptr,argv[2],argv[3],std::string(argv[1])=="--test-dd-handoff");
        }
        if((argc==4 && std::string(argv[1])=="--trace-rom") ||
           (argc==5 && std::string(argv[1])=="--trace-rgds")){
            const auto limit=std::stoul(argv[3]);
            if(!limit || limit>100000000u)throw std::runtime_error("Use a step limit from 1 to 100000000");
            return traceRom(argv[2],unsigned(limit),argc==5?argv[4]:nullptr);
        }
        bool useGles=argc>1 && std::string(argv[1])=="--gles";
        int output=useGles?2:1;
        if(argc>output+1)throw std::runtime_error("usage: fresh64 [--gles] [path-to-fixture.ppm]");
#ifndef FRESH64_GLES
        demand(!useGles,"This executable was built without OpenGL ES");
#endif
        testJoybus();
        testSerialInterrupt();
        testStartupCpu();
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

