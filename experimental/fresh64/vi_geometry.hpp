#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace fresh64::vi {
// Public sources: Nintendo osViSetMode, Programming Manual chapter 30,
// libdragon vi.h, and SGI/Nintendo U.S. Patent 6,331,856 register diagram.
// No assumption that game framebuffer stride equals active output width.
enum Register : unsigned {
    Control, Origin, Width, VIntr, Current, Burst, VSync, HSync,
    HLeap, HVideo, VVideo, VBurst, XScale, YScale
};
using Registers = std::array<std::uint32_t,14>;
enum class Pixel : unsigned { Blank=0, Reserved=1, Rgba5551=2, Rgba8888=3 };
enum class Television { Ntsc, Pal, Mpal };
struct Span {
    unsigned begin=0,end=0;
    constexpr unsigned size() const { return end>begin ? end-begin : 0; }
};
struct Scale {
    unsigned step=0,offset=0;
    constexpr unsigned sample(unsigned coordinate) const {
        return unsigned((offset+std::uint64_t(coordinate)*step)>>10);
    }
    constexpr unsigned span(unsigned count) const {
        return count ? sample(count-1)-sample(0)+1 : 0;
    }
};
struct Geometry {
    std::uint32_t origin=0;
    unsigned stride=0, field=0, irqHalfline=0, currentHalfline=0;
    unsigned lineClocks=0, fieldHalflines=0, leapA=0,leapB=0,leapPattern=0;
    Pixel pixel=Pixel::Blank;
    bool interlaced=false, gammaDither=false, gamma=false, divot=false,
        ditherFilter=false;
    unsigned aaMode=0, pixelAdvance=0;
    Span xVideo,yVideo;
    Scale x,y;

    constexpr unsigned bytesPerPixel() const {
        return pixel==Pixel::Rgba5551 ? 2 : pixel==Pixel::Rgba8888 ? 4 : 0;
    }
    constexpr unsigned activeFieldLines() const { return yVideo.size()/2; }
    constexpr unsigned activeFrameLines() const { return activeFieldLines()*(interlaced?2:1); }
    constexpr bool visible() const {
        return bytesPerPixel() && stride && xVideo.size() && activeFieldLines() && x.step && y.step;
    }
    // Nearest-point source address for a single field. The origin and Y
    // accumulator are the values already programmed for this field; never
    // add a second field parity row offset. VI filter taps not modelled.
    constexpr std::uint64_t sourceAddress(unsigned column,unsigned line) const {
        return origin+std::uint64_t(bytesPerPixel())*(std::uint64_t(y.sample(line))*stride+x.sample(column));
    }
    constexpr bool containsPointField(std::uint64_t ramSize) const {
        if(!visible() || origin%bytesPerPixel()!=0)return false;
        return sourceAddress(xVideo.size()-1,activeFieldLines()-1)+bytesPerPixel()<=ramSize;
    }
};
constexpr Span bounds(std::uint32_t value){
    return {(value>>16)&0x3ffu,value&0x3ffu};
}
constexpr Scale scale(std::uint32_t value){
    return {value&0xfffu,(value>>16)&0xfffu};
}
constexpr Geometry decode(const Registers& v){
    Geometry g;
    const auto c=v[Control];
    g.pixel=Pixel(c&3);g.gammaDither=c&4;g.gamma=c&8;g.divot=c&16;
    g.interlaced=c&64;g.aaMode=(c>>8)&3;
    g.pixelAdvance=(c>>12)&15;g.ditherFilter=c&0x10000;
    g.origin=v[Origin]&0xffffffu;g.stride=v[Width]&0xfffu;
    g.currentHalfline=v[Current]&0x3ffu;
    g.field=g.interlaced ? g.currentHalfline&1u : 0;
    g.irqHalfline=v[VIntr]&0x3ffu;
    g.fieldHalflines=(v[VSync]&0x3ffu)+1;
    g.lineClocks=(v[HSync]&0xfffu)+1;
    g.leapPattern=(v[HSync]>>16)&31;
    g.leapA=(v[HLeap]>>16)&0xfff;
    g.leapB=v[HLeap]&0xfff;
    g.xVideo=bounds(v[HVideo]);g.yVideo=bounds(v[VVideo]);
    g.x=scale(v[XScale]);g.y=scale(v[YScale]);
    return g;
}
// Integer Hz as exposed by libultra. This is a console crystal selection,
// not inferred from the programmed video mode or ROM filename.
constexpr std::uint32_t nominalClock(Television tv) {
    switch(tv){
    case Television::Ntsc:return 48681812;
    case Television::Pal:return 49656530;
    case Television::Mpal:return 48628316;
    }
    return 0;
}
// Approximation before leap corrections; useful for diagnostics, never as a
// hardware synchronization scheduler.
constexpr double nominalFieldRate(const Geometry& g,Television tv){
    return g.lineClocks && g.fieldHalflines
        ? double(nominalClock(tv))*2.0/(double(g.lineClocks)*g.fieldHalflines) : 0;
}
}
