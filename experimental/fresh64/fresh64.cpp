#include <algorithm>
#include <array>
#include <cstdint>
#include <cmath>
#include <cfenv>
#include <cstring>
#include <limits>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <iterator>
#include <stdexcept>
#include <string>
#include <sstream>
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
#include "rsp_split_timing.hpp"
#include "arm64_blocks.hpp"
#include <cstdlib>
#include <chrono>
#include "dd_asic.hpp"
#include "presentation_latch.hpp"
#include "rdp_reference.hpp"
#if defined(FRESH64_RGDS) && !defined(FRESH64_REFERENCE_RDP)
#define FRESH64_COMPUTE
#include "rdp_compute.hpp"
#endif
#include "cic_x105.hpp"
#include "gs_button.hpp"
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
    bool cartVisible=true,handoffRequested=false,cicX105=false;
    bool nativeDiskBoot=false,diskVideoReady=false;
    // Measured with the supported US IPL: its empty-drive poll precedes
    // the visible logo fade. Let the native presentation finish first.
    static constexpr unsigned DiskIntroVisibleFields=240;
    unsigned diskIntroFields=0;
    std::array<u32,8> ri{};
    u32 cartEntry=0;
    static constexpr u32 handoffAddress=0x05ff0000u,handoffMagic=0x4d363442u;
    Joybus joybus;
    GameStorage storage;
    fresh64::GsButton gsCodes;
    CartridgePi pi;
    fresh64::Sp sp;
    fresh64::RspCore rsp;
    CartridgeSram sram;
    fresh64::FlashRam flash;
    CartridgeProfile profile;
    mutable michael64::NativeAi ai;
    michael64::AiRegion audioRegion=michael64::AiRegion::Ntsc;
    mutable uint64_t aiLastStep=0,aiPhase=0;
    u64 aiNextBatch=~u64(0);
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
        for(unsigned i=0,n=linuxInput->takeFilterPresses(0);i<n;++i){
            using Filter=fresh64::rdp::Pipeline::Filter;
            switch(renderer.filter){
                case Filter::Guest:case Filter::ThreePoint:renderer.filter=Filter::Point;break;
                case Filter::Point:renderer.filter=Filter::Bilinear;break;
                case Filter::Bilinear:renderer.filter=Filter::ThreePoint;break;
            }
        }
        if(bootStage==fresh64::dd::Stage::CartridgeApplication)
            for(unsigned i=0;i<count;++i)
                gsCodes.press([this](u32 a,u32 v,unsigned width){write(0x80000000u|a,v,width);});
        for(unsigned i=0;i<count && gsButtonSink;++i)gsButtonSink(gsButtonContext);
    }
#endif
    u32 siAddress=0;
    static constexpr u32 miBase=0x04300000u, miSi=2, miPi=16;
    static constexpr u32 rcpIp=1u<<10, exl=2, erl=4, bev=1u<<22;
    // Bring-up scheduler ticks are CPU steps, not measured SI bus cycles.
    static constexpr unsigned siDmaTicks=64;
    unsigned siRemaining=0;
    u32 siLatchedAddress=0, miMask=0,miMode=0;
    bool siToPif=false, siInterrupt=false, siDmaError=false;
    bool delaySlot=false;
    u32 status=0, cause=0, epc=0, errorEpc=0;
    // R4300 control registers and TLB state. Cache operations do not change
    // memory in this coherent interpreter (no emulated cache is present).
    std::array<u32,32> cp0{};
    struct TlbEntry {u32 mask=0,hi=0,lo0=0,lo1=0; bool written=false;};
    std::array<TlbEntry,32> tlb{};
    // A direct-mapped cache of successful 4 KiB translations. Tags include
    // the ASID even for global pages. Never cache faults, data or opcodes.
    struct Translation {u32 tag=0,page=0;};
    mutable std::array<Translation,128> translations{};
    u64 quietThrough=0;
    bool quietRspActive=false;
    u64 quietBootOps=0,concurrentArmOps=0;
#ifdef FRESH64_COMPUTE
    // Conservative GPU ownership envelope for the current event-free CPU
    // window. No MMIO or RSP control write may occur inside this window.
    u32 quietGpuFirst=0,quietGpuLast=0;
    bool quietGpuValid=false;
#endif
#if defined(__linux__) && defined(__aarch64__) && !defined(FRESH64_REFERENCE_SCHEDULER)
    fresh64::arm64::Cache blocks;
    bool armBlocks=false,armChain=true;
#endif
    void setArmBlocks(bool on){
#if defined(__linux__) && defined(__aarch64__) && !defined(FRESH64_REFERENCE_SCHEDULER)
        armBlocks=on;
#else
        (void)on;
#endif
    }
    void setArmChain(bool on){
#if defined(__linux__) && defined(__aarch64__) && !defined(FRESH64_REFERENCE_SCHEDULER)
        armChain=on;
#else
        (void)on;
#endif
    }
    u64 linkedArmOps()const{
#if defined(__linux__) && defined(__aarch64__) && !defined(FRESH64_REFERENCE_SCHEDULER)
        return blocks.linkedOps;
#else
        return 0;
#endif
    }
    bool armBlocksEnabled()const{
#if defined(__linux__) && defined(__aarch64__) && !defined(FRESH64_REFERENCE_SCHEDULER)
        return armBlocks;
#else
        return false;
#endif
    }
    u64 recompiledOps()const{
#if defined(__linux__) && defined(__aarch64__) && !defined(FRESH64_REFERENCE_SCHEDULER)
        return blocks.ops;
#else
        return 0;
#endif
    }
    bool canScheduleQuietCpu()const{
        using Stage=fresh64::dd::Stage;
        if(bootStage==Stage::CartridgeApplication)return true;
        // With no media present, the front end is the only path to a new
        // boot stage. Start using quiet windows as soon as the IPL app
        // starts, even before its first empty-drive poll. Pending drive
        // commands, DMA and interrupts still bound every window.
        return bootStage==Stage::DiskIplApplication&&nativeDiskBoot&&
            ddDrive.attached&&!ddDrive.inserted;
    }
    unsigned runArmBlock(unsigned budget){
#if defined(__linux__) && defined(__aarch64__) && !defined(FRESH64_REFERENCE_SCHEDULER)
        if(!armBlocks||budget<fresh64::arm64::minOps||guestSteps>=quietThrough||
           quietThrough-guestSteps<fresh64::arm64::minOps||delaySlot||next!=pc+4||
           (pc&0xdf800003u)!=0x80000000u)return 0;
        // Existing scheduler guards all pending device/interrupt work.
        // Native blocks cannot affect it; stop before any MMIO/CPU event.
        const auto at=pc&(ramSize-1);
        auto window=unsigned(std::min<u64>({fresh64::arm64::maxWindow,budget,quietThrough-guestSteps}));
        if(quietRspActive){
            // No SP DMA or host-visible control access can occur inside
            // this prefix. RSP private-memory work commutes with the
            // native CPU block's guarded register/RDRAM work.
            const auto spOps=rsp.independentPrefix(sp,std::min(16u,(rspClockPhase+2*window)/3));
            window=std::min(window,(3*spOps+2-rspClockPhase)/2);
        }
        const bool chainStores=armChain&&bootStage==fresh64::dd::Stage::DiskIplApplication&&
            nativeDiskBoot&&!ddDrive.inserted;
        const auto count=static_cast<unsigned>(std::min<u64>({chainStores?fresh64::arm64::maxOps:fresh64::arm64::normalOps,
            window,(4096-(at&4095u))/4}));
        if(count<fresh64::arm64::minOps)return 0;
        const bool allowRam=!llBit; // existing reservation is handled by ordinary stores
        unsigned protectedStart=0,protectedBytes=0;
#ifdef FRESH64_COMPUTE
        // Wait for the original instruction-by-instruction path if any
        // candidate bytes alias a pending graphics write. Do not retire
        // graphics early just because translation scanned past the PC.
        if(compute&&(!quietGpuValid||(at<quietGpuLast&&quietGpuFirst<at+count*4))&&
           (compute->touches(at,count*4)||compute->nativeTouches(at,count*4)))return 0;
        // Every native load/store that could overlap graphics exits
        // before the guest instruction. Normal dispatch performs the
        // exact coherence check; unrelated RDRAM stays in native ARM.
        if(compute){
            const auto [first,last]=quietGpuValid?std::pair<u32,u32>{quietGpuFirst,quietGpuLast}:compute->cpuProtected();
            if(first<last){protectedStart=first;protectedBytes=last-first;}
        }
#endif
        const auto originalPc=pc;
        const auto result=blocks.run(pc,ram.data()+at,count,r.data(),ram.data(),allowRam,window,armChain,
                                     protectedStart,protectedBytes,chainStores);
        const auto n=result&255u;
        if(n){
            const unsigned phase=rspClockPhase+2*n;
            if(quietRspActive){
                concurrentArmOps+=n;
                for(unsigned i=0;i<phase/3;++i)
                    runRspInstruction(sp.instruction());
            }
            guestSteps+=n;rspClockPhase=phase%3;pc+=4*n;next=pc+4;
            if(result&0x10000u){
                pc=originalPc+4*((result>>8)&31u);next=pc+4;
            }else if(result&0x100u){
                const bool fused=result&0x400u;
                const auto index=fused?(result>>11):n-1;
                const auto afterBranch=originalPc+4*(index+1);
                const auto ins=word(ram,at+4*index);
                const auto target=(result&0x200u)?
                    ((ins>>26)==2||(ins>>26)==3?((afterBranch&0xf0000000u)|((ins&0x03ffffffu)<<2)):
                    afterBranch+u32(s16(ins)*4)):afterBranch+4;
                if((ins>>26)==3)r[31]=s32(afterBranch+4);
                delaySlot=!fused;
                if(fused){pc=target;next=pc+4;}
                else next=target;
            }
        }
        return n;
#else
        (void)budget;return 0;
#endif
    }
    u64 hi=0,lo=0;
    bool llBit=false; u32 llAddress=0; std::array<Byte,16> llBytes{};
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
        return t.written&&((v^t.hi)&~(t.mask|0x1fffu))==0 && ((t.lo0&t.lo1&1u)||((t.hi^cp0[10])&0xffu)==0);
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
        if(line>=(vi[6]&0x3ffu)+1){line=0;viField=(vi[0]&64u)?viField^1u:0u;++viFields;if(showingDiskIpl())presentDiskIpl();else presentExpanded();}
        vi[4]=line|viField;
        if(vi[4]==(vi[3]&0x3ffu))viInterrupt=true;
        scheduleVi();
    }
    std::array<u64,32> r{};
    u32 pc=0,next=0;
    static constexpr u32 dpcBase=0x04100000u;
    u32 dpcStart=0,dpcEnd=0,dpcFlags=0,colorBase=0,fill=0;
    u32 dpcStartRegister=0,rdpPacketAddress=0;
    bool dpcStartValid=false,dpcEndValid=false;
    unsigned rdpPacketCount=0,rdpPacketSize=0;
    std::array<u64,22> rdpPacket{};
    bool dpInterrupt=false;
    unsigned colorWidth=0, cycleMode=0;
    std::array<u64,64> rdpState{};
    fresh64::rdp::Pipeline renderer;
#ifdef FRESH64_COMPUTE
    fresh64::rdp::ComputeRdp* compute=nullptr;
    void retireRdp(){
        quietGpuValid=false;
        if(!compute)return;
        if(compute->pending())compute->flush(renderer,ram);
        compute->retireNative(renderer,ram);
    }
    void refreshQuietGpu(){
        if(!compute){quietGpuValid=false;return;}
        const auto [first,last]=compute->cpuProtected();
        quietGpuFirst=first;quietGpuLast=last;
        quietGpuValid=true;
    }
    // Cold path: a flush can promote a partial pending range to a whole
    // native surface, so refresh the envelope after *every* real hazard.
    [[gnu::noinline]] void syncRdpSlow(u32 at,unsigned bytes,bool writing){
        if(compute->touches(at,bytes))compute->flush(renderer,ram);
        compute->accessNative(renderer,ram,at,bytes,writing);
        if(quietGpuValid)refreshQuietGpu();
    }
    [[gnu::always_inline]] inline void syncRdp(u32 at,unsigned bytes,bool writing=false){
        if(!compute)return;
#ifndef FRESH64_REFERENCE_GPU_SYNC
        if(quietGpuValid&&guestSteps<=quietThrough&&
           (at>=quietGpuLast||u64(at)+bytes<=quietGpuFirst))return;
#endif
        syncRdpSlow(at,bytes,writing);
    }
#else
    void retireRdp(){}
    void syncRdp(u32,unsigned,bool=false){}
#endif
    fresh64::presentation::Latch lcdFrame;
    u64 nativeLcdFrames=0,cartridgeLcdFrames=0;
    bool lastFrameOnGpu=false,lastFrameCartridgeGpu=false;
    u64 displayGeneration()const{return lcdFrame.generation()+nativeLcdFrames+cartridgeLcdFrames;}
    // Cached shadow targets hold only genuinely rasterized pixels. The native
    // guest framebuffer is always written with its original clipping.
    std::array<fresh64::rdp::ExpandedSurface,3> expandedCache{};
    unsigned expandedCacheSlot=0;
    bool autoExpanded=true;
    u64 expandedFrames=0,rdpFrameSerial=0,lastPresentedSerial=0,heldClearFrames=0,heldBlackFrames=0;
    u32 lastPresentedBase=0;
    unsigned lastPresentedWidth=0,lastPresentedSize=0;
    static unsigned logicalSourceHeight(const fresh64::vi::Geometry& v,unsigned width){
        const bool high=v.interlaced;
        if(v.yVideo.end>v.fieldHalflines)return 0;
        // VI active scanlines describe a timing window, not the full
        // framebuffer allocation. An exact-width target retains 240/480 lines.
        // Interlaced titles can change to a shorter render surface without
        // changing stride. Use the programmed Y increment for that field.
        if(high&&v.y.step<2048&&v.y.step>1024)return v.y.span(v.activeFieldLines());
        if(width==(high?640u:320u))return high?480u:240u;
        // Wide progressive modes use VI's nominal 240-line raster scale,
        // rather than the active 237-line NTSC timing aperture. For example
        // 440x330 uses the same uniform 8/11 projection in both dimensions.
        if(!high&&width>320){
            const auto visibleWidth=v.x.span(v.xVideo.size());
            if(visibleWidth+1<width||visibleWidth>width+1)return 0;
            return ((v.fieldHalflines>550?288u:240u)*v.y.step+1023)/1024;
        }
        return high?v.activeFieldLines()*2:v.y.span(v.activeFieldLines());
    }
    void prepareExpanded(){
        const bool wasActive=renderer.expandedActive;renderer.expandedActive=false;
        // The empty-drive menu scans out the native guest framebuffer.
        // Do not also draw (and seal) a second, never displayed surface.
        // Leave legacy traces and all actual games on their existing path.
        if(!autoExpanded||(showingDiskIpl()&&!ddDrive.inserted))return;
        const auto v=nativeVideo();
        const auto& img=renderer.color;
        if(!v.visible()||img.width!=v.stride||img.format!=0||(renderer.zSet&&img.base==renderer.zBase)||v.bytesPerPixel()!=(img.size==2?2u:img.size==3?4u:0u))return;
        const bool high=v.interlaced;
        const unsigned height=logicalSourceHeight(v,img.width);
        if(!height||img.width>1024||height>1024||(high&&(img.width>640||height>480)))return;
        auto& e=renderer.expanded;
        if(e.matchesLayout(img,height,high)){renderer.expandedActive=true;return;}
        // Each cached expanded target now pins its own working GPU plane.
        // Retire pending commands before moving the surface, but do not
        // materialize any pixels merely because VI changed target.
#ifdef FRESH64_COMPUTE
        if(e.workingRead&&compute&&compute->pending()){renderer.expandedActive=wasActive;retireRdp();renderer.expandedActive=false;}
#else
        (void)wasActive;
#endif
        for(auto& cached:expandedCache)if(cached.matchesLayout(img,height,high)){
            std::swap(e,cached);renderer.expandedActive=true;return;
        }
        // Reusing the same memory for a different VI layout/format invalidates
        // the old surface. It is not an independent framebuffer. Keep only
        // the committed LCD image across the transition.
        for(auto& cached:expandedCache)if(cached.width&&cached.base==img.base)cached={};
        if(e.width&&e.base!=img.base){auto& slot=expandedCache[expandedCacheSlot++%expandedCache.size()];std::swap(e,slot);}
        e.begin(img.base,img.width,height,high,img.size);
        renderer.expandedActive=true;
    }
    void presentExpanded(){
        const auto v=nativeVideo();
#ifdef FRESH64_COMPUTE
        if(compute&&compute->needsFrame(v.origin))retireRdp();
#endif
        if(!autoExpanded||!v.visible())return;
        const unsigned size=v.bytesPerPixel()==2?2u:3u;
        const auto height=logicalSourceHeight(v,v.stride);
        if(!height)return;
        fresh64::rdp::ExpandedSurface* selected=nullptr;
        const auto consider=[&](fresh64::rdp::ExpandedSurface& e){
            // VI origin commonly starts one row into a framebuffer.
            // A complete snapshot must match the current mode AND format.
            const fresh64::rdp::Image i{0,size,v.stride,e.base};
            if(!e.readySerial||!e.hasReady()||
               !e.matchesLayout(i,height,v.interlaced)||
               (v.origin!=e.base&&v.origin!=e.base+v.stride*v.bytesPerPixel()))return;
            // Prefer an exact address over a possible one-row alias. For
            // equal-quality matches use the newest successfully sealed image.
            const bool exact=v.origin==e.base;
            if(!selected||(exact&&v.origin!=selected->base)||
               (exact==(v.origin==selected->base)&&e.readySerial>selected->readySerial))selected=&e;
        };
        consider(renderer.expanded);
        for(auto& cached:expandedCache)consider(cached);
        auto* e=selected;
        if(!e||(e->readySerial==lastPresentedSerial&&e->base==lastPresentedBase&&
                e->width==lastPresentedWidth&&e->sourceSize==lastPresentedSize))return;
        lastPresentedSerial=e->readySerial;lastPresentedBase=e->base;
        lastPresentedWidth=e->width;lastPresentedSize=e->sourceSize;
        // User's LCD contract holds the previous nonblack scene through every
        // fully black frame, including guest-authored fades. Diagnostic counters
        // preserve the distinction; this is not evidence of game progress.
        if(e->readyBlack){if(e->readyClearOnly)++heldClearFrames;else ++heldBlackFrames;return;}
#ifdef FRESH64_COMPUTE
        if(compute&&compute->presentCartridge(*e)){
            lastFrameOnGpu=true;lastFrameCartridgeGpu=true;++cartridgeLcdFrames;++expandedFrames;
            e->markPresented(e->readySerial);return;
        }
#endif
        e->ensureReady();
        if(lcdFrame.submit(e->readyRgb,e->width,e->height,true)){lastFrameOnGpu=false;++expandedFrames;e->markPresented(e->readySerial);}
    }
