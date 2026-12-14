#pragma once
// Experimental isolated RDP replay. Game RDRAM is never enlarged or rewritten.
// Convert native display-space commands into a centered larger framebuffer.
#include "viewport.hpp"
#include <vector>
#include <array>
#include <cstdint>
namespace azn64 {
using Words=std::vector<uint32_t>;
constexpr uint32_t shadow_color=0x100000,shadow_depth=0x200000,shadow_texture=0x300000;
inline unsigned opcode(const Words &w){return w.empty()?0:((w[0]>>24)&63);}
inline int sign_extend(uint32_t x,unsigned bits){
    const uint32_t mask=(1u<<bits)-1,sign=1u<<(bits-1);
    return int((x&mask)^sign)-int(sign);
}
inline bool shift_signed(uint32_t &word,unsigned shift,unsigned bits,int delta){
    const uint32_t mask=(1u<<bits)-1;
    const int64_t val=int64_t(sign_extend(word>>shift,bits))+delta;
    if(val<-(1ll<<(bits-1))||val>=(1ll<<(bits-1)))return false;
    word=(word&~(mask<<shift))|((uint32_t(val)&mask)<<shift);return true;
}
inline bool shift_unsigned(uint32_t &word,unsigned shift,unsigned delta){
    const unsigned v=((word>>shift)&0xfff)+delta;
    if(v>4095)return false;
    word=(word&~(0xfffu<<shift))|(v<<shift);return true;
}
inline bool shift_rect(Words &w,const Canvas &c) {
    if(w.size()<2)return false;
    return shift_unsigned(w[0],12,c.left*4)&&shift_unsigned(w[0],0,c.top*4)&&
           shift_unsigned(w[1],12,c.left*4)&&shift_unsigned(w[1],0,c.top*4);
}
inline bool shift_triangle(Words &w,const Canvas &c){
    if(w.size()<8)return false;
    // Y is signed 10.2; X edges are signed 12.16. Derivatives, UVs,
    // shade and Z coefficients are unchanged by integer translation.
    return shift_signed(w[0],0,14,int(c.top*4))&&
           shift_signed(w[1],16,14,int(c.top*4))&&shift_signed(w[1],0,14,int(c.top*4))&&
           shift_signed(w[2],0,28,int(c.left*65536))&&
           shift_signed(w[4],0,28,int(c.left*65536))&&
           shift_signed(w[6],0,28,int(c.left*65536));
}
inline bool full_scissor(const Words &w,unsigned width,unsigned height) {
    return w.size()>=2&&(w[0]&0xffffff)==0&&
        ((w[1]>>12)&0xfff)==width*4&&(w[1]&0xfff)==height*4&&!(w[1]&0x03000000);
}
inline Words canvas_scissor(Words w,const Canvas &c){
    w[0]&=0xff000000;
    w[1]=(w[1]&0xff000000)|(c.w*4<<12)|(c.h*4);return w;
}
inline bool full_fill(const Words &w,unsigned width,unsigned height) {
    if(w.size()!=2||!width||!height||(w[1]&0xffffff))return false;
    unsigned x=(w[0]>>12)&0xfff,y=w[0]&0xfff;
    // Fill cycle includes the bottom-right pixel; one/two-cycle does not.
    return (x==width*4||x==(width-1)*4)&&(y==height*4||y==(height-1)*4);
}
inline Words canvas_fill(Words w,const Canvas& c,unsigned width,unsigned height){
    unsigned x=(w[0]>>12)&0xfff,y=w[0]&0xfff;
    w[0]=(w[0]&0xff000000)|((c.w*4-(width*4-x))<<12)|(c.h*4-(height*4-y));
    w[1]&=0xff000000;return w;
}
struct Replay {
    std::vector<Words> commands;
    bool valid=false;
    const char *reason="no complete frame";
};
// Restricted first implementation: one display buffer and optional depth clear,
// untextured RDP triangles/rectangles, explicit full-screen initialization.
// No arbitrary framebuffer or texture remaps, which would corrupt semantics.
inline Replay expand(const std::vector<Words>& src,const Geometry &g,uint32_t color){
    Replay r;const auto c=plan(g);
    if(!needs_expansion(c)){r.reason="no supported expanded canvas";return r;}
    if(src.empty()||src.size()>65536||color>=0x800000){r.reason="invalid capture";return r;}
    uint32_t depth=0xffffffff,active=0xffffffff;
    unsigned size=0,cycle=0;bool seen_color=false,seen_scissor=false,clear=false,triangle=false;
    Words scissor;bool widened=false;
    for(const auto& w:src) {
        if(w.size()<2){r.reason="short command";return r;}
        if(opcode(w)==0x3e){
            const auto a=w[1]&0xffffff;
            if(depth!=0xffffffff&&depth!=a){r.reason="multiple depth buffers";return r;}
            depth=a;
        }
    }
    if(depth==color){r.reason="aliased depth/color";return r;}
    auto fail=[&](const char *s){r.commands.clear();r.reason=s;return r;};
    for(auto w:src){
        const unsigned op=opcode(w);
        if(op==0x3f){
            active=w[1]&0xffffff;
            if((w[0]&1023)+1!=g.stride||g.stride!=g.w)return fail("non-native stride");
            if(active!=color&&active!=depth)return fail("offscreen or multiple color targets");
            unsigned fmt=(w[0]>>21)&7;size=(w[0]>>19)&3;
            if(fmt||size<2||(active==depth&&size!=2))return fail("unsupported image format");
            seen_color|=active==color;
            w[0]=(w[0]&~1023u)|(c.w-1);
            w[1]=(w[1]&0xff000000)|(active==color?shadow_color:shadow_depth);
        }else if(op==0x3e){
            w[1]=(w[1]&0xff000000)|shadow_depth;
        }else if(op==0x2d){
            scissor=w;seen_scissor=true;widened=false;
            if(!shift_rect(w,c))return fail("scissor overflow");
        }else if(op==0x2f){
            cycle=(w[0]>>20)&3;
        }else if(op==0x36){
            if(!seen_scissor||active==0xffffffff)return fail("missing target or scissor");
            const bool full=full_scissor(scissor,g.w,g.h)&&full_fill(w,g.w,g.h)&&cycle==3;
            if(full){
                if(!widened){r.commands.push_back(canvas_scissor(scissor,c));widened=true;}
                w=canvas_fill(w,c,g.w,g.h);
                if(active==color)clear=true;
            }else{
                if(widened){auto a=scissor;if(!shift_rect(a,c))return fail("scissor overflow");r.commands.push_back(a);widened=false;}
                if(!shift_rect(w,c))return fail("rect overflow");
            }
        }else if(op>=8&&op<=15){
            if(!seen_color||!seen_scissor||!clear||active!=color)return fail("triangle before initialized color");
            if(op==10||op==11||op==14||op==15)return fail("textured triangle requires texture replay");
            if(!widened&&full_scissor(scissor,g.w,g.h)){
                r.commands.push_back(canvas_scissor(scissor,c));widened=true;
            }
            if(!shift_triangle(w,c))return fail("triangle overflow");
            triangle=true;
        }else if(op==0x24||op==0x25||op==0x30||op==0x33||op==0x34||op==0x3d){
            return fail("texture/feedback requires separate replay");
        }
        r.commands.push_back(std::move(w));
    }
    if(!clear||!triangle||!seen_color)return fail("no complete scene");
    r.valid=true;r.reason="expanded RDP command stream";return r;
}
}
