// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <string>

namespace bananads::azcpad {
constexpr uint32_t address = 0x027ffdf0;
enum Mode { Off, Left, Packed, Extended };

inline Mode profile(const std::string& s) {
    if (s == "left") return Left;
    if (s == "packed") return Packed;
    if (s == "extended") return Extended;
    return Off;
}

template<typename Codes>
Mode detect(const Codes& codes) {
    Mode found = Off;
    for (const auto& c : codes) {
        if (!c.Enabled ||
            std::find(c.Code.begin(), c.Code.end(), address) == c.Code.end()) continue;
        auto name = c.Name;
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char ch){ return std::tolower(ch); });
        if (name.rfind("cpad", 0) != 0 && name.find("circle pad") == std::string::npos) continue;
        if (found != Off) return Off; // conflicting patches: do not guess
        found = Left;
        if (name.find("nub") == std::string::npos && name.find("extended") == std::string::npos) continue;
        found = name.find("extended") == std::string::npos ? Packed : Extended;
        // Converted Metroid-style codes load signed halfwords at +6/+8 in
        // their ARM9 payload instead of the packed nub bytes.
        for (size_t i=0; i+1<c.Code.size();) {
            const uint32_t op=c.Code[i++], bytes=c.Code[i++];
            if ((op>>28)!=0xe) continue;
            const size_t count=std::min<size_t>((uint64_t(bytes)+7)/8*2,c.Code.size()-i);
            const size_t end=i+count;
            for (;i<end;++i) {
                const uint32_t ins=c.Code[i], imm=((ins>>4)&0xf0)|(ins&15);
                if ((ins&0x0ff000f0)==0x01d000f0 && (imm==6 || imm==8)) found=Extended;
            }
        }
    }
    return found;
}
inline float normalize(int v,int lo,int hi) {
    if (lo>=hi) return 0;
    return std::clamp(float((2.0*v-lo-hi)/(double(hi)-lo)), -1.f, 1.f);
}
struct Axes { int x=0,y=0; };
struct StickPair { Axes primary, nub; };

template<typename ReadAxes>
StickPair sample(Mode mode, bool swap, ReadAxes read) {
    if (mode == Off) return {};
    if (swap) return {read(true), mode == Left ? Axes{} : read(false)};
    return {read(false), mode == Left ? Axes{} : read(true)};
}
inline Axes axes(float x,float y) {
    constexpr float dead=0.14f, radius=105.f;
    const float m=std::sqrt(x*x+y*y);
    if (m<=dead) return {};
    const float gain=(radius/m)*std::min(1.f,(m-dead)/(1.f-dead));
    return {int(std::lround(x*gain)),int(std::lround(-y*gain))};
}
inline uint32_t enc8(int x) { return static_cast<uint8_t>(x); }
inline uint32_t enc16(int x) { return static_cast<uint16_t>(x); }

template<typename Write16, typename Write32>
void write(Mode mode, Axes left, Axes right, Write16 w16, Write32 w32) {
    if (mode == Off) return;
    w16(address, enc8(left.x) | (enc8(left.y)<<8));
    if (mode == Extended) {
        w16(address+4, 0); // shoulder flags not mapped in this port
        w16(address+6, enc16(right.x));
        w16(address+8, enc16(right.y));
        w16(address+10, 0); w16(address+12, 0); w16(address+14, 0);
    } else {
        w32(address+4, mode == Packed ? (enc8(right.x)<<8)|(enc8(right.y)<<16) : 0);
    }
}
} // namespace bananads::azcpad