#ifdef FRESH64_GLES
    GlesRdp* gles=nullptr;
#endif
    std::array<unsigned,4> scissor{0,0,0,0};
    struct GuestException:std::runtime_error{
        unsigned code,coprocessor;u32 address;bool hasAddress;
        GuestException(unsigned c,unsigned cop=0,u32 a=0,bool valid=false):
            std::runtime_error("Guest CPU exception"),code(c),coprocessor(cop),address(a),hasAddress(valid){}
    };
    struct TlbFault:std::runtime_error{
        u32 address;bool write,miss,modified;
        TlbFault(u32 a,bool w,bool m,bool d):std::runtime_error("Guest TLB access fault"),address(a),write(w),miss(m),modified(d){}
    };
    u32 phys(u32 a,bool writing=false) const {
        if(a>=0x80000000u && a<0xc0000000u)return a&0x1fffffffu;
#ifndef FRESH64_REFERENCE_TLB
        const u32 tag=(a&0xfffff000u)|(cp0[10]&255u)|0x100u;
        auto& cached=translations[(a>>12)&(translations.size()-1)];
        if(cached.tag==tag&&(!writing||(cached.page&1)))
            return (cached.page&~4095u)|(a&4095u);
#endif
        return walkTlb(a,writing);
    }
    u32 walkTlb(u32 a,bool writing)const{
        for(const auto& t:tlb){
            if(!tlbMatch(t,a))continue;
            const u32 pageSize=((t.mask|0x1fffu)+1)/2;
            const u32 entry=(a&pageSize)?t.lo1:t.lo0;
            if(!(entry&2u))throw TlbFault(a,writing,false,false);
            if(writing && !(entry&4u))throw TlbFault(a,writing,false,true);
            const auto result=(((entry&0x3fffffc0u)<<6)&~(pageSize-1))|(a&(pageSize-1));
#ifndef FRESH64_REFERENCE_TLB
            translations[(a>>12)&(translations.size()-1)]={
                (a&0xfffff000u)|(cp0[10]&255u)|0x100u,(result&~4095u)|((entry>>2)&1)};
#endif
            return result;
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
        aiLastStep=guestSteps;aiPhase=0;aiNextBatch=~u64(0);
    }
    void load(Bytes c,bool directTrace=false){
        cart=normalize(std::move(c));
        cicX105=fresh64::dd::crc32(cart.data()+64,4032)==0x98bc2c86u;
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
            put(ram,0x318,u32(ram.size()),4);
        }
        // This bounded diagnostic deliberately does not pretend to emulate the
        // IPL/PIF boot chain or its register state.
    }
    // Functional PIF IPL2 handoff: the original source's 4 KiB header and
    // IPL3 are copied to SP DMEM and executed as guest instructions. The PIF
    // ROM and CIC serial authentication itself are NOT emulated yet.
    void enterIpl3(bool disk){
        retireRdp();
#ifdef FRESH64_COMPUTE
        if(compute)compute->finishCartridge(renderer,ram);
#endif
        const Bytes& src=disk?ddIpl.bytes:cart;
        if(src.size()<4096)throw std::runtime_error("Missing IPL3");
        const uint8_t seed=disk?0xde:fresh64::dd::cartSeed(fresh64::dd::crc32(src.data()+64,4032));
        std::fill(ram.begin(),ram.end(),0);r={};fpr={};cp0={};tlb={};translations={};quietThrough=0;quietRspActive=false;hi=lo=0;
        status=0x34000000u;cause=epc=errorEpc=fcsr=0;delaySlot=false;timerPending=false;llBit=false;llAddress=0;
        countOffset=0u-u32(guestSteps/2);cp0[16]=3;
        siAddress=siLatchedAddress=miMask=miMode=siRemaining=0;siInterrupt=siDmaError=siToPif=false;
        pi=CartridgePi{};sp=fresh64::Sp{};rsp=fresh64::RspCore{};
        joybus.pif={};joybus.clearChannels();ri={};
        // The functional memory controller has initialized all 8 MiB before
        // entering IPL3. This takes IPL3's documented initialized-RI path;
        // analog RDRAM device calibration is outside this HLE boundary.
        ri[3]=0x14;put(ram,0x318,ramSize,4);
        cicX105=!disk&&seed==0x91;
        // X105's initialized-RI bootstrap reads memory capacity from 0x3f0
        // before copying it to the standard osMemSize at 0x318. Verified by
        // tracing the supplied authentic IPL3's reads and writes.
        if(cicX105)put(ram,0x3f0,ramSize,4);
        vi={};viInterrupt=false;viField=0;viNextStep=~u64(0);viRemainder=0;
        dpcStart=dpcEnd=dpcFlags=colorBase=fill=dpcStartRegister=rdpPacketAddress=0;dpcStartValid=dpcEndValid=false;rdpPacketCount=rdpPacketSize=0;dpInterrupt=false;colorWidth=cycleMode=0;rdpState={};scissor={};{const auto filter=renderer.filter;renderer=fresh64::rdp::Pipeline{};renderer.filter=filter;}expandedCache={};expandedCacheSlot=0;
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
    void startDd(Bytes c,Bytes ipl,Bytes disk,bool waitForDisk=false){
        cart=normalize(std::move(c));cartEntry=word(cart,8);
        // Preflight the actual IPL3 family, not a per-title selection.
        (void)fresh64::dd::cartSeed(fresh64::dd::crc32(cart.data()+64,4032));
        ddIpl.load(std::move(ipl));fresh64::dd::Disk media;media.load(std::move(disk));
        ddDrive.attach(std::move(media),!waitForDisk);cartVisible=false;handoffRequested=false;
        nativeDiskBoot=waitForDisk;diskVideoReady=false;diskIntroFields=0;
        configureCartridge({});enterIpl3(true);
    }
    void startDdMenu(Bytes c,Bytes ipl){
        if(!c.empty()){
            cart=normalize(std::move(c));cartEntry=word(cart,8);
            (void)fresh64::dd::cartSeed(fresh64::dd::crc32(cart.data()+64,4032));
        }
        ddIpl.load(std::move(ipl));ddDrive.attach(fresh64::dd::Disk{},false);
        cartVisible=false;handoffRequested=false;
        nativeDiskBoot=true;diskVideoReady=false;diskIntroFields=0;
        configureCartridge({});enterIpl3(true);
#ifdef FRESH64_COMPUTE
        if(compute)compute->beginDdIntro();
#endif
    }
    bool canLaunchFromDdMenu()const{
        return nativeDiskBoot&&diskVideoReady&&!ddDrive.inserted&&
            bootStage==fresh64::dd::Stage::DiskIplApplication;
    }
    bool resetToSelectedCart(){
        if(!canLaunchFromDdMenu()||cart.empty())return false;
        ddDrive.reset();diskVideoReady=false;diskIntroFields=0;
        bootSelectedCart();
#ifdef FRESH64_COMPUTE
        if(compute)compute->endDdIntro();
#endif
        return true;
    }
    bool resetWithSelectedDisk(fresh64::dd::Disk disk){
        if(!canLaunchFromDdMenu()||disk.bytes.empty()||disk.launcher||!cart.empty())return false;
        ddDrive.attach(std::move(disk),true);diskVideoReady=false;diskIntroFields=0;
        enterIpl3(true);
#ifdef FRESH64_COMPUTE
        if(compute)compute->endDdIntro();
#endif
        return true;
    }
    bool diskBootBytesMatch()const{
        const auto& disk=ddDrive.media;
        if(!ddDrive.inserted||!disk.initialBlocks)return false;
        const size_t dst=disk.entry&0x1fffffffu,n=disk.bootBytes();
        return dst<=ram.size()&&n<=ram.size()-dst&&
            std::equal(disk.bootData(),disk.bootData()+n,ram.begin()+dst);
    }
    void trackBoot(){
        using Stage=fresh64::dd::Stage;
        if(bootStage==Stage::DiskIpl3&&pc==0x80260000u)bootStage=Stage::DiskIplApplication;
        if(bootStage==Stage::DiskIplApplication&&pc==ddDrive.media.entry&&diskBootBytesMatch())
            bootStage=ddDrive.media.launcher?Stage::Launcher:Stage::DiskApplication;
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
        bootSelectedCart();
    }
    void bootSelectedCart(){
        handoffRequested=false;cartVisible=true;
        gsCodes.clear();storage.setTitle(cart);configureCartridge(cartridgeProfile(cart));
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
        if(ddDrive.dmaWrite(address,in,n))return true;
        if(profile.save==SaveHardware::Flash128KiB && address>=flashBase &&
           address-flashBase<fresh64::FlashRam::Size)
            return flash.dmaWrite(address-flashBase,in,n);
        return sram.write(address,in,n);
    }
    void scheduleAudio(){
#ifndef FRESH64_REFERENCE_AI_POLL
        const auto ticks=ai.ticksUntilWord();
        if(!ticks){aiNextBatch=~u64(0);return;}
        // The reference services AI on 64-cycle boundaries (or explicit
        // MMIO). Skip only those scheduled polls that cannot fetch a word.
        const u64 hz=michael64::NativeAi::clockHz(audioRegion);
        const u64 offset=(ticks*93750000u-aiPhase+hz-1)/hz;
        aiNextBatch=(aiLastStep+offset+63u)&~u64(63);
#endif
    }
    u64 quietDeviceEnd()const{
#ifdef FRESH64_REFERENCE_AI_POLL
        return guestSteps|u64(63);
#else
        u64 end=aiNextBatch-1;
#ifdef __linux__
        if(linuxInput)end=std::min(end,guestSteps|u64(0x3fff));
#endif
        return end;
#endif
    }
    void syncAudio() {
        if(aiLastStep==guestSteps)return;
        const u64 elapsed=guestSteps-aiLastStep;
        const u64 hz=michael64::NativeAi::clockHz(audioRegion);
        // Long periods with no queued audio can defer service for hours.
        // Convert in two pieces only when a single multiplication may wrap.
        const u64 whole=elapsed>(~u64(0)>>26)?elapsed/93750000u:0;
        const u64 ticks=(elapsed-whole*93750000u)*hz+aiPhase;
        aiLastStep=guestSteps;aiPhase=ticks%93750000u;
        ai.advance(whole*hz+ticks/93750000u,[this](u32 addr){
            syncRdp(addr,4);return addr<=ram.size()-4?word(ram,addr):0u;
        },[this](michael64::AiPcmFrame frame){if(audioSink)audioSink(frame,audioContext);});
        scheduleAudio();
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
    bool showingDiskIpl()const{
        using Stage=fresh64::dd::Stage;
        return nativeDiskBoot&&(bootStage==Stage::DiskIpl3||
            bootStage==Stage::DiskIplApplication||bootStage==Stage::Launcher);
    }
    void presentDiskIpl(){
        // Keep the last real empty-drive frame visible through the restart.
        if(ddDrive.inserted)return;
        const auto v=nativeVideo();
        if(!v.containsPointField(ram.size()))return;
        // Only the native VI field reads RDRAM here. Do not stall a
        // completed list for an unrelated color/depth target.
        const auto last=v.sourceAddress(v.xVideo.size()-1,v.activeFieldLines()-1);
        const auto bytes=unsigned(last-v.origin+v.bytesPerPixel());
#ifdef FRESH64_COMPUTE
        if(diskVideoReady&&compute&&!compute->touches(v.origin,bytes)&&compute->presentNative(v)){
            ++nativeLcdFrames;lastFrameOnGpu=true;lastFrameCartridgeGpu=false;return;
        }
#endif
        syncRdp(v.origin,bytes);
        const auto f=scanoutNativeField();
        if(!f.width||!f.height)return;
        // Preserve the actual IPL scanout. The progressive field's lines are
        // doubled; the active window stays centered and is not filled in.
        constexpr unsigned w=640,h=480;
        const auto copyWidth=std::min(w,f.width),copyLines=std::min(h/2,f.height);
        const auto left=(w-copyWidth)/2, sourceLeft=(f.width-copyWidth)/2;
        const auto top=(h-2*copyLines)/2, sourceTop=(f.height-copyLines)/2;
        // Upload only one real field; the original vertical pixel
        // repetition is exact on the display. The line offset preserves
        // the original centering even when the margin is odd.
        Bytes frame(w*(h/2)*3);
        for(unsigned line=0;line<copyLines;++line){
            const auto* src=f.rgb.data()+3*((line+sourceTop)*f.width+sourceLeft);
            auto* dst=frame.data()+3*((line+top/2)*w+left);
            std::copy_n(src,3*copyWidth,dst);
        }
        const bool visible=std::any_of(frame.begin(),frame.end(),[](Byte b){return b!=0;});
        if(lcdFrame.submitField(std::move(frame),top&1u)){
            lastFrameOnGpu=false;
            if(bootStage==fresh64::dd::Stage::DiskIplApplication&&ddDrive.emptyObserved&&visible){
                if(diskIntroFields<DiskIntroVisibleFields)++diskIntroFields;
            }else if(!diskVideoReady)diskIntroFields=0;
            diskVideoReady=diskIntroFields==DiskIntroVisibleFields;
        }
    }
    u32 read(u32 a,unsigned n){
        if(a&(n-1))throw GuestException(4,0,a,true);
        a=phys(a);
        if(a<ramSize && n<=ramSize-a){
            syncRdp(a,n);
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
        quietThrough=0;
        return readPeripheral(a,n);
    }
    u32 readPeripheral(u32 a,unsigned n){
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
        if(n==4 && a==miBase)return miMode;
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
            if(end<dpcStart||end-startBank>4096)throw std::runtime_error("Wrapped XBUS RDP range not implemented");
        }
        if(end<dpcStart||(end|dpcStart)&7u||(!xbus&&end>ram.size()))throw std::runtime_error("Invalid RDP range");
        const auto readWord=[&](u32 p){return xbus?sp.readMem(p&0xfffu,4):word(ram,p);};
        while(dpcStart<end){
            if(!xbus)syncRdp(dpcStart,8);
            if(!rdpPacketCount){
                rdpPacketAddress=dpcStart;
                const unsigned opcode=(readWord(dpcStart)>>24)&63;
                rdpPacketSize=fresh64::rdp::commandWords(opcode);
            }
            // The command DMA and execution are separate: CURRENT advances
            // with every fetched 64-bit word, while incomplete packets remain
            // buffered across END updates and never execute prematurely.
            rdpPacket[rdpPacketCount++]=(u64(readWord(dpcStart))<<32)|readWord(dpcStart+4);
            dpcStart+=8;
            if(rdpPacketCount<rdpPacketSize)continue;
#ifdef FRESH64_COMPUTE
            if(compute&&compute->inFlight())retireRdp();
#endif
            const auto a=u32(rdpPacket[0]>>32),b=u32(rdpPacket[0]);
            const unsigned command=(a>>24)&63u;
            const auto payload=(u64(a&0xffffffu)<<32)|b;
            rdpState[command]=payload;
            bool consumed=false;
            if(command==0x3f){
                colorWidth=(a&1023u)+1;colorBase=b&0xffffffu;
                if(colorBase&7)throw std::runtime_error("Unaligned RDP color image");
            }
            if(command==0x2f)cycleMode=(a>>20)&3;
            if(command==0x2d)scissor={coord(a>>12),coord(a),coord(b>>12),coord(b)};
            if(command==0x37)fill=b;
            if((command>=8&&command<=15)||command==0x24||command==0x25||command==0x36)prepareExpanded();
#ifdef FRESH64_GLES
            // The established GPU fill path remains available for the exact
            // integral, unexpanded RGBA5551 case; other commands use reference.
            if(gles){
                if(command==0x36&&cycleMode==3&&renderer.color.format==0&&renderer.color.size==2&&
                   !(a&0x003003u)&&!(b&0x003003u)&&!(renderer.expandedActive&&renderer.expanded.matches(renderer.color))&&!renderer.scissorField){
                    const unsigned l=std::max(scissor[0],coord(b>>12)),t=std::max(scissor[1],coord(b));
                    const unsigned r=std::min({scissor[2],coord(a>>12)+1,colorWidth}),bottom=std::min(scissor[3],coord(a)+1);
                    if(r>l&&bottom>t&&colorWidth==320&&bottom<=240){
                        const auto first=size_t(colorBase)+2*(size_t(t)*colorWidth+l);
                        const auto last=size_t(colorBase)+2*(size_t(bottom-1)*colorWidth+r);
                        if(last<=ram.size()&&(xbus||last<=rdpPacketAddress||first>=end)){
                            gles->draw(colorBase,l,t,r,bottom,fill);++renderer.rectangles;consumed=true;
                        }
                    }
                }
                if(!consumed)gles->flush(ram);
            }
#endif
#ifdef FRESH64_COMPUTE
            // Queue only the final complete draw batch. An incoming command,
            // VI scanout, reset or memory hazard joins it before observing it.
            const bool native=command==0x29&&compute&&diskVideoReady&&showingDiskIpl()&&!ddDrive.inserted&&
                compute->finishNativeList(renderer,ram);
            const bool queued=!native&&command==0x29&&compute&&compute->queueFrame(renderer,ram,rdpFrameSerial+1);
            if(compute&&!consumed&&!queued&&!native)consumed=compute->submit(renderer,ram,command,rdpPacket.data());
#endif
            if(!consumed){
#ifdef FRESH64_COMPUTE
                if(compute&&((command>=8&&command<16)||command==0x24||command==0x25||command==0x36))
                    compute->softwareDraw(renderer,ram,command,rdpPacket.data());
#endif
                renderer.execute(ram,command,rdpPacket.data());
            }
            if(command==0x29){
                ++rdpFrameSerial;
#ifdef FRESH64_COMPUTE
                if(!queued)
#endif
                    renderer.expanded.seal(rdpFrameSerial);
                for(auto& cached:expandedCache)cached.seal(rdpFrameSerial);
                dpInterrupt=true;
            }
            rdpPacketCount=rdpPacketSize=0;
        }
#ifdef FRESH64_GLES
        if(gles)gles->flush(ram);
#endif
    }
    u32 readDp(unsigned reg) const {
        switch(reg){
        case 0:return dpcStartRegister;case 2:return dpcStart;
        case 1:return dpcEnd;
        case 3:return dpcFlags|0x80u|(dpcStartValid?0x400u:0)|(dpcEndValid?0x200u:0)|(rdpPacketCount?0x40u:0);
        default:return 0; // cycle-level counters remain unmodelled
        }
    }
    void drainDp(){
        if((dpcFlags&6)||!dpcEndValid)return;
        if(dpcStartValid){dpcStart=dpcStartRegister;dpcStartValid=false;}
        runRdp(dpcEnd);dpcEndValid=false;
    }
    void writeDp(unsigned reg,u32 v){
        switch(reg){
        case 0:dpcStartRegister=v&0x00fffff8u;dpcStartValid=true;break;
        case 1:dpcEnd=v&0x00fffff8u;dpcEndValid=true;drainDp();break;
        case 3:{
            for(unsigned i=0;i<3;++i){
                const unsigned bits=(v>>(2*i))&3;
                if(bits==1)dpcFlags&=~(1u<<i);
                if(bits==2)dpcFlags|=1u<<i;
            }
            if(dpcFlags&4){rdpPacketCount=rdpPacketSize=0;}
            drainDp();break;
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
        gsCodes.clear();
        const auto gsPath=storage.file("gs-button.txt");
        if(std::filesystem::exists(gsPath)){
            try{std::ifstream codes(gsPath);if(!codes)throw std::runtime_error("Cannot open GS codes");
                gsCodes.load(codes,ramSize);
            }catch(const std::exception& e){std::cerr<<"GS codes disabled: "<<e.what()<<'\n';}
        }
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
        syncRdp(siLatchedAddress,Joybus::Size,!siToPif);
        auto rdram=ram.begin()+siLatchedAddress;
        if(siToPif){
            std::copy_n(rdram,Joybus::Size,joybus.pif.begin());
            if(joybus.pif.back()==2u&&cicX105){
                joybus.clearChannels();
                fresh64::cic::challenge(joybus.pif);
            }else if(joybus.pif.back()&1u){
                joybus.setupChannels();
            }
        }else{
#ifdef __linux__
            pollLinuxInput();
#endif
            joybus.transfer();
#ifdef __linux__
            if(linuxInput)fresh64::linux_input::forwardRumble(joybus,*linuxInput);
#endif
            std::copy(joybus.pif.begin(),joybus.pif.end(),rdram);
        }
        siInterrupt=true;
    }
    u32 readCause() const {
        return cause|((pendingMi()&miMask)?rcpIp:0)|(ddDrive.irq()?0x800u:0)|(timerPending?0x8000u:0);
    }
    bool interruptDue() const {
        const u32 enabled=status&0xff00u;
        if(!enabled||(status&7u)!=1u)return false;
        return (cause&enabled)||((enabled&0x8000u)&&timerPending)||
            ((enabled&0x800u)&&ddDrive.irq())||
            ((enabled&rcpIp)&&miMask&&(pendingMi()&miMask));
    }
    void interruptEntry(){
        llBit=false;
        epc=delaySlot?pc-4:pc;
        cause=(cause&~0xb000007cu)|(delaySlot?0x80000000u:0u);
        status|=exl;
        pc=(status&bev)?0xbfc00380u:0x80000180u;
        next=pc+4;
        delaySlot=false;
    }
    void cop0(u32 ins,unsigned op,unsigned b,unsigned d){
        if(ins==0x42000018u){
            llBit=false;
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
                tlb[i]={cp0[5]&0x01ffe000u,cp0[10],cp0[2],cp0[3],true};
                translations={};return;}
            case 0x42000008u:{cp0[0]=0x80000000u;for(unsigned i=0;i<tlb.size();++i)if(tlbMatch(tlb[i],cp0[10])){cp0[0]=i;break;}return;}
            default:throw GuestException(10);
            }
        }
        if((ins&0x7ffu) || (op!=0 && op!=4))
            throw GuestException(10);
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
        default:throw GuestException(10);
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
    // VR4300 FCSR exception bits: 5 IEEE conditions in bits 12..16
    // (causes), 7..11 (enables), 2..6 (sticky flags). Unsupported
    // subnormal and legacy NaN processing raises the guest unimplemented
    // operation exception rather than terminating the host.
    void fpCause(unsigned flags,bool unimplemented=false){
        fcsr=(fcsr&~0x3f000u)|(flags<<12)|(unimplemented?1u<<17:0u);
        if(unimplemented||(flags&((fcsr>>7)&31)))throw GuestException(15);
        fcsr|=flags<<2;
    }
    static unsigned hostFpFlags(int flags){
        return ((flags&FE_INEXACT)?1u:0u)|((flags&FE_UNDERFLOW)?2u:0u)|
            ((flags&FE_OVERFLOW)?4u:0u)|((flags&FE_DIVBYZERO)?8u:0u)|((flags&FE_INVALID)?16u:0u);
    }
    struct FpScope{
        fenv_t saved{};
        explicit FpScope(unsigned rm){
            std::feholdexcept(&saved);
            constexpr int modes[]={FE_TONEAREST,FE_TOWARDZERO,FE_UPWARD,FE_DOWNWARD};
            std::fesetround(modes[rm&3]);
        }
        ~FpScope(){std::fesetenv(&saved);}
    };
    template<class T> T checkedFp(T x){
        if(std::fpclassify(x)==FP_SUBNORMAL||std::isnan(x))fpCause(0,true);
        return x;
    }
    template<class T> T underflowResult(T result,unsigned flags){
        // VR4300 FS flushes tiny *results* only when both underflow and
        // inexact traps are disabled. Subnormal inputs still use checkedFp.
        if(!(fcsr&(1u<<24))||(fcsr&0x180u))fpCause(flags,true);
        const bool negative=std::signbit(result);
        const bool outward=(fcsr&3)==(negative?3u:2u);
        fpCause(flags|3u);
        return std::copysign(outward?std::numeric_limits<T>::min():T(0),result);
    }
    template<class T> T fpArithmetic(T x,T y,unsigned fn){
        checkedFp(x);if(fn<4)checkedFp(y);
        FpScope scope(fcsr);volatile T left=x,right=y;volatile T result=0;
        switch(fn){case 0:result=left+right;break;case 1:result=left-right;break;case 2:result=left*right;break;
        case 3:result=left/right;break;case 4:result=std::sqrt(left);break;default:throw GuestException(10);}
        const auto flags=hostFpFlags(std::fetestexcept(FE_ALL_EXCEPT));
        if(std::fpclassify(T(result))==FP_SUBNORMAL||(flags&2))return underflowResult(T(result),flags);
        fpCause(flags);
        // MIPS legacy quiet NaN encoding, rather than the host's IEEE-2008 encoding.
        if(std::isnan(T(result))){
            if constexpr(sizeof(T)==4)return bitCopy<T>(u32(0x7fbfffffu));
            else return bitCopy<T>(u64(0x7ff7ffffffffffffull));
        }
        return result;
    }
    template<class T> T fpConvert(long double x){
        FpScope scope(fcsr);volatile long double source=x; volatile T result=static_cast<T>(source);
        const auto flags=hostFpFlags(std::fetestexcept(FE_ALL_EXCEPT));
        if(std::fpclassify(T(result))==FP_SUBNORMAL||(flags&2))return underflowResult(T(result),flags);
        fpCause(flags);return result;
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
                else setFp64(fd,bitCopy<u64>(fpArithmetic(bitCopy<double>(fp64(d)),fn<4?bitCopy<double>(fp64(b)):0.0,fn)));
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
                setFp32(fd,bitCopy<u32>(fpConvert<float>(x)));return;}
            if(fn==0x21){
                setFp64(fd,bitCopy<u64>(fpConvert<double>(x)));return;}
            const unsigned rounding=(fn>=8&&fn<=15)?fn&3u:fcsr&3u;
            FpScope scope(0);
            const long double result=rounding==1?std::trunc(x):rounding==2?std::ceil(x):rounding==3?std::floor(x):std::nearbyint(x);
            if(fn==0x24||(fn>=12&&fn<=15)){
                if(!std::isfinite(result)||result < -0x1p31L || result>=0x1p31L){fpCause(16);setFp32(fd,0x7fffffffu);}
                else {fpCause(result!=x?1:0);setFp32(fd,u32(int64_t(result)));}
            }else{
                if(!std::isfinite(result)||result < -0x1p63L || result>=0x1p63L){fpCause(16);setFp64(fd,0x7fffffffffffffffull);}
                else {fpCause(result!=x?1:0);setFp64(fd,u64(int64_t(result)));}
            }
            return;
        }
        throw GuestException(10);
    }
    void write(u32 a,u32 v,unsigned n){
        if(a&(n-1))throw GuestException(5,0,a,true);
        a=phys(a,true);
        if(llBit&&(a&~15u)==llAddress)llBit=false;
        if(a<ramSize&&n<=ramSize-a){
            syncRdp(a,n,true);
#if !defined(FRESH64_REFERENCE_READ) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
            if(n==4){v=__builtin_bswap32(v);std::memcpy(ram.data()+a,&v,4);return;}
            if(n==2){const auto h=__builtin_bswap16(uint16_t(v));std::memcpy(ram.data()+a,&h,2);return;}
            if(n==1){ram[a]=Byte(v);return;}
#endif
            put(ram,a,v,n);return;
        }
        quietThrough=0;
        writePeripheral(a,v,n);
    }
    void writePeripheral(u32 a,u32 v,unsigned n){
        if(n==4&&a==handoffAddress&&ddDrive.attached){
            if(v!=handoffMagic||bootStage!=fresh64::dd::Stage::Launcher||cartVisible||!diskBootBytesMatch())
                throw std::runtime_error("Rejected Michael64 handoff request");
            handoffRequested=true;return;
        }
        if(n==4&&ddDrive.attached&&a>=fresh64::dd::Asic::Base&&a<fresh64::dd::Asic::End){ddDrive.write(a,v);return;}
        if(n==4&&a>=0x04700000u&&a<0x04700020u){ri[(a-0x04700000u)/4]=v;return;}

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
#ifdef FRESH64_COMPUTE
            // FullSync captured the old mode. Scanout checks the new origin
            // against that snapshot before it can display any of its pixels.
            if(vi[index]!=v&&compute&&!compute->inFlight()&&compute->pending())compute->flush(renderer,ram);
#endif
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
            syncAudio();ai.write(a-michael64::NativeAi::base,v);scheduleAudio();return;
        }
        if(n==4 && profile.save==SaveHardware::Flash128KiB && a>=flashBase &&
           a-flashBase<fresh64::FlashRam::Size && flash.write32(a-flashBase,v))return;
        std::array<Byte,4> data{};
        for(unsigned i=0;i<n;++i)data[i]=Byte(v>>(8*(n-i-1)));
        if(sram.write(a,data.data(),n))return;
        if(n==4 && a==miBase){
            miMode=(miMode&~0x7fu)|(v&0x7fu);
            if(v&0x80u)miMode&=~0x80u;
            if(v&0x100u)miMode|=0x80u;
            if(v&0x200u)miMode&=~0x100u;
            if(v&0x400u)miMode|=0x100u;
            if(v&0x800u)dpInterrupt=false;
            if(v&0x1000u)miMode&=~0x200u;
            if(v&0x2000u)miMode|=0x200u;
            return;
        }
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
        llBit=false;
        cp0[8]=f.address;
        cp0[4]=(cp0[4]&0xff800000u)|((f.address>>9)&0x007ffff0u);
        cp0[10]=(cp0[10]&0xffu)|(f.address&0xffffe000u);
        const bool nested=status&exl;
        if(!nested){epc=inDelay?here-4:here;cause=(cause&~0x80000000u)|(inDelay?0x80000000u:0u);}
        cause=(cause&~0x3000007cu)|((f.modified?1u:f.write?3u:2u)<<2);
        status|=exl;
        const u32 vector=(status&bev)?0xbfc00200u:0x80000000u;
        pc=vector+((f.miss&&!nested)?0u:0x180u);next=pc+4;delaySlot=false;
        r[0]=0;
    }
    void cpuException(const GuestException& ex,u32 here,bool inDelay){
        llBit=false;
        if(ex.hasAddress)cp0[8]=ex.address;
        if(!(status&exl)){
            epc=inDelay?here-4:here;
            cause=(cause&~0x80000000u)|(inDelay?0x80000000u:0);
        }
        cause=(cause&~0x3000007cu)|(ex.code<<2)|((ex.coprocessor&3)<<28);
        status|=exl;pc=(status&bev)?0xbfc00380u:0x80000180u;next=pc+4;delaySlot=false;r[0]=0;
    }
    void step(){
#ifdef FRESH64_COMPUTE
        quietGpuValid=false;
#endif
        const u32 here=pc;const bool inDelay=delaySlot;
        try{trackBoot();stepImpl();if(handoffRequested)completeHandoff();trackBoot();}catch(const TlbFault& f){tlbException(f,here,inDelay);}catch(const GuestException& e){cpuException(e,here,inDelay);}
    }
    // After executing a branch to itself, the CPU alternates a NOP delay
    // slot and the same branch until interrupted. Consume bounded runs
    // and recheck both instructions each time (including TLB mappings).
    // Every event boundary still goes through step() in the original order.
    u64 idleSteps=0;
    bool profileRspBursts=false;
    RspSplitTiming rspTiming;
    void runRspInstruction(u32 op){
        const auto read=[this](unsigned i){return readDp(i);};
        const auto write=[this](unsigned i,u32 v){writeDp(i,v);};
        // A DPC write can synchronously run the renderer. Leave that
        // instruction in host/device time, not in the RSP estimate.
        if(!rspTiming.enabled||((op>>21)==0x204u&&((op>>11)&31u)>=8)||!rspTiming.select()){
            rsp.stepFetched(sp,op,read,write);return;
        }
        const auto start=RspSplitTiming::Clock::now();
        rsp.stepFetched(sp,op,read,write);
        rspTiming.sampledMs+=RspSplitTiming::elapsed(start);
        ++rspTiming.samples;
    }
    unsigned skipIdle(unsigned budget){
#ifdef FRESH64_REFERENCE_IDLE
        (void)budget;return 0;
#else
        if(!delaySlot||next+4!=pc||budget<2||sp.readReg(6)||
           siRemaining||pi.active()||ddDrive.commandTicks||ddDrive.sectorTicks||
           handoffRequested||viNextStep<=guestSteps||((pc&4095)<4)||(pc&3)||
           (!sp.halted()&&sp.singleStep()))return 0;
        using Stage=fresh64::dd::Stage;
        if(bootStage!=Stage::CartridgeApplication&&bootStage!=Stage::DiskIplApplication&&
           bootStage!=Stage::Off)return 0;
        if(interruptDue())return 0;
        u32 a;
        try{a=phys(next);}catch(const TlbFault&){return 0;}
        syncRdp(a,8);
        if(a>ramSize-8||word(ram,a+4)!=0)return 0;
        const u32 branch=word(ram,a);
        if(branch!=0x1000ffffu &&
           ((branch>>26)!=2 || ((pc&0xf0000000u)|((branch&0x03ffffffu)<<2))!=next))return 0;
        // Count increments on even ticks. Match zero distance only on the
        // next wrap. Keep the prior audio batch boundary until step() runs it.
        const u32 counts=cp0[11]-countReg();
        u64 span=std::min<u64>(budget,viNextStep-guestSteps-1);
        if(counts)span=std::min(span,u64(counts)*2-(guestSteps&1)-1);
        const auto safe=quietDeviceEnd();
        if(safe<guestSteps)return 0;
        span=std::min(span,safe-guestSteps);
        // During an RSP task, run the scalar/vector core at the same phase.
        // Stop *before* any MTC0 (DMA, status, DPC) or BREAK can change RAM
        // or raise an interrupt. Normal dispatch then handles that exact tick.
        unsigned delta=0;
        if(sp.halted()){
            delta=unsigned(span)&~1u;
            rspClockPhase=(rspClockPhase+2*delta)%3;
        }else{
            const auto profileStart=(profileRspBursts||rspTiming.enabled)?RspSplitTiming::Clock::now():RspSplitTiming::Clock::time_point{};
            const auto runRsp=[this]{
                const u32 op=sp.instruction();
                if((op>>21)==0x204u||(op&0xfc00003fu)==13)return false;
                rsp.stepFetched(sp,op,[this](unsigned i){return readDp(i);},
                            [this](unsigned i,u32 v){writeDp(i,v);});
                return true;
            };
            // At most two SP instructions per three elapsed CPU ticks.
            // Inside the span, DMA is idle and MTC0/BREAK never execute, so
            // there is no instruction here that can change the halt state.
            // Coalesce a no-work phase and the two instruction phases.
            unsigned phase=rspClockPhase;
            while(delta<span){
                if(phase==0){
                    ++delta;phase=2;
                    if(delta==span)break;
                }
                if(!runRsp())break;
                ++delta;--phase;
                if(phase&&delta<span){
                    if(!runRsp())break;
                    ++delta;--phase;
                }
            }
            rspClockPhase=phase;
            if(profileRspBursts||rspTiming.enabled)rspTiming.idleMs+=RspSplitTiming::elapsed(profileStart);
        }
        if(delta&1){pc=next;next+=4;delaySlot=false;}
        guestSteps+=delta;idleSteps+=delta;
        return delta;
#endif
    }
    void reserve(u32 addr){
        const u32 p=phys(addr);
        llAddress=p&~15u;
        llBit=llAddress<=ramSize-16;
        cp0[17]=p>>4;
        if(llBit)syncRdp(llAddress,16);
        if(llBit)std::copy_n(ram.begin()+llAddress,16,llBytes.begin());
    }
    bool conditionalStore(u32 addr,unsigned width,u64 value){
        if(addr&(width-1))throw GuestException(5,0,addr,true);
        const u32 p=phys(addr,true);
        if(llBit)syncRdp(llAddress,16);
        const bool ok=llBit&&(p&~15u)==llAddress&&p<=ramSize-width&&
            std::equal(llBytes.begin(),llBytes.end(),ram.begin()+llAddress);
        llBit=false;
        if(ok){if(width==8){write(addr,u32(value>>32),4);write(addr+4,u32(value),4);}else write(addr,u32(value),4);}
        return ok;
    }
    static bool trapCondition(unsigned fn,u64 a,u64 b){
        switch(fn){case 0x30:return signed64(a)>=signed64(b);case 0x31:return a>=b;
        case 0x32:return signed64(a)<signed64(b);case 0x33:return a<b;
        case 0x34:return a==b;case 0x36:return a!=b;default:return false;}
    }
    bool clockDevices(){
        if(siRemaining)clockSi();
        ++guestSteps;
        if(ddDrive.attached)ddDrive.tick();
        if(guestSteps>=viNextStep)tickVi();
        if(!(guestSteps&1u) && countReg()==cp0[11])timerPending=true;
        // Only advance devices with work pending. AI uses batches so empty
        // queues do not impose one oscillator update per interpreted opcode.
#ifdef FRESH64_COMPUTE
        if(compute&&(compute->pending()||compute->hasNativeOwner())){
            if(sp.readReg(6))syncRdp(sp.readReg(1),8,sp.dmaWritesRdram());
            if(pi.active()){
                if(compute->pending())retireRdp();
                pi.beforeTransfer([this](u32 addr,unsigned size,bool writes){syncRdp(addr,size,writes);});
            }
        }
#endif
        if(pi.active())pi.tick(ram.data(),ram.size(),
            [this](u32 a,Byte* out,size_t n){return dmaReadCart(a,out,n);},
            [this](u32 a,const Byte* in,size_t n){return dmaWriteCart(a,in,n);});
        sp.tick(ram.data(),ram.size());
        // RCP/RSP nominal clock is 2/3 of CPU clock. This interpreter's
        // step is one nominal CPU cycle, not a bus-contention timing model.
        rspClockPhase+=2;
        if(rspClockPhase>=3){
            rspClockPhase-=3;
            if(!sp.halted())runRspInstruction(sp.instruction());
        }
        #ifdef FRESH64_REFERENCE_AI_POLL
        if((guestSteps&63u)==0)syncAudio();
#else
        if(guestSteps>=aiNextBatch)syncAudio();
#endif
#ifdef __linux__
        // Hotplug, rumble refresh and GS presses still work between SI polls.
        if(linuxInput && (guestSteps&0x3fffu)==0)pollLinuxInput();
#endif
        if(interruptDue()){
            interruptEntry();
            return false;
        }
        return true;
    }
    void stepImpl(){if(clockDevices())executeCpu();}
    // Normal CPU instructions cannot change an IRQ source before the next
    // scheduled device event. MMIO and COP0 accesses invalidate the window.
    // Boot/slot transitions and the single-step diagnostic stay on step().
    void stepScheduled(){
#ifdef FRESH64_REFERENCE_SCHEDULER
        step();
#else
        if(guestSteps>=quietThrough&&!canScheduleQuietCpu()){step();return;}
        const u32 here=pc;const bool inDelay=delaySlot;
        try{
            bool quiet=guestSteps<quietThrough;
            u32 rspOp=0;
            // During empty-drive IPL animation the CPU and SP often work
            // simultaneously. Keep every SP issue at its original phase,
            // but avoid polling inactive devices on each CPU tick. SP
            // control writes and BREAK must go through the full event path.
            if(quiet&&quietRspActive&&rspClockPhase){
                rspOp=sp.instruction();
                if((rspOp>>21)==0x204u||(rspOp&0xfc00003fu)==13)quiet=false;
            }
            if(quiet){
                ++guestSteps;
                const bool issued=rspClockPhase!=0;
                rspClockPhase=issued?rspClockPhase-1:2;
                if(quietRspActive&&issued)
                    runRspInstruction(rspOp);
            }else{
                quietThrough=0;quietRspActive=false;
#ifdef FRESH64_COMPUTE
                quietGpuValid=false;
#endif
                if(!clockDevices())return;
                const bool introRsp=
#ifndef FRESH64_REFERENCE_DD_RSP
                    bootStage==fresh64::dd::Stage::DiskIplApplication&&nativeDiskBoot&&!ddDrive.inserted;
#else
                    false;
#endif
                if((sp.halted()||(introRsp&&!sp.singleStep()))&&!sp.readReg(6)&&!siRemaining&&!pi.active()&&
                   !ddDrive.commandTicks&&!ddDrive.sectorTicks&&viNextStep>guestSteps){
                    quietRspActive=!sp.halted();
                    // AI and input polling share a 64-tick boundary. Count
                    // increments on even ticks, including across 32-bit wrap.
                    const u32 counts=cp0[11]-countReg();
                    quietThrough=std::min(quietDeviceEnd(),viNextStep-1);
                    if(counts)quietThrough=std::min(quietThrough,guestSteps+u64(counts)*2-(guestSteps&1)-1);
#ifdef FRESH64_COMPUTE
#ifndef FRESH64_REFERENCE_GPU_SYNC
                    if(bootStage==fresh64::dd::Stage::DiskIplApplication&&nativeDiskBoot&&!ddDrive.inserted)
                        refreshQuietGpu();
#endif
#endif
                }
            }
            if(!(quiet&&nativeDiskBoot&&!ddDrive.inserted&&
                 bootStage==fresh64::dd::Stage::DiskIplApplication&&executeQuietBootFast()))
                executeCpu();
        }catch(const TlbFault& f){quietThrough=0;tlbException(f,here,inDelay);}
         catch(const GuestException& e){quietThrough=0;cpuException(e,here,inDelay);}
#endif
    }
    // Only use the portable fast loop for the authentic empty-drive IPL.
    // Every opcode is fetched from live RDRAM and every guest tick is
    // retired; unsupported instructions use the exact ordinary interpreter.
    bool quietBootRam(u32 at,unsigned n)const{
        if((at&0xdf800000u)!=0x80000000u||(at&(n-1)))return false;
#ifdef FRESH64_COMPUTE
        const auto a=at&(ramSize-1);
        if(compute&&(!quietGpuValid||!(a>=quietGpuLast||u64(a)+n<=quietGpuFirst)))return false;
#endif
        return true;
    }
    bool executeQuietBootFast(){
#if defined(FRESH64_REFERENCE_QUIET_RUN) || !defined(__BYTE_ORDER__) || __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
        return false;
#else
        const u32 here=pc;
        if(!quietBootRam(here,4))return false;
        u32 ins;
        std::memcpy(&ins,ram.data()+(here&(ramSize-1)),4);
        ins=__builtin_bswap32(ins);
        const unsigned op=ins>>26,a=(ins>>21)&31,b=(ins>>16)&31,d=(ins>>11)&31,sa=(ins>>6)&31;
        const u32 imm=ins&65535u;
        unsigned dest=b;
        u64 value=0;
        bool branch=false;
        u32 target=next+4;
        switch(op){
        case 0:
            dest=d;
            switch(ins&63){
            case 0:value=s32(u32(r[b])<<sa);break;
            case 2:value=s32(u32(r[b])>>sa);break;
            case 3:value=s32(sar32(u32(r[b]),sa));break;
            case 4:value=s32(u32(r[b])<<(r[a]&31));break;
            case 6:value=s32(u32(r[b])>>(r[a]&31));break;
            case 7:value=s32(sar32(u32(r[b]),r[a]&31));break;
            case 8:branch=true;target=u32(r[a]);dest=0;break;
            case 9:branch=true;target=u32(r[a]);value=s32(here+8);break;
            case 0x21:value=s32(u32(r[a])+u32(r[b]));break;
            case 0x23:value=s32(u32(r[a])-u32(r[b]));break;
            case 0x24:value=r[a]&r[b];break;
            case 0x25:value=r[a]|r[b];break;
            case 0x26:value=r[a]^r[b];break;
            case 0x27:value=~(r[a]|r[b]);break;
            case 0x2a:value=signed64(r[a])<signed64(r[b]);break;
            case 0x2b:value=r[a]<r[b];break;
            case 0x2d:value=r[a]+r[b];break;
            case 0x2f:value=r[a]-r[b];break;
            default:return false;
            }
            break;
        case 2:case 3:
            dest=op==3?31:0;value=s32(here+8);branch=true;
            target=((here+4)&0xf0000000u)|((ins&0x03ffffffu)<<2);break;
        case 4:case 5:case 6:case 7:{
            const bool taken=op==4?r[a]==r[b]:op==5?r[a]!=r[b]:op==6?signed64(r[a])<=0:signed64(r[a])>0;
            if(taken)target=here+4+u32(s16(imm)*4);
            branch=true;dest=0;break;
        }
        case 9:value=s32(u32(r[a])+u32(s16(imm)));break;
        case 0xa:value=signed64(r[a])<s16(imm);break;
        case 0xb:value=r[a]<u64(int64_t(s16(imm)));break;
        case 0xc:value=r[a]&imm;break;
        case 0xd:value=r[a]|imm;break;
        case 0xe:value=r[a]^imm;break;
        case 0xf:value=s32(imm<<16);break;
        case 0x19:value=r[a]+u64(int64_t(s16(imm)));break;
        case 0x20:case 0x21:case 0x23:case 0x24:case 0x25:case 0x27:
        case 0x28:case 0x29:case 0x2b:{
            const unsigned n=(op==0x23||op==0x27||op==0x2b)?4:(op==0x21||op==0x25||op==0x29)?2:1;
            const u32 addr=u32(r[a])+u32(s16(imm));
            if(!quietBootRam(addr,n))return false;
            const u32 phys=addr&(ramSize-1);auto* p=ram.data()+phys;
            if(op>=0x28){
                if(llBit&&(phys&~15u)==llAddress)llBit=false;
                if(n==4){const auto v=__builtin_bswap32(u32(r[b]));std::memcpy(p,&v,4);}
                else if(n==2){const auto v=__builtin_bswap16(uint16_t(r[b]));std::memcpy(p,&v,2);}
                else *p=Byte(r[b]);
                dest=0;
            }else{
                if(n==4){u32 v;std::memcpy(&v,p,4);value=__builtin_bswap32(v);if(op==0x23)value=s32(u32(value));}
                else if(n==2){uint16_t v;std::memcpy(&v,p,2);value=__builtin_bswap16(v);if(op==0x21)value=u64(int64_t(s16(u32(value))));}
                else {value=*p;if(op==0x20&&value>=128)value-=256;}
            }
            break;
        }
        default:return false;
        }
        pc=next;next=target;delaySlot=branch;
        if(dest)r[dest]=value;
        return true;
#endif
    }
    template<bool RspLive> unsigned runQuietBootSpan(u64 last){
        const auto start=guestSteps;
        unsigned phaseDebt=0;
        auto flushPhase=[&]{
            if constexpr(!RspLive){
                rspClockPhase=(rspClockPhase+2*phaseDebt)%3;
                phaseDebt=0;
            }
        };
        while(guestSteps<last&&guestSteps<quietThrough){
            // Leave known idle loops for the existing event-aware idle
            // runner, including precise RSP processing during CPU idle.
            if(delaySlot&&next+4==pc)break;
            u32 rspOp=0;
            bool issue=false;
            if constexpr(RspLive){
                issue=rspClockPhase!=0;
                if(issue){
                    rspOp=sp.instruction();
                    if((rspOp>>21)==0x204u||(rspOp&0xfc00003fu)==13)break;
                }
            }
            const u32 here=pc;const bool inDelay=delaySlot;
            ++guestSteps;
            if constexpr(RspLive)rspClockPhase=rspClockPhase?rspClockPhase-1:2;
            else ++phaseDebt;
            try{
                if constexpr(RspLive){
                    if(issue)runRspInstruction(rspOp);
                }
                if(!executeQuietBootFast()){flushPhase();executeCpu();}
            }catch(const TlbFault& f){flushPhase();quietThrough=0;tlbException(f,here,inDelay);}
             catch(const GuestException& e){flushPhase();quietThrough=0;cpuException(e,here,inDelay);}
        }
        flushPhase();
        return unsigned(guestSteps-start);
    }
    unsigned runQuietBoot(unsigned budget){
#if defined(FRESH64_REFERENCE_SCHEDULER) || defined(FRESH64_REFERENCE_QUIET_RUN)
        (void)budget;return 0;
#else
        if(budget<2||guestSteps>=quietThrough||
           bootStage!=fresh64::dd::Stage::DiskIplApplication||!nativeDiskBoot||ddDrive.inserted||
           (armBlocksEnabled()&&!quietRspActive))return 0;
        const auto last=std::min(guestSteps+std::min(budget,armBlocksEnabled()?16u:240u),quietThrough);
        const auto retired=quietRspActive?runQuietBootSpan<true>(last):runQuietBootSpan<false>(last);
        quietBootOps+=retired;
        return retired;
#endif
    }
    u32 fetchInstruction(u32 addr){
#if !defined(FRESH64_REFERENCE_READ) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        // Aligned cached/uncached aliases of the installed 8 MiB only.
        // Always reload the word so CPU stores and DMA remain visible.
        if((addr&0xdf800003u)==0x80000000u){
            syncRdp(addr&(ramSize-1),4);
            u32 op;std::memcpy(&op,ram.data()+(addr&(ramSize-1)),4);
            return __builtin_bswap32(op);
        }
#endif
        return read(addr,4);
    }
    void executeCpu(){
        const u32 here=pc, ins=fetchInstruction(here), op=ins>>26;
        const unsigned a=(ins>>21)&31,b=(ins>>16)&31,d=(ins>>11)&31,shift=(ins>>6)&31;
        const u32 imm=ins&65535u, addr=u32(r[a])+u32(s16(imm));
        // CU1 applies both to COP1 encodings and the four primary
        // FP load/store opcodes; trap before even attempting their memory accesses.
        if((op==0x11||op==0x31||op==0x35||op==0x39||op==0x3d)&&!(status&(1u<<29)))throw GuestException(11,1);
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
            case 0x0c:throw GuestException(8);
            case 0x0d:throw GuestException(9);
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
                if(sum<INT32_MIN||sum>INT32_MAX)throw GuestException(12);
                r[d]=s32(u32(sum));break;}
            case 0x23:r[d]=s32(u32(r[a])-u32(r[b]));break;
            case 0x21:r[d]=s32(u32(r[a])+u32(r[b]));break;
            case 0x24:r[d]=r[a]&r[b];break;
            case 0x25:r[d]=r[a]|r[b];break;
            case 0x26:r[d]=r[a]^r[b];break;
            case 0x27:r[d]=~(r[a]|r[b]);break;
            case 0x2a:r[d]=signed64(r[a])<signed64(r[b]);break;
            case 0x2b:r[d]=r[a]<r[b];break;
            case 0x2c:case 0x2e:{
                const __int128_t x=signed64(r[a]),y=signed64(r[b]);
                const auto result=(ins&63)==0x2c?x+y:x-y;
                if(result<INT64_MIN||result>INT64_MAX)throw GuestException(12);
                r[d]=u64(result);break;}
            case 0x2d:r[d]=r[a]+r[b];break;
            case 0x2f:r[d]=r[a]-r[b];break;
            case 0x30:case 0x31:case 0x32:case 0x33:case 0x34:case 0x36:
                if(trapCondition(ins&63,r[a],r[b]))throw GuestException(13);
                break;
            case 0x38:r[d]=r[b]<<shift;break;
            case 0x3a:r[d]=r[b]>>shift;break;
            case 0x3b:r[d]=sar(r[b],shift);break;
            case 0x3c:r[d]=r[b]<<(shift+32);break;
            case 0x3e:r[d]=r[b]>>(shift+32);break;
            case 0x3f:r[d]=sar(r[b],shift+32);break;
            default:throw GuestException(10);
            }break;
        case 1:{
            if(b==8||b==9||b==10||b==11||b==12||b==14){
                if(trapCondition(b+0x28,r[a],u64(int64_t(s16(imm)))))throw GuestException(13);
                break;
            }
            if(b!=0 && b!=1 && b!=2 && b!=3 && b!=16 && b!=17 && b!=18 && b!=19)
                throw GuestException(10);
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
                throw GuestException(12);
            r[b]=s32(addr);break;
        }
        case 9:r[b]=s32(addr);break;
        case 0xa:r[b]=signed64(r[a])<s16(imm);break;
        case 0xb:r[b]=r[a]<u64(int64_t(s16(imm)));break;
        case 0x18:{
            const auto sum=__int128_t(signed64(r[a]))+s16(imm);
            if(sum<INT64_MIN||sum>INT64_MAX)throw GuestException(12);
            r[b]=u64(sum);break;}
        case 0x19:r[b]=r[a]+u64(int64_t(s16(imm)));break;
        case 0x1a:case 0x1b:{
            const u32 aligned=addr&~7u;
            const u64 value=(u64(read(aligned,4))<<32)|read(aligned+4,4);
            const unsigned sh=(op==0x1a?addr&7u:7-(addr&7u))*8;
            if(op==0x1a)r[b]=(value<<sh)|(r[b]&((u64(1)<<sh)-1));
            else r[b]=(value>>sh)|(sh?r[b]&(~u64(0)<<(64-sh)):0);
            break;}
        case 0xc:r[b]=r[a]&imm;break;
        case 0xd:r[b]=r[a]|imm;break;
        case 0xe:r[b]=r[a]^imm;break;
        case 0xf:r[b]=s32(imm<<16);break;
        case 0x10:{
            // The IPL frequently reads CP0 Status and toggles interrupts
            // around queue operations. Reads cannot move a device deadline.
            // A Status write can keep an existing window only while it
            // leaves no enabled interrupt pending for the very next cycle.
            const bool keep=guestSteps<quietThrough&&showingDiskIpl()&&!ddDrive.inserted;
            if(!keep||(a!=0&&(a!=4||d!=12)))quietThrough=0;
            cop0(ins,a,b,d);
            if(keep&&a==4&&d==12&&interruptDue())quietThrough=0;
            break;}

        case 0x11:cop1(ins,a,b,d,here);break;
        case 0x12:throw GuestException(11,2);
        case 0x13:throw GuestException(11,3);
        case 0x20:{const auto v=read(addr,1);r[b]=u64(int64_t(v)-((v&128u)?256:0));break;}
        case 0x22:{const unsigned sh=(addr&3)*8;const u32 v=read(addr&~3u,4);r[b]=s32((v<<sh)|(u32(r[b])&((u32(1)<<sh)-1)));break;}
        case 0x24:r[b]=read(addr,1);break;
        case 0x26:{const unsigned sh=(3-(addr&3))*8;const u32 v=read(addr&~3u,4);r[b]=s32((v>>sh)|(sh?(u32(r[b])&(~u32(0)<<(32-sh))):0));break;}
        case 0x27:r[b]=read(addr,4);break;
        case 0x2c:{const unsigned n=addr&7;for(unsigned i=n;i<8;++i)write((addr&~7u)+i,u32(r[b]>>(56-(i-n)*8)),1);break;}
        case 0x2d:{const unsigned n=addr&7;for(unsigned i=0;i<=n;++i)write((addr&~7u)+i,u32(r[b]>>((n-i)*8)),1);break;}
        case 0x2f:break; // CACHE on coherent, uncached backing memory.
        case 0x30:r[b]=s32(read(addr,4));reserve(addr);break;
        case 0x34:{
            if(addr&7)throw GuestException(4,0,addr,true);
            r[b]=(u64(read(addr,4))<<32)|read(addr+4,4);reserve(addr);break;}
        case 0x38:r[b]=conditionalStore(addr,4,r[b]);break;
        case 0x3c:r[b]=conditionalStore(addr,8,r[b]);break;
        case 0x31:setFp32(b,read(addr,4));break;
        case 0x35:case 0x37:{
            if(addr&7)throw GuestException(4,0,addr,true);
            const auto value=(u64(read(addr,4))<<32)|read(addr+4,4);
            if(op==0x35)setFp64(b,value);else r[b]=value;break;}
        case 0x39:write(addr,u32(fpr[b]),4);break;
        case 0x3d:case 0x3f:{
            if(addr&7)throw GuestException(5,0,addr,true);
            const auto value=op==0x3d?fp64(b):r[b];write(addr,u32(value>>32),4);write(addr+4,u32(value),4);break;}
        case 0x2a:{const unsigned n=addr&3;for(unsigned i=n;i<4;++i)write((addr&~3u)+i,u32(r[b])>>(24-(i-n)*8),1);break;}
        case 0x2e:{const unsigned n=addr&3;for(unsigned i=0;i<=n;++i)write((addr&~3u)+i,u32(r[b])>>((n-i)*8),1);break;}
        case 0x21:r[b]=u64(int64_t(s16(read(addr,2))));break;
        case 0x23:r[b]=s32(read(addr,4));break;
        case 0x25:r[b]=read(addr,2);break;
        case 0x28:write(addr,u32(r[b]),1);break;
        case 0x29:write(addr,u32(r[b]),2);break;
        case 0x2b:write(addr,u32(r[b]),4);break;
        default:throw GuestException(10);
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
    malformed.exchange();
    demand(malformed.pif[1]==0xbf && malformed.pif.back()==0,"Joybus malformed packet did not report an in-band error");
    Joybus trailing;
    trailing.ports[0].connected=true;
    trailing.paks[0].type=Joybus::Accessory::ControllerPak;
    trailing.pif[0]=0xff;trailing.pif[1]=3;trailing.pif[2]=33;trailing.pif[3]=2;
    trailing.pif[4]=0;trailing.pif[5]=0x8b;trailing.pif[39]=0x21;trailing.pif[40]=0xfe;
    trailing.pif.back()=1;trailing.exchange();
    demand(trailing.pif[2]==33 && trailing.pif[38]==0 && trailing.pif[39]==0x21 && trailing.pif[40]==0xfe,
           "Controller Pak completed request followed by end marker");
    Joybus repeated;
    repeated.ports[0]={true,0,0,0};
    repeated.pif={1,4,1,0,0,0,0,0xfe};repeated.pif.back()=1;
    repeated.setupChannels();repeated.transfer();
    repeated.ports[0]={true,0x9000,-40,42};repeated.transfer();
    demand(repeated.pif[3]==0x90 && repeated.pif[5]==216 && repeated.pif[6]==42,
           "Repeat SI read did not refresh controller state");
    repeated.ports[0].connected=false;repeated.transfer();
    demand(repeated.pif[1]==0x84,"Repeat SI read did not report unplug");
    repeated.ports[0].connected=true;repeated.transfer();
    demand(repeated.pif[1]==4,"Repeat SI read did not report replug");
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
static void testCpuAtomicAndTraps(){
    Machine m;
    auto exec=[&](u32 op){m.pc=0x80000400;m.next=m.pc+4;m.delaySlot=false;m.status=0;put(m.ram,0x400,op,4);m.step();};
    auto imm=[](unsigned op,unsigned a,unsigned b,unsigned i){return (op<<26)|(a<<21)|(b<<16)|(i&0xffff);};
    auto sp=[](unsigned a,unsigned b,unsigned d,unsigned fn){return (a<<21)|(b<<16)|(d<<11)|fn;};
    m.r[1]=0x80000500u;put(m.ram,0x500,0x01234567,4);put(m.ram,0x504,0x89abcdef,4);
    m.r[2]=0x1122334455667788ull;exec(imm(0x1a,1,2,2));
    demand(m.r[2]==0x456789abcdef7788ull,"LDL64 merge");
    m.r[2]=0x1122334455667788ull;exec(imm(0x1b,1,2,2));
    demand(m.r[2]==0x1122334455012345ull,"LDR64 merge");
    m.r[2]=0x1122334455667788ull;exec(imm(0x2c,1,2,2));
    demand(word(m.ram,0x500)==0x01231122u&&word(m.ram,0x504)==0x33445566u,"SDL64 merge");
    exec(imm(0x2d,1,2,2));
    demand(word(m.ram,0x500)==0x66778822u,"SDR64 merge");
    exec(imm(0x30,1,2,0));demand(m.llBit&&m.r[2]==0x66778822u,"LL reserve");
    m.r[2]=0xabcdef12;exec(imm(0x38,1,2,0));
    demand(m.r[2]==1&&word(m.ram,0x500)==0xabcdef12u&&!m.llBit,"SC success");
    exec(imm(0x38,1,2,0));demand(m.r[2]==0&&word(m.ram,0x500)==0xabcdef12u,"SC without LL");
    exec(imm(0x34,1,2,0));m.write(0xa0000504,0x88776655,4);
    exec(imm(0x3c,1,2,0));demand(m.r[2]==0,"SCD fails after aliased store");
    exec(imm(0x34,1,2,0));m.r[2]=0x123456789abcdef0ull;exec(imm(0x3c,1,2,0));
    demand(m.r[2]==1&&word(m.ram,0x500)==0x12345678u&&word(m.ram,0x504)==0x9abcdef0u,"SCD success");
    m.r[1]=0x7fffffffffffffffull;m.r[2]=1;exec(sp(1,2,3,0x2c));
    demand(m.pc==0x80000180&&((m.cause>>2)&31)==12,"DADD overflow");
    exec(imm(0x18,1,3,1));demand(((m.cause>>2)&31)==12,"DADDI overflow");
    exec(sp(1,2,0,0x30));demand(((m.cause>>2)&31)==13,"TGE trap");
    exec(imm(1,2,12,1));demand(((m.cause>>2)&31)==13,"TEQI trap");
    exec(0x70000000u);demand(((m.cause>>2)&31)==10,"Reserved instruction exception");
    std::cout<<"PASS: 64-bit unaligned merges, atomic reservation, signed overflow and trap exceptions\n";
}
static void testFpRounding(){
    Machine m;
    const auto exec=[&](unsigned fn){m.pc=0x80000400;m.next=m.pc+4;m.status=0x20000000u;m.delaySlot=false;
        put(m.ram,0x400,(17u<<26)|(16u<<21)|(6u<<16)|(4u<<11)|(8u<<6)|fn,4);m.step();};
    m.setFp32(4,Machine::bitCopy<u32>(1.0f));m.setFp32(6,Machine::bitCopy<u32>(0x1p-24f));
    m.fcsr=2;exec(0);demand(u32(m.fpr[8])==0x3f800001u&&(m.fcsr&0x1004u)==0x1004u,"FPU directed rounding/inexact");
    m.fcsr=3;exec(0);demand(u32(m.fpr[8])==0x3f800000u,"FPU downward rounding");
    m.setFp32(6,0);m.fcsr=0;exec(3);demand(u32(m.fpr[8])==0x7f800000u&&(m.fcsr&0x8020u)==0x8020u,"FPU division by zero flag");
    m.fcsr=1u<<10;m.setFp32(8,0xfedcba98u);exec(3);
    demand(((m.cause>>2)&31)==15&&m.pc==0x80000180&&u32(m.fpr[8])==0xfedcba98u,"Enabled FPU exception preserves destination");
    m.fcsr=0;m.setFp32(4,1);exec(0);demand(((m.cause>>2)&31)==15&&(m.fcsr&(1u<<17)),"Subnormal guest exception");
    m.setFp32(6,0x3f000000); // 0.5
    for(unsigned sign:{0u,0x80000000u})for(unsigned rm=0;rm<4;++rm){
        m.setFp32(4,sign|0x00800000u);m.fcsr=(1u<<24)|rm;exec(2);
        const u32 want=sign|(rm==(sign?3u:2u)?0x00800000u:0u);
        demand(m.pc==0x80000404&&u32(m.fpr[8])==want&&(m.fcsr&0x3f07cu)==0x300cu,"FS rounded result");
    }
    m.fcsr=(1u<<24)|0x100u;exec(2);
    demand(m.pc==0x80000180&&(m.fcsr&(1u<<17)),"FS suppressed an enabled trap");
    m.fcsr=1u<<24;demand(m.fpConvert<float>(0x1p-130L)==0&&m.fpArithmetic(0x1p-1022,0.5,2)==0,"FS convert/double");
    std::cout<<"PASS: FPU directed rounding, exception flags, precise enabled traps and subnormal handling\n";
}
static void testGsButton(){
    Machine m;std::istringstream code("88000501 00AB\n89000502 CDEF # halfword\n893FFFFE 1234\n");
    m.gsCodes.load(code,m.ramSize);
    demand(m.gsCodes.size()==3&&word(m.ram,0x500)==0,"GS codes must not run automatically");
    m.gsCodes.press([&](u32 a,u32 v,unsigned n){m.write(0x80000000u|a,v,n);});
    demand(word(m.ram,0x500)==0x00abcdef&&word(m.ram,0x3ffffc)==0x00001234,"GS button byte and halfword write");
    std::istringstream invalid("89800000 1234\n");bool rejected=false;
    try{m.gsCodes.load(invalid,m.ramSize);}catch(const std::runtime_error&){rejected=true;}
    demand(rejected&&m.gsCodes.size()==3,"Invalid GS config cannot partially replace active codes");
    std::cout<<"PASS: opt-in GS button codes, byte order and bounded transactional parsing\n";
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
    start(0x403000,0x10001800,12);
    for(unsigned i=0;i<32;++i)demand(m.ram[0x403000+i]==Byte(i^0xaf),"Expansion Pak ROM DMA byte mismatch");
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
static void testDocumentedExceptions(){
    // Every COP1 form must trap when CU1 is clear, including memory ops.
    const u32 ops[]={0x44011000,0xc4210000,0xd4220000,0xe4210000,0xf4220000};
    for(auto op:ops){
        Machine m;m.pc=0x80000400;m.next=m.pc+4;m.status=0;m.r[1]=0xa0000001u;
        put(m.ram,0x400,op,4);m.step();
        demand(m.pc==0x80000180&&m.epc==0x80000400&&((m.readCause()>>2)&31)==11&&((m.readCause()>>28)&3)==1&&(m.status&2),"COP1 unusable priority");
    }
    Machine m;m.pc=0x80000400;m.next=m.pc+4;m.status=0;
    put(m.ram,0x400,0x10000002u,4);put(m.ram,0x404,0x44011000u,4);
    m.step();m.step();
    demand(m.epc==0x80000400&&(m.cause&0x80000000u)&&m.pc==0x80000180,"COP1 branch-delay exception EPC");
    m.write(0xa4300000,0x257fu,4);
    demand(m.read(0xa4300000,4)==0x3ff,"MI init/test/RDRAM mode set and length");
    m.dpInterrupt=true;m.write(0xa4300000,0x1a80,4);
    demand(m.read(0xa4300000,4)==0&&!m.dpInterrupt,"MI mode clear and DP acknowledge");
    // Demonstrate that compare writes clear the timer interrupt.
    m.timerPending=true;m.r[2]=100;m.cop0(0x40825800u,4,2,11);
    demand(!m.timerPending&&m.cp0[11]==100,"Compare write must clear timer IRQ");
    Machine timer;timer.pc=0x80000400;timer.next=timer.pc+4;timer.cp0[11]=1;
    timer.step();demand(!timer.timerPending,"Compare triggered before Count");
    timer.step();demand(timer.timerPending&&(timer.readCause()&0x8000),"Compare equality IP7");
    Machine div;div.pc=0x80000400;div.next=div.pc+4;div.r[1]=~u64(0);div.r[2]=2;
    put(div.ram,0x400,(1u<<21)|(2u<<16)|0x1bu,4);div.step();
    demand(div.lo==0x7fffffffu&&div.hi==1,"DIVU must use low 32-bit unsigned operands");
    Machine vi;vi.vi[0]=64;vi.vi[6]=5;vi.vi[7]=99;vi.viNextStep=0;vi.vi[4]=4;
    vi.tickVi();demand(vi.viField==1&&vi.vi[4]==1,"VI serrate odd field");
    vi.viNextStep=0;vi.vi[4]=5;vi.tickVi();demand(vi.viField==0&&vi.vi[4]==0,"VI serrate even field");
    std::cout<<"PASS: documented CU1 instruction and load/store exceptions, delay slot, MI mode and Compare IRQ\n";
}
static void testX105Challenge(){
    Machine m;m.cicX105=true;
    // Original all-zero challenge: independent expected response produced by
    // the mathematical nibble recurrence. No title-specific challenge data.
    constexpr Byte wanted[]={0xbf,0x9f,0x9f,0x9f,0x9f,0x9f,0x9f,0x9f,0x9f,0x9f,0x9f,0x9f,0x9f,0x9f,0x9f};
    m.siAddress=0x400000;
    m.ram[0x40002e]=m.ram[0x40002f]=0xff;m.ram[0x40003f]=2;
    m.siDma(true,Machine::pifRamBase);
    for(unsigned i=0;i<Machine::siDmaTicks;++i)m.clockSi();
    demand(m.joybus.pif[0x2e]==0&&m.joybus.pif[0x2f]==0&&m.joybus.pif[0x3f]==0,"X105 PIF challenge completion");
    demand(std::equal(std::begin(wanted),std::end(wanted),m.joybus.pif.begin()+0x30),"X105 nibble response");
    std::cout<<"PASS: X105 PIF challenge via SI DMA in Expansion Pak\n";
}
static void testPageTranslations(){
    Machine m;
    m.write(0x807ffffc,0x24030001,4);
    demand(m.fetchInstruction(0xa07ffffc)==0x24030001,"Uncached instruction alias");
    m.write(0xa07ffffc,0x24030002,4);
    demand(m.fetchInstruction(0x807ffffc)==0x24030002,"Stale opcode after store");
    bool misaligned=false;
    try{m.fetchInstruction(0x80000001);}catch(const Machine::GuestException& e){misaligned=e.code==4;}
    demand(misaligned,"Instruction fetch ignored alignment");
    constexpr u32 va=0x00400000;
    auto map=[&](u32 index,u32 asid,u32 even,u32 odd,u32 mask=0){
        m.cp0[0]=index;m.cp0[10]=va|asid;m.cp0[2]=even;m.cp0[3]=odd;m.cp0[5]=mask;
        m.cop0(0x42000002,16,0,0);
    };
    map(0,1,0x42,0x86);
    m.read(va,4);
    bool modified=false;
    try{m.write(va,7,4);}catch(const Machine::TlbFault& f){modified=f.modified&&f.write&&f.address==va;}
    demand(modified,"Cached read permitted write to a clean page");
    map(1,2,0xc6,0x106);
    demand(m.phys(va+8)==0x3008,"ASID 2 translation");
    m.cp0[10]=va|1;
    demand(m.phys(va+8)==0x1008,"ASID change reused a foreign mapping");
    map(0,1,0x146,0x186);
    demand(m.phys(va+8,true)==0x5008,"TLBWI retained the old physical page");
    m.write(va+8,0x04050607,4);m.write(va+9,0x80,1);m.write(va+10,0x1234,2);
    demand(m.read(va+8,4)==0x04801234,"Cached mixed-width store order");
    m.cp0[6]=31;m.cp0[10]=0x00800002;m.cp0[2]=0x206;m.cp0[3]=0x246;
    m.cop0(0x42000006,16,0,0);
    demand(m.phys(0x00800008)==0x8008,"TLBWR initial translation");
    m.cp0[2]=0x286;m.cop0(0x42000006,16,0,0);
    demand(m.phys(0x00800008)==0xa008,"TLBWR retained the old physical page");
    map(0,1,0x407,0x807,0x6000);m.cp0[10]=va|94;
    for(unsigned k=0;k<8;++k){
        const auto a=va+4096*k+28;
        const auto expect=(k<4?0x10000:0x20000)+(k&3)*4096+28;
        demand(m.phys(a)==expect&&m.phys(a,true)==expect,"Large global TLB mapping");
    }
    std::cout<<"PASS: ASIDs, dirty permissions, global superpages and indexed/random remapping\n";
}
static void testDdBootInterruptWindow(){
    Machine ref,fast;
    for(auto* m:{&ref,&fast}){
        m->nativeDiskBoot=true;m->ddDrive.attached=true;
        m->bootStage=fresh64::dd::Stage::DiskIplApplication;
        m->pc=0x80000400;m->next=m->pc+4;
        m->status=0;m->cause=0x100;m->r[1]=0x101;m->cp0[11]=100;
        // MFC0 Status keeps the scheduled window. MTC0 Status then unmasks
        // a pending software interrupt, which must be taken before ADDIU.
        put(m->ram,0x400,0x40026000,4);
        put(m->ram,0x404,0x40816000,4);
        put(m->ram,0x408,0x24030001,4);
    }
    for(unsigned i=0;i<3;++i){ref.step();fast.stepScheduled();}
    demand(fast.epc==0x80000408u&&ref.epc==fast.epc&&ref.pc==fast.pc&&
           ref.r==fast.r&&fast.r[3]==0&&ref.readCause()==fast.readCause(),
           "64DD IPL quiet window skipped an unmasked interrupt");
}
static void testScheduledCpu(bool emptyDd=false){
    Machine ref,fast;
    for(auto* m:{&ref,&fast}){
        m->bootStage=emptyDd?fresh64::dd::Stage::DiskIplApplication:fresh64::dd::Stage::CartridgeApplication;
        m->nativeDiskBoot=emptyDd;
        m->ddDrive.attached=emptyDd;
        m->ddDrive.emptyObserved=false; // Also exercise the pre-poll boot scheduler.
        m->pc=0x80000400;m->next=m->pc+4;
        m->status=0x8001;m->cp0[11]=500;m->r[1]=0xa4800000;
        m->r[2]=Machine::pifRamBase;m->r[3]=97;m->r[4]=0xa4040000;m->r[5]=1;
        m->sp.writeMem(4096+12,13,4);
        m->vi[6]=13;m->vi[7]=5;m->viNextStep=15;
        // Begin a transfer inside a quiet window, start SP via MMIO and
        // reschedule Compare. Check all events against the ordinary step.
        const u32 program[]={0x24060123,0xac220010,0x24c60001,0xac850010,0x40835800,0x24c60001};
        for(unsigned i=0;i<sizeof program/4;++i)put(m->ram,0x400+i*4,program[i],4);
    }
    for(unsigned i=0;i<250;++i){
        ref.step();fast.stepScheduled();
        demand(fast.guestSteps==ref.guestSteps&&fast.pc==ref.pc&&fast.next==ref.next&&fast.r==ref.r&&
            fast.siRemaining==ref.siRemaining&&fast.readCause()==ref.readCause()&&
            fast.sp.readPc()==ref.sp.readPc()&&fast.rsp.instructions==ref.rsp.instructions&&
            fast.rspClockPhase==ref.rspClockPhase&&fast.vi==ref.vi&&fast.viFields==ref.viFields&&
            fast.aiLastStep==ref.aiLastStep&&fast.aiPhase==ref.aiPhase&&fast.epc==ref.epc,
            "Scheduled CPU differs from single-step dispatch");
    }
    demand(fast.timerPending&&fast.rsp.instructions==4&&fast.siInterrupt,"Scheduled events missing");
    std::cout<<"PASS: "<<(emptyDd?"empty-drive 64DD":"cartridge")
             <<" scheduler equivalence during DMA, SP, VI and Compare\n";
}
static void testDdConcurrentRsp(bool batched=false){
    Machine ref,fast;
    for(auto* m:{&ref,&fast}){
        m->nativeDiskBoot=true;m->ddDrive.attached=true;
        m->bootStage=fresh64::dd::Stage::DiskIplApplication;
        m->pc=0x80000400;m->next=m->pc+4;
        m->viNextStep=57;m->status=0;m->cp0[11]=93;
        // Independent non-idle CPU and SP streams. A control write then
        // starts DMA, followed by BREAK; both must use the ordinary tick.
        for(unsigned i=0;i<256;++i)put(m->ram,0x400+i*4,0x24840001,4);
        for(unsigned i=0;i<60;++i)m->sp.writeMem(4096+i*4,0x24210001,4);
        m->sp.writeMem(4096+60*4,0x40801000,4); // MTC0 SP_RD_LEN
        m->sp.writeMem(4096+63*4,13,4);
        m->sp.writeReg(0,0);m->sp.writeReg(1,0x3000);
        for(unsigned i=0;i<8;++i)m->ram[0x3000+i]=Byte(12+i);
        m->sp.writeReg(4,1);
    }
    while(fast.guestSteps<200){
        const auto n=batched?fast.runQuietBoot(unsigned(200-fast.guestSteps)):0;
        if(!n)fast.stepScheduled();
        for(unsigned i=0;i<std::max(1u,n);++i)ref.step();
        demand(fast.guestSteps==ref.guestSteps&&fast.r==ref.r&&fast.pc==ref.pc&&
            fast.rspClockPhase==ref.rspClockPhase&&fast.rsp.instructions==ref.rsp.instructions&&
            fast.sp.readPc()==ref.sp.readPc()&&fast.sp.readReg(4)==ref.sp.readReg(4)&&
            fast.sp.readReg(6)==ref.sp.readReg(6)&&fast.sp.dmem==ref.sp.dmem&&
            fast.readCause()==ref.readCause(),"64DD concurrent CPU/RSP schedule diverged");
    }
    demand(fast.rsp.instructions==64&&fast.sp.dmem[0]==12&&fast.sp.halted(),
        "64DD concurrent SP events did not execute");
    std::cout<<"PASS: 64DD concurrent CPU/RSP "<<(batched?"batch":"single-step")<<" preserves DMA, phase and BREAK\n";
}
static void testRspSplitObserver(){
    Machine off,on;
    on.rspTiming.enable();
    for(auto* m:{&off,&on})m->sp.writeReg(4,1);
    constexpr unsigned count=RspSplitTiming::stride*32;
    for(unsigned i=0;i<count;++i){
        // The DPC start write is executed but must never be sampled.
        for(auto* m:{&off,&on}){
            m->runRspInstruction(0x24210001u); // ADDIU r1,r1,1
            m->runRspInstruction(0x40814000u); // MTC0 r1,DPC_START
        }
    }
    demand(off.rsp.instructions==on.rsp.instructions&&off.rsp.reg(1)==on.rsp.reg(1)&&
        off.sp.readPc()==on.sp.readPc()&&off.readDp(0)==on.readDp(0),
        "RSP observer changed machine state");
    demand(on.rspTiming.eligible==count&&on.rspTiming.samples==32&&
        on.rspTiming.estimateAvailable()&&off.rspTiming.samples==0,
        "RSP sample count or DPC exclusion was incorrect");
    on.rspTiming.resetInterval();
    demand(on.rspTiming.enabled&&on.rspTiming.eligible==0&&on.rspTiming.samples==0,
        "RSP observer did not reset its counters");
    std::cout<<"PASS: RSP split observer excludes DPC writes and preserves exact execution\n";
}
static void testDdRspSingleStep(){
    Machine ref,fast;
    for(auto* m:{&ref,&fast}){
        m->nativeDiskBoot=true;m->ddDrive.attached=true;
        m->bootStage=fresh64::dd::Stage::DiskIplApplication;
        m->pc=0x80000400;m->next=m->pc+4;m->viNextStep=500;
        m->sp.writeMem(4096,0x24210001,4);
        m->sp.writeMem(4100,0x24210001,4);
        m->sp.writeReg(4,0x41); // clear halt, set single-step
        put(m->ram,0x400,0x1000ffff,4);put(m->ram,0x404,0,4);
    }
    while(fast.guestSteps<200){
        auto n=fast.skipIdle(unsigned(200-fast.guestSteps));
        if(!n)n=fast.runQuietBoot(unsigned(200-fast.guestSteps));
        if(!n){fast.stepScheduled();n=1;}
        for(unsigned i=0;i<n;++i)ref.step();
        demand(ref.rsp.instructions==fast.rsp.instructions&&ref.sp.readPc()==fast.sp.readPc()&&
            ref.rspClockPhase==fast.rspClockPhase&&ref.pc==fast.pc&&ref.next==fast.next&&
            ref.sp.readReg(4)==fast.sp.readReg(4),"RSP single-step violated by boot scheduling");
    }
    demand(fast.rsp.instructions==1&&fast.sp.halted(),"Single-step SP should retire exactly one instruction");
    std::cout<<"PASS: 64DD idle and batch dispatch honor RSP single-step halt\n";
}
static void testDdFastOpcodes(){
#if !defined(FRESH64_REFERENCE_QUIET_RUN) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    Machine ref,fast;
    constexpr u32 pc=0x80000400,at=0x400;
    constexpr unsigned special[]={0,2,3,4,6,7,8,9,0x21,0x23,0x24,0x25,0x26,0x27,0x2a,0x2b,0x2d,0x2f};
    constexpr unsigned primary[]={2,3,4,5,6,7,9,0xa,0xb,0xc,0xd,0xe,0xf,0x19,0x20,0x21,0x23,0x24,0x25,0x27,0x28,0x29,0x2b};
    u32 rng=0x12345678u;
    const auto rand=[&](){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return rng;};
    for(unsigned i=0;i<4096;++i){
        u32 op;
        const unsigned a=1,b=i%7?2:0,d=i%11?3:0;
        if(i&1)op=(a<<21)|(b<<16)|(d<<11)|((rand()&31)<<6)|special[(i/2)%(sizeof special/sizeof *special)];
        else{
            const auto kind=primary[(i/2)%(sizeof primary/sizeof *primary)];
            op=(kind<<26)|(a<<21)|(b<<16)|(kind>=0x20?0:(rand()&65535));
        }
        const u64 x=(u64(rand())<<32)|rand(),y=(u64(rand())<<32)|rand();
        for(auto* m:{&ref,&fast}){
            m->r={};m->r[1]=(op>>26)>=0x20?u64(0xffffffff80003000ull|((i&4)?0x20000000u:0)):x;
            m->r[2]=y;m->r[3]=0x10302040;
            m->pc=pc;m->next=(i&8)?pc+4:pc+16;m->delaySlot=(i&8)==0;
            m->llBit=(i&4)!=0;m->llAddress=0x3000;
            put(m->ram,at,op,4);put(m->ram,0x3000,0x80ff1234,4);
        }
        ref.executeCpu();demand(fast.executeQuietBootFast(),"Supported boot opcode missed fast dispatch");
        demand(ref.r==fast.r&&ref.pc==fast.pc&&ref.next==fast.next&&ref.delaySlot==fast.delaySlot&&
            ref.llBit==fast.llBit&&word(ref.ram,0x3000)==word(fast.ram,0x3000),
            "Portable fast boot CPU opcode differs from interpreter");
    }
    // No mutation on an opcode or address that needs the general path.
    for(const auto op:{0x8c220001u,0x8c220000u,0x40816000u}){
        fast.r[1]=op==0x8c220000u?0xa4400000u:0x80003000u;
        fast.pc=pc;fast.next=pc+4;fast.delaySlot=false;
        put(fast.ram,at,op,4);const auto r=fast.r;
        demand(!fast.executeQuietBootFast()&&fast.pc==pc&&fast.next==pc+4&&fast.r==r,
            "Boot fast path consumed unaligned/MMIO/control instruction");
    }
    std::cout<<"PASS: 4096 portable boot CPU opcode comparisons and exact slow-path exits\n";
#endif
}
static void testAudioBatchDeadline(){
    using Region=michael64::AiRegion;
    constexpr auto base=michael64::NativeAi::base|0xa0000000u;
    for(auto region:{Region::Ntsc,Region::Pal,Region::Mpal}){
        Machine fast,reference;
        using Events=std::vector<std::array<u64,3>>;
        Events fastPcm,referencePcm;
        struct Context{Machine* machine;Events* events;};
        Context fc{&fast,&fastPcm},rc{&reference,&referencePcm};
        for(auto* c:{&fc,&rc}){
            auto& m=*c->machine;m.setConsoleRegion(region);m.audioContext=c;
            m.audioSink=[](michael64::AiPcmFrame f,void* ctx){
                auto& c=*static_cast<Context*>(ctx);
                c.events->push_back({c.machine->guestSteps,u32(uint16_t(f.left)),u32(uint16_t(f.right))});
            };
            for(unsigned i=0;i<64;i+=4)put(m.ram,0x1000+i,0x12345678+i,4);
            m.write(base+16,1535,4);m.write(base+20,15,4);m.write(base,0x1000,4);
            m.write(base+4,64,4);m.write(base+8,1,4);
        }
        for(u64 tick=1;tick<=120000;++tick){
            reference.guestSteps=tick;
            if((tick&63)==0)reference.syncAudio();
            fast.clockDevices();
            if(tick==17281||tick==40103||tick==40937||tick==51011||tick==85537){
                for(auto* m:{&fast,&reference}){
                    if(tick==17281)m->write(base+16,4095,4);
                    if(tick==40103)m->write(base+8,0,4);
                    if(tick==40937)m->write(base+8,1,4);
                    if(tick==51011){m->write(base+12,0,4);m->write(base+16,2047,4);}
                    if(tick==85537){m->write(base,0x1000,4);m->write(base+4,16,4);}
                }
            }
            if(tick%1199==7)demand(fast.read(base+4,4)==reference.read(base+4,4),"Audio length changed on MMIO");
            demand(fast.ai.irqPending()==reference.ai.irqPending(),"Audio IRQ moved between polls");
        }
        demand(!fastPcm.empty()&&fastPcm==referencePcm,"Audio word or emission tick changed");
    }
    std::cout<<"PASS: event batching preserves every native PCM tick and AI IRQ across NTSC, PAL and MPAL\n";
}
static void testIdle(){
    const auto init=[](Machine& m){
        m.pc=0x80000100;m.next=m.pc+4;m.status=0x8001;
        put(m.ram,256,0x1000ffff,4);put(m.ram,260,0,4);
        m.cp0[11]=91;m.viNextStep=37;
        m.sp.writeMem(4096+4*9,0x40803800,4); // MTC0, SP semaphore
        m.sp.writeMem(4096+4*31,13,4); // BREAK
        m.sp.writeReg(4,1);
    };
    Machine ref,fast;init(ref);init(fast);
    while(fast.guestSteps<182){
        if(!fast.skipIdle(11))fast.step();
        while(ref.guestSteps<fast.guestSteps)ref.step();
        demand(ref.pc==fast.pc&&ref.next==fast.next&&ref.delaySlot==fast.delaySlot&&
               ref.sp.readPc()==fast.sp.readPc()&&ref.rsp.instructions==fast.rsp.instructions&&
               ref.rspClockPhase==fast.rspClockPhase&&ref.readCause()==fast.readCause()&&
               ref.aiPhase==fast.aiPhase&&ref.aiLastStep==fast.aiLastStep&&ref.vi==fast.vi&&
               ref.viNextStep==fast.viNextStep&&ref.epc==fast.epc,"Idle dispatch diverged");
    }
#ifndef FRESH64_REFERENCE_IDLE
    demand(fast.idleSteps>100,"Idle branch did not batch");
#endif
    demand(fast.pc==0x80000180&&fast.epc==0x80000100&&fast.timerPending,"Idle timer delay slot");
    fast.pc=0x80000104;fast.next=0x80000100;fast.delaySlot=true;
    put(fast.ram,260,0x24020001,4);
    demand(!fast.skipIdle(32),"Side effect in delay slot skipped");
    put(fast.ram,260,0,4);fast.siRemaining=1;
    demand(!fast.skipIdle(32),"Pending SI transfer skipped");
    std::cout<<"PASS: idle CPU dispatch agrees through SP control, VI, audio and timer interrupt\n";
}
#ifdef FRESH64_COMPUTE
static void testExpandedMachine(fresh64::rdp::ComputeRdp* compute=nullptr){
    Machine m;m.compute=compute;
#else
static void testExpandedMachine(){
    Machine m;
#endif
    constexpr u32 base=0x600000,list=0x500000;
    m.vi={2,base,320,0,0,0,525,3093,0,640,474,0,512,1024};
    const u64 entries[]={
        (u64(0x3f10013f)<<32)|base, // 320 RGBA5551
        (u64(0x2d080020)<<32)|0x004803a0u, // scissor (32,8)-(288,232)
        u64(0x2f300000)<<32,
        (u64(0x37000000)<<32)|0x003f003fu,
        u64(0x364fc3bc)<<32, // full blue frame, including clipped right/bottom
        u64(0x2f000000)<<32,
        (u64(0x3c000000)<<32)|0x104u
    };
    for(unsigned i=0;i<sizeof entries/sizeof *entries;++i){put(m.ram,list+8*i,u32(entries[i]>>32),4);put(m.ram,list+8*i+4,u32(entries[i]),4);}
    m.writeDp(0,list);m.writeDp(1,list+sizeof entries);
    demand(m.renderer.expanded.complete()&&!m.renderer.expanded.sealed&&!m.lcdFrame.current(),"Expanded RDP full render before FullSync");
    // Partial triangle command: DPC_CURRENT must stay at the header.
    const u32 at=list+sizeof entries;
    const u64 tri[12]={
        (u64(0x0c0000f0)<<32)|0x00280028u,
        (u64(50u<<16)<<32)|0xffff0000u, (u64(0xfff60000u)<<32), (u64(50u<<16)<<32)|0xffff0000u,
        (u64(255)<<48)|255,0,0,0,0,0,0,0
    };
    for(unsigned i=0;i<12;++i){put(m.ram,at+8*i,u32(tri[i]>>32),4);put(m.ram,at+8*i+4,u32(tri[i]),4);}
    put(m.ram,at+96,0x29000000u,4);put(m.ram,at+100,0,4);
    m.writeDp(1,at+8);demand(m.dpcStart==at+8&&m.rdpPacketCount==1&&m.renderer.triangles==0,"Partial RDP triangle executed");
    m.writeDp(3,8); // FREEZE: END is valid but no execution until explicit thaw
    m.writeDp(1,at+104);demand(m.dpcStart==at+8&&m.renderer.triangles==0&&(m.readDp(3)&0x202)==0x202,"DPC freeze did not retain END");
    m.writeDp(3,4);
    demand(m.dpcStart==at+104&&m.dpInterrupt&&m.renderer.triangles==1,"Complete RDP triangle and FullSync");
    m.presentExpanded();
    demand(m.lcdFrame.current()!=nullptr&&m.expandedFrames==1,"Expanded frame not presented from native VI target");
    const auto& rgb=*m.lcdFrame.current();
    const auto i=3*(40u*640+2); // original pixel (1,20), outside guest scissor
    demand(rgb[i]==255&&rgb[i+1]==0&&rgb[i+2]==0,"Missing clipped shaded geometry at LCD edge");
    demand(word(m.ram,base)==0,"Expanded shadow modified native clipped memory");
    m.presentExpanded();demand(m.expandedFrames==1,"Re-presented unchanged frame");
    std::cout<<"PASS: DPC packet continuation, expanded primitive on VI-selected 640x480 latch, no native RAM overwrite\n";
}
// Regression: same guest framebuffer address reused across VI modes.
static void testPresentationModeIdentity(){
    Machine m;
    constexpr u32 a=0x400000,b=0x600000;
    m.vi={2,a,320,0,0,0,525,3093,0,640,480,0,512,1024};
    m.renderer.color={0,2,320,a};
    m.prepareExpanded();
    auto finish=[](fresh64::rdp::ExpandedSurface& e,u64 id,fresh64::rdp::Color c){
        const auto bounds=e.bounds();
        for(int y=bounds.top;y<bounds.bottom;++y)
            for(int x=bounds.left;x<bounds.right;++x)e.draw(x,y,c,false,false,0,false);
        e.seal(id);
    };
    finish(m.renderer.expanded,1,{255,0,0,255});
    // Switch to 480i before presenting the completed old progressive frame.
    m.vi[0]=2|64;
    m.presentExpanded();
    demand(!m.lcdFrame.current(),"Stale 240p surface accepted after 480i mode switch");
    m.prepareExpanded();
    demand(m.renderer.expanded.width==640&&m.renderer.expanded.height==480,
           "480i reuses stale 240p render surface");
    finish(m.renderer.expanded,2,{0,255,0,255});
    m.presentExpanded();
    demand(m.expandedFrames==1&&m.lcdFrame.current()&&(*m.lcdFrame.current())[1]==255,"480i current surface");
    // Same base and stride, but 32-bit pixel mode. Do not publish the old
    // 16-bit rendering, or reuse its coverage/depth during a new packet.
    m.vi[0]=3|64;m.renderer.color.size=3;
    m.presentExpanded();
    demand(m.expandedFrames==1&&(*m.lcdFrame.current())[1]==255,
           "Mode transition failed to retain last committed LCD image");
    m.prepareExpanded();
    demand(!m.renderer.expanded.complete()&&!m.renderer.expanded.readySerial,"Pixel-format change reused stale coverage");
    finish(m.renderer.expanded,3,{0,0,255,255});m.presentExpanded();
    demand(m.expandedFrames==2&&(*m.lcdFrame.current())[2]==255,"32-bit current surface");
    // Two independently completed targets in the same FullSync must both
    // be presentable when the VI switches to each actual address.
    m.renderer.color.base=b;m.vi[1]=b;m.prepareExpanded();
    finish(m.renderer.expanded,3,{255,255,0,255});m.presentExpanded();
    demand(m.expandedFrames==3&&(*m.lcdFrame.current())[0]==255&&(*m.lcdFrame.current())[1]==255,
           "Different framebuffer with same FullSync serial was suppressed");
    m.presentExpanded();demand(m.expandedFrames==3,"Duplicate target presentation");
    m.vi[1]=a;m.vi[0]=2;
    m.presentExpanded();
    demand(m.expandedFrames==3&&(*m.lcdFrame.current())[0]==255&&(*m.lcdFrame.current())[1]==255,
           "Previously invalidated progressive surface was resurrected");
    m.vi[0]=3; // progressive cannot use the prior 480-line shadow for a 320x480 VI window
    m.vi[10]=960;
    m.renderer.color.width=400;m.vi[2]=400;
    m.prepareExpanded();
    demand(!m.renderer.expandedActive,"Unsupported layout left stale shadow rendering enabled");
    std::cout<<"PASS: 240p/480i and RGBA16/32 mode identity; distinct FullSync targets\n";
}
static void testNoBlackLcdTransitions(){
    Machine m;constexpr u32 base=0x500000;
    m.vi={2,base,320,0,0,0,525,3093,0,640,480,0,512,1024};
    m.renderer.color={0,2,320,base};
    m.prepareExpanded();
    auto fill=[&](fresh64::rdp::Color c,u64 serial,bool raw){
        auto& e=m.renderer.expanded;
        for(int y=0;y<240;++y)for(int x=0;x<320;++x)e.draw(x,y,c,false,false,0,false,0,true,raw);
        e.seal(serial);m.presentExpanded();
    };
    fill({1,42,95,255},1,false);demand(m.lcdFrame.current()&&m.expandedFrames==1,"Initial nonblack frame");
    auto image=*m.lcdFrame.current();
    fill({0,0,0,255},2,false);
    demand(m.heldBlackFrames==1&&m.expandedFrames==1&&*m.lcdFrame.current()==image,"Guest black frame leaked to LCD");
    fill({0,0,0,255},3,true);
    demand(m.heldClearFrames==1&&m.expandedFrames==1&&*m.lcdFrame.current()==image,"Raw black clear leaked to LCD");
    fill({255,0,0,255},4,false);
    demand(m.expandedFrames==2&&(*m.lcdFrame.current())[0]==255,"Nonblack scene did not resume");
    std::cout<<"PASS: no fully black LCD frames during authored fades, raw clears and resumed draws\n";
}
static void testExpansionPak(){
    Machine m;m.load(fixture(),true);
    demand(m.ram.size()==8u*1024*1024&&m.read(0x80000318,4)==0x800000,"Expansion Pak boot size");
    m.write(0x80000300,0xface1234,4);m.write(0x80400300,0xdead5678,4);
    m.write(0x807ffffc,0x11223344,4);
    demand(m.read(0xa0000300,4)==0xface1234&&m.read(0xa0400300,4)==0xdead5678&&m.read(0xa07ffffc,4)==0x11223344,"Expansion Pak bank independence");
    m.joybus.pif[0]=0x5a;m.siAddress=0x7fffc0;m.siDma(false,Machine::pifRamBase);
    for(unsigned i=0;i<Machine::siDmaTicks;++i)m.clockSi();
    demand(m.ram[0x7fffc0]==0x5a&&m.siInterrupt,"Expansion Pak SI DMA");
    m.renderer.hidden.set(0x7ffffe,3);m.renderer.hidden.set(0x3ffffe,1);
    demand(m.renderer.hidden.get(0x7ffffe)==3&&m.renderer.hidden.get(0x3ffffe)==1,"Expansion Pak hidden RDRAM bits");
    std::cout<<"PASS: 8 MiB boot advertisement, CPU aliases, independent banks, SI DMA and hidden RDRAM\n";
}
static void testIntegratedAv(){
    Machine m;
    m.load(fixture());
    put(m.ram,0x403000,0x7fff8000,4);put(m.ram,0x403004,0xffff0001,4);
    m.write(0xa4040000,0x1000,4);m.write(0xa4040004,0x403000,4);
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
    m.write(0xa4500000,0x403000,4);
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
// Start/A are applied in guest time, independent of the host frame rate.
static unsigned setTestPad(Machine& m,u64 elapsed){
    const unsigned phase=unsigned(elapsed%150000000u);
    m.joybus.ports[0].buttons=phase>=80000000u&&phase<90000000u?0x1000u:
        phase>=110000000u&&phase<120000000u?0x8000u:0u;
    for(auto next:{80000000u,90000000u,110000000u,120000000u,150000000u})
        if(next>phase)return next-phase;
    return 1;
}
// Deterministic diagnostic fingerprints for regression comparisons.
// Fold video bytes, PCM words and register values in emulated order.
struct OutputDigest {
    u64 value=14695981039346656037ull;
    void add(u64 x){value=(value^x)*1099511628211ull;}
    void bytes(const Bytes& src){
        for(auto b:src)add(b);
    }
};
// The LCD latch and audio from the IPL cannot count as game output.
static int checkDdPad(const char* ipl,const char* disk,const char* rom,u64 limit
#ifdef FRESH64_RESIDENT_PROBE
                      ,const std::function<void(fresh64::rdp::ComputeRdp&)>& setup={},
                      const std::function<Bytes(Machine&,fresh64::rdp::ComputeRdp&)>& scan={}
#endif
                      ){
    using Stage=fresh64::dd::Stage;
    Machine m;
#ifdef FRESH64_COMPUTE
    fresh64::rdp::ComputeRdp gpu;
    if(gpu.start()){
#ifdef FRESH64_RESIDENT_PROBE
        if(setup)setup(gpu);
#endif
        gpu.enableWorker();m.compute=&gpu;
    }
#endif
    m.startDd(fileBytes(rom),fileBytes(ipl),fileBytes(disk));
    const char* machineMode=std::getenv("MICHAEL64_CPU");
    m.setArmBlocks(machineMode&&std::strcmp(machineMode,"arm64-blocks")==0);
    const char* noChain=std::getenv("MICHAEL64_DISABLE_CHAIN");
    m.setArmChain(!(noChain&&std::strcmp(noChain,"1")==0));
    m.joybus.ports[0].connected=true;
    m.joybus.paks[0].type=Joybus::Accessory::ControllerPak;
    u64 entry=0,pre=0,first=0,frames=0,changes=0,nonzero=0,reads=0,pressed=0,lastChange=0;
    Bytes previous;
    struct AudioCheck {u64 nonzero=0;OutputDigest pcm;} audio;
    OutputDigest video,memory,cpu;
    Stage stage=m.bootStage;
    while(m.guestSteps<limit){
        const auto start=m.guestSteps;
        u64 end=std::min(limit,start+8192);
        if(entry)end=std::min(end,start+setTestPad(m,start-entry));
        while(m.guestSteps<end){
            if(m.delaySlot&&m.next+4==m.pc&&m.skipIdle(unsigned(end-m.guestSteps)))continue;
            if(m.runArmBlock(unsigned(end-m.guestSteps)))continue;
            m.stepScheduled();
            if(m.bootStage!=stage){
                stage=m.bootStage;
                std::cout<<m.guestSteps<<" "<<fresh64::dd::stageName(stage)<<std::endl;
                if(stage==Stage::CartridgeApplication){
                    entry=m.guestSteps;pre=m.expandedFrames;
                    reads=m.joybus.padReads[0];pressed=m.joybus.pressedReads[0];
                    m.audioContext=&audio;
                    m.audioSink=[](michael64::AiPcmFrame f,void* n){
                        auto& a=*static_cast<AudioCheck*>(n);
                        if(f.left||f.right)++a.nonzero;
                        a.pcm.add((u32(uint16_t(f.left))<<16)|uint16_t(f.right));
                    };
                }
                break;
            }
            if(entry&&m.expandedFrames!=pre+frames){
                if(!frames)first=m.guestSteps;
                #ifdef FRESH64_RESIDENT_PROBE
                const auto frame=scan?scan(m,gpu):*m.lcdFrame.current();
#else
                const auto& frame=*m.lcdFrame.current();
#endif
                if(frames&&frame!=previous){++changes;lastChange=m.guestSteps;}
                video.add(m.guestSteps);video.bytes(frame);
                previous=frame;
                ++frames;
            }
        }
    }
    m.retireRdp();
#ifdef FRESH64_COMPUTE
    if(m.compute){gpu.finishCartridge(m.renderer,m.ram);gpu.report();}
#endif
    if(m.armBlocksEnabled())std::cerr<<"ARM64 compiled guest ops "<<m.recompiledOps()<<" linked "<<m.linkedArmOps()<<'\n';
    nonzero=audio.nonzero;
    memory.bytes(m.ram);
    for(auto x:m.r)cpu.add(x);
    for(auto x:m.fpr)cpu.add(x);
    for(auto x:m.cp0)cpu.add(x);
    cpu.add(m.pc);cpu.add(m.next);cpu.add(m.status);cpu.add(m.readCause());
    std::cout<<std::hex<<"video="<<video.value<<" audio="<<audio.pcm.value
             <<" ram="<<memory.value<<" cpu="<<cpu.value<<std::dec<<'\n';
    const auto polls=entry?m.joybus.padReads[0]-reads:0;
    const auto inputs=entry?m.joybus.pressedReads[0]-pressed:0;
    std::cout<<"steps="<<m.guestSteps<<" idle="<<m.idleSteps<<" entry="<<entry
             <<" firstCartFrame="<<first<<" cartFrames="<<frames<<" changed="<<changes
             <<" lastChange="<<lastChange<<" padReads="<<polls<<" pressedReads="<<inputs<<" nonzeroStereoPairs="<<nonzero
             <<" dd="<<m.ddDrive.attached<<" ramBytes="<<m.ram.size()<<std::endl;
    // A stalled presentation can continue producing audio and CPU activity.
    if(lastChange&&m.guestSteps-lastChange>562500000u){
        std::cerr<<"No LCD changes during the last six nominal seconds. Check for a static scene or stall.\n";
        return 3;
    }
    if(!entry||stage!=Stage::CartridgeApplication||!m.ddDrive.attached||m.ram.size()!=8388608||
       !changes||!inputs||!nonzero){
        std::cerr<<"Incomplete cartridge I/O evidence in this window\n";
        return 3;
    }
    std::cout<<"Observed changing output, nonzero PCM and controller reads. Gameplay requires separate testing.\n";
    return 0;
}
static int traceRom(const char* path,unsigned steps,const char* inputDirectory=nullptr,const char* iplPath=nullptr,const char* diskPath=nullptr,bool fixtureHandoff=false,bool scriptedPad=false){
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
    if(scriptedPad){
        m.joybus.ports[0].connected=true;
        m.joybus.paks[0].type=Joybus::Accessory::ControllerPak;
        std::cerr<<"Diagnostic controller: port 1, Controller Pak, repeating Start/A test pulses after cartridge entry\n";
    }
    u64 entered=0;
    struct Entry{u32 pc=0,opcode=0;bool delay=false,readable=false;};
    std::array<Entry,32> history{};
    auto lastStage=m.bootStage;
    for(unsigned i=0;i<steps;++i){
        auto& e=history[i%history.size()];
        e={m.pc,0,m.delaySlot,false};
        try{
            if(scriptedPad && m.bootStage==fresh64::dd::Stage::CartridgeApplication){
                if(!entered)entered=i;
                setTestPad(m,i-entered);
            }
            if(m.delaySlot&&m.next+4==m.pc&&steps-i>history.size()){
                unsigned budget=steps-i-unsigned(history.size());
                if(scriptedPad&&entered){
                    budget=std::min(budget,setTestPad(m,i-entered));
                }
                const auto skipped=m.skipIdle(budget);
                if(skipped){i+=skipped-1;continue;}
            }
            // Inspect only instruction-backed memory, including TLB-mapped
            // cartridge fetches; never perform a duplicate peripheral read.
            try {
                const auto p=m.phys(m.pc);
                if(p<=m.ram.size()-4){e.opcode=word(m.ram,p);e.readable=true;}
                else if(p>=fresh64::Sp::DmemBase&&p<fresh64::Sp::DmemBase+8192){e.opcode=m.sp.readMem(p-fresh64::Sp::DmemBase,4);e.readable=true;}
                else{std::array<Byte,4> b{};if(m.readRom(p,b.data(),4)){e.opcode=(u32(b[0])<<24)|(u32(b[1])<<16)|(u32(b[2])<<8)|b[3];e.readable=true;}}
            }catch(const std::runtime_error&){}
            m.step();
            if(m.bootStage!=lastStage){lastStage=m.bootStage;std::cerr<<"Boot stage at step "<<i+1<<": "<<fresh64::dd::stageName(lastStage)<<"; slot="<<(m.cartVisible?"inserted":"empty")<<" DD="<<(m.ddDrive.attached?"attached":"absent")<<" mem="<<word(m.ram,0x318)<<'\n';}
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
                     <<" DP end="<<m.readDp(1)<<" RDP modes="<<m.renderer.modes<<" combine="<<m.renderer.combine<<" VI origin="<<m.vi[1]<<" width="<<m.vi[2]<<std::dec<<" mem="<<word(m.ram,0x318)<<" RSP steps="<<m.rsp.instructions<<" RDP triangles="<<m.renderer.triangles<<" rects="<<m.renderer.rectangles<<" loads="<<m.renderer.textureLoads<<" syncs="<<m.renderer.fullSyncs<<" heldClears="<<m.heldClearFrames<<" heldBlack="<<m.heldBlackFrames<<" expanded="<<m.expandedFrames<<" stage="<<fresh64::dd::stageName(m.bootStage)<<'\n';
            return 2;
        }
    }
    std::cout<<"Idle steps batched: "<<m.idleSteps<<"\n";
    std::cout<<"Diagnostic reached the requested step limit; no gameplay verified"
             <<"; PC=0x"<<std::hex<<m.pc<<" VI current="<<m.vi[4]<<" VI fields="<<m.viFields<<" status="<<m.status
             <<" cause="<<m.readCause()<<" DD status="<<m.ddDrive.status<<" DD cmd="<<m.ddDrive.command<<" DD LBA="<<m.ddDrive.lba<<" DD sector="<<m.ddDrive.index<<" RDP modes="<<m.renderer.modes<<" combine="<<m.renderer.combine<<" VI origin="<<m.vi[1]<<" width="<<m.vi[2]<<std::dec<<" mem="<<word(m.ram,0x318)<<" RSP steps="<<m.rsp.instructions<<" RDP triangles="<<m.renderer.triangles<<" rects="<<m.renderer.rectangles<<" loads="<<m.renderer.textureLoads<<" syncs="<<m.renderer.fullSyncs<<" heldClears="<<m.heldClearFrames<<" heldBlack="<<m.heldBlackFrames<<" expanded="<<m.expandedFrames<<'\n';
    if(const auto* lcd=m.lcdFrame.current()){
        std::size_t colored=0;for(size_t k=0;k<lcd->size();k+=3)colored+=((*lcd)[k]||(*lcd)[k+1]||(*lcd)[k+2]);
        std::cout<<"Last complete 640x480 LCD candidate: "<<colored<<" nonblack pixels of 307200 (content/playability not verified)\n";
    }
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
#ifdef FRESH64_RGDS
#include "rgds_frontend.hpp"
#endif
int main(int argc,char**argv){
    try{
#ifdef FRESH64_RGDS
        if(argc>1){
            rgds::signals();
            const std::string mode=argv[1];
            if(argc==2&&mode=="--choose")return rgds::choose();
            if(argc==2&&mode=="--rgds-smoke")return rgds::smoke();
            if(argc==2&&mode=="--rgds-notice")return rgds::notice();
            if(argc>=5&&mode=="--rgds-dd-menu")
                return rgds::run(argv[2],argv[3],nullptr,argv[4],false,0,{argv+5,argv+argc});
            if(argc>=4&&mode=="--rgds-disks")
                return rgds::run(nullptr,argv[2],nullptr,argv[3],false,0,{argv+4,argv+argc});
            if((argc==6||argc==7)&&(mode=="--rgds-dd"||mode=="--rgds-fixture"))
                return rgds::run(argv[2],argv[3],argv[4],argv[5],mode=="--rgds-fixture",argc==7?std::stoull(argv[6]):0);
        }
#endif
        if(argc==6&&std::string(argv[1])=="--check-dd-pad"){
            const auto limit=std::stoull(argv[5]);
            if(!limit||limit>100000000000ull)throw std::runtime_error("Invalid check step limit");
            return checkDdPad(argv[2],argv[3],argv[4],limit);
        }
        if(argc==6&&(std::string(argv[1])=="--trace-dd"||std::string(argv[1])=="--trace-dd-pad"||std::string(argv[1])=="--test-dd-handoff")){
            const auto limit=std::stoul(argv[5]);if(!limit||limit>1000000000u)throw std::runtime_error("Invalid step limit");
            return traceRom(argv[4],unsigned(limit),nullptr,argv[2],argv[3],std::string(argv[1])=="--test-dd-handoff",std::string(argv[1])=="--trace-dd-pad");
        }
        if((argc==4 && std::string(argv[1])=="--trace-rom") ||
           (argc==5 && std::string(argv[1])=="--trace-rgds")){
            const auto limit=std::stoul(argv[3]);
            if(!limit || limit>1000000000u)throw std::runtime_error("Use a step limit from 1 to 1000000000");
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
        testCpuAtomicAndTraps();
        testFpRounding();
        testGsButton();
        testCartridgeBus();
        testNativeField();
        testIntegratedAv();
        testExpansionPak();
        testDocumentedExceptions();
        testX105Challenge();
        testPageTranslations();testScheduledCpu();testScheduledCpu(true);testDdBootInterruptWindow();testDdConcurrentRsp();testDdConcurrentRsp(true);testDdRspSingleStep();testRspSplitObserver();testDdFastOpcodes();testAudioBatchDeadline();testIdle();
        testExpandedMachine();
        testPresentationModeIdentity();
        testNoBlackLcdTransitions();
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

