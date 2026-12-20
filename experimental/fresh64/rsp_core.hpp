#pragma once
#include "rsp_sp.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <utility>
#if !defined(FRESH64_REFERENCE_SP) && !defined(FRESH64_SCALAR_RSP) && defined(__GNUC__) && \
    (defined(__aarch64__) || defined(__SSE2__))
#define FRESH64_RSP_SIMD
#if defined(__aarch64__)
#include <arm_neon.h>
#else
#include <emmintrin.h>
#endif
#endif

namespace fresh64 {
// Original instruction-level RSP reference. DMA and bus timing are separate;
// no cartridge patches or microcode substitutions are used.
class RspCore {
    using U=uint32_t;
    using S=int64_t;
    using H=uint16_t;
    using Vec=std::array<H,8>;
    std::array<U,32> gpr_{};
    std::array<Vec,32> vr_{};
    // Valid bits are [47:0]; unsigned storage gives defined modular arithmetic.
#ifdef FRESH64_RSP_SIMD
    // Store the 48-bit accumulator in the three planes read by VSAR.
    using Quad = uint16_t __attribute__((vector_size(16)));
    Quad accLo_{},accMid_{},accHi_{};
#else
    std::array<uint64_t,8> acc_{};
#endif
    H vco_=0,vcc_=0;
    uint8_t vce_=0;
    H dividerIn_=0,dividerOut_=0;
    bool doubleDivider_=false;
    bool pending_=false;
    U pendingPc_=0;
    static constexpr uint64_t Mask=(uint64_t{1}<<48)-1;
    static constexpr S sx(U x,unsigned bits){
        const U mask=bits==32?0xffffffffu:(U{1}<<bits)-1;
        x&=mask;
        return S(x)-((x>>(bits-1))?(S{1}<<bits):0);
    }
    static constexpr U sar(U x,unsigned n){
        return n?((x>>n)|((x&0x80000000u)?(0xffffffffu<<(32-n)):0u)):x;
    }
    static constexpr H sat(S a){return H(a<-32768?-32768:a>32767?32767:a);}
    static constexpr S floorShift(S a,unsigned n){
        const S d=S{1}<<n;
        return a/d-(a%d<0);
    }
#ifdef FRESH64_RSP_SIMD
    uint64_t rawAcc(unsigned i)const{
        return accLo_[i]|(uint64_t(accMid_[i])<<16)|(uint64_t(accHi_[i])<<32);
    }
    S accumulator(unsigned i)const{
        return S(rawAcc(i))-((accHi_[i]>>15)?(S{1}<<48):0);
    }
    void setAcc(unsigned i,S v){
        const auto u=uint64_t(v);accLo_[i]=H(u);accMid_[i]=H(u>>16);accHi_[i]=H(u>>32);
    }
    void setLow(unsigned i,H v){accLo_[i]=v;}
#else
    uint64_t rawAcc(unsigned i)const{return acc_[i];}
    S accumulator(unsigned lane) const {
        return S(acc_[lane])-((acc_[lane]>>47)?(S{1}<<48):0);
    }
    void setAcc(unsigned lane,S a){acc_[lane]=uint64_t(a)&Mask;}
    void setLow(unsigned lane,H a){acc_[lane]=(acc_[lane]&~uint64_t{65535})|a;}
#endif
    static constexpr unsigned sel(unsigned e,unsigned lane){
        return e>=8?e&7:e>=4?(lane&4)|(e&3):e>=2?(lane&6)|(e&1):lane;
    }
    static unsigned byte(const Vec& v,unsigned pos){return (v[pos>>1]>>((pos&1)?0:8))&255;}
    static void byte(Vec& v,unsigned pos,unsigned value){
        auto& lane=v[pos>>1];
        lane=H((pos&1)?((lane&0xff00u)|(value&255)):((lane&255)|((value&255)<<8)));
    }
    H control(unsigned d) const {
        switch(d&3){case 0:return vco_;case 1:return vcc_;default:return vce_;}
    }
    void control(unsigned d,H value) {
        switch(d&3){case 0:vco_=value;break;case 1:vcc_=value;break;default:vce_=uint8_t(value);break;}
    }
    static U load(const Sp& sp,U a,unsigned n){
#if !defined(FRESH64_REFERENCE_SP) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        const unsigned offset=a&0xfff;
        if(n==4&&offset<=4092){U result;std::memcpy(&result,sp.dmem.data()+offset,4);return __builtin_bswap32(result);}
        if(n==2&&offset<=4094){H result;std::memcpy(&result,sp.dmem.data()+offset,2);return __builtin_bswap16(result);}
#endif
        U value=0;
        for(unsigned i=0;i<n;++i)value=(value<<8)|sp.dmem[(a+i)&0xfff];
        return value;
    }
    static void store(Sp& sp,U a,unsigned n,U value){
#if !defined(FRESH64_REFERENCE_SP) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        const unsigned offset=a&0xfff;
        if(n==4&&offset<=4092){const U v=__builtin_bswap32(value);std::memcpy(sp.dmem.data()+offset,&v,4);return;}
        if(n==2&&offset<=4094){const H v=__builtin_bswap16(H(value));std::memcpy(sp.dmem.data()+offset,&v,2);return;}
#endif
        for(unsigned i=0;i<n;++i)sp.dmem[(a+i)&0xfff]=uint8_t(value>>(8*(n-1-i)));
    }
    void vectorMem(Sp& sp,U op,bool writing){
        const unsigned base=(op>>21)&31,vt=(op>>16)&31,kind=(op>>11)&31,e=(op>>7)&15;
        if(kind<=5){
            const unsigned stride=1u<<std::min(kind,4u);
            U address=gpr_[base]+U(sx(op,7)*stride);
            unsigned first=e,n=stride;
            if(kind==4)n=16-(address&15);
            if(kind==5){
                n=address&15;
                if(!writing)n=n>e?n-e:0;
                first=writing?e+16-n:16-n;
                address&=~15u;
            }else if(!writing)n=std::min(n,16-e);
#ifndef FRESH64_REFERENCE_SP
            // Aligned LQV/SQV and LDV/SDV can exchange full halfwords.
            const unsigned off=address&4095;
            if((n==16||n==8)&&!(first&1)&&first+n<=16&&off+n<=4096){
                auto* data=sp.dmem.data()+off;
                auto* lanes=vr_[vt].data()+first/2;
#if defined(FRESH64_RSP_SIMD) && defined(__aarch64__)
                if(n==16){
                    if(writing)vst1q_u8(data,vrev16q_u8(vreinterpretq_u8_u16(vld1q_u16(lanes))));
                    else vst1q_u16(lanes,vreinterpretq_u16_u8(vrev16q_u8(vld1q_u8(data))));
                }else{
                    if(writing)vst1_u8(data,vrev16_u8(vreinterpret_u8_u16(vld1_u16(lanes))));
                    else vst1_u16(lanes,vreinterpret_u16_u8(vrev16_u8(vld1_u8(data))));
                }
#else
                if(writing){
                    for(unsigned i=0;i<n/2;++i){data[i*2]=uint8_t(lanes[i]>>8);data[i*2+1]=uint8_t(lanes[i]);}
                }else{
                    for(unsigned i=0;i<n/2;++i)lanes[i]=H((U(data[i*2])<<8)|data[i*2+1]);
                }
#endif
                return;
            }
#endif
            for(unsigned i=0;i<n;++i){
                auto& mem=sp.dmem[(address+i)&0xfff];
                const unsigned pos=(first+i)&15;
                if(writing)mem=uint8_t(byte(vr_[vt],pos));else byte(vr_[vt],pos,mem);
            }
            return;
        }
        if(kind>11)throw std::runtime_error("Unsupported RSP vector memory encoding");
        const U a=gpr_[base]+U(sx(op,7)*(kind<8?8:16));
        const U aligned=a&~7u,phase=a&7u;
        const auto get=[&](unsigned index){return sp.dmem[(aligned+(index&15u))&0xfff];};
        const auto put=[&](unsigned index,unsigned value){sp.dmem[(aligned+(index&15u))&0xfff]=uint8_t(value);};
        if(!writing){
            switch(kind){
            case 6:case 7:case 8:
                for(unsigned i=0;i<8;++i)
                    vr_[vt][i]=H(U(get(phase-e+i*(kind==8?2u:1u)))<<(kind==6?8:7));
                return;
            case 9:{
                Vec temporary{};
                const unsigned pattern[]{0,4,8,12,8,12,0,4};
                for(unsigned i=0;i<8;++i)
                    temporary[i]=H(U(get(i?phase-e+pattern[i]:phase+e))<<7);
                for(unsigned j=e;j<std::min(e+8,16u);++j)byte(vr_[vt],j,byte(temporary,j));
                return;
            }
            case 10:return; // LWV is inert on tested retail RSPs.
            case 11:
                for(unsigned i=0;i<8;++i){
                    auto& v=vr_[(vt&24u)|((e/2+i)&7)];
                    const unsigned offset=(a&8u)+e+2*i;
                    v[i]=H((get(offset)<<8)|get(offset+1));
                }
                return;
            }
        }else{
            switch(kind){
            case 6:case 7:
                for(unsigned i=0;i<8;++i){
                    const unsigned pos=e+i;
                    const unsigned shift=((pos&8u)!=0)==(kind==7)?8:7;
                    sp.dmem[(a+i)&0xfff]=uint8_t(vr_[vt][pos&7]>>shift);
                }
                return;
            case 8:
                for(unsigned i=0;i<8;++i){
                    const unsigned pos=(e+2*i)&15;
                    const unsigned h=(byte(vr_[vt],pos)<<8)|byte(vr_[vt],(pos+1)&15);
                    put(phase+2*i,h>>7);
                }
                return;
            case 9:{
                // SFV maps the element immediate to one of eight observed
                // lane rotations; other encodings store zero.
                constexpr int lanes[]{0,6,-1,-1,1,7,-1,-1,4,-1,-1,3,5,-1,-1,0};
                const int start=lanes[e];
                for(unsigned i=0;i<4;++i){
                    const unsigned lane=(unsigned(start)&4)|((unsigned(start)+i)&3);
                    put(phase+4*i,start<0?0:vr_[vt][lane]>>7);
                }
                return;
            }
            case 10:
                for(unsigned i=0;i<16;++i)put(phase+i,byte(vr_[vt],(e+i)&15));
                return;
            case 11:
                for(unsigned i=0;i<16;++i){
                    const unsigned reg=(vt&24u)|((i/2+e/2-aligned/2)&7u);
                    put(phase+i,byte(vr_[reg],(i+aligned)&15));
                }
                return;
            }
        }
        throw std::runtime_error("Unsupported RSP vector memory instruction");
    }
    static U divisionApprox(U input,bool root){
        if(!input)return 0x7fffffffu;
        if(input==0xffff8000u)return 0xffff0000u;
        const bool negative=(input>>31)!=0;
        const U absolute=negative?(input>0xffff8000u?0u-input:~input):input;
        const unsigned z=unsigned(__builtin_clz(absolute));
        const U fraction=(absolute<<z)&0x7fffffffu;
        // Integer mantissa ROMs, generated from the measured lookup curve
        // once; no host floating-point or square-root differences.
        static constexpr auto recip=[]{
            std::array<H,512> table{};table[0]=0xffff;
            for(unsigned i=1;i<512;++i)table[i]=H(((uint64_t{1}<<34)/(i+512)+1)/256);
            return table;
        }();
        static constexpr auto rsqrt=[]{
            std::array<H,512> table{};
            for(unsigned i=0;i<512;++i){
                const uint64_t divisor=i<256?256+i:512+2*(i-256);
                unsigned lo=1u<<17,hi=1u<<18;
                while(hi-lo>1){
                    const uint64_t mid=(lo+hi)/2;
                    if(divisor*mid*mid<(uint64_t{1}<<44))lo=unsigned(mid);else hi=unsigned(mid);
                }
                table[i]=H(lo/2);
            }
            return table;
        }();
        const auto mantissa=root?rsqrt[(fraction>>23)|(((z+1)&1u)<<8)]:recip[fraction>>22];
        const unsigned shift=root?(31-z)/2:31-z;
        const U mag=((65536u|mantissa)<<14)>>shift;
        return negative?~mag:mag;
    }
    void divide(unsigned fn,unsigned vs,unsigned vt,unsigned vd,unsigned e){
        const auto other=vr_[vt];
        for(unsigned i=0;i<8;++i)setLow(i,other[sel(e,i)]);
        const H element=other[e&7];
        const unsigned de=vs&7;
        if(fn==0x32 || fn==0x36){
            // The high form returns the previous output and latches input.
            vr_[vd][de]=dividerOut_;dividerIn_=element;doubleDivider_=true;return;
        }
        const bool low=fn==0x31 || fn==0x35;
        const U input=low && doubleDivider_ ? (U(dividerIn_)<<16)|element : U(sx(element,16));
        const U result=divisionApprox(input,fn>=0x34);
        dividerOut_=H(result>>16);vr_[vd][de]=H(result);doubleDivider_=false;
    }
#ifdef FRESH64_RSP_SIMD
    static Quad lanes(const Vec& v){Quad out;std::memcpy(&out,v.data(),16);return out;}
    static void putLanes(Vec& v,Quad value){std::memcpy(v.data(),&value,16);}
    static Quad selected(const Vec& v,unsigned e){
        if(e<2)return lanes(v);
        if(e>=8)return Quad{}+v[e&7];
        const Quad x=lanes(v);
        switch(e){
        case 2:return __builtin_shufflevector(x,x,0,0,2,2,4,4,6,6);
        case 3:return __builtin_shufflevector(x,x,1,1,3,3,5,5,7,7);
        case 4:return __builtin_shufflevector(x,x,0,0,0,0,4,4,4,4);
        case 5:return __builtin_shufflevector(x,x,1,1,1,1,5,5,5,5);
        case 6:return __builtin_shufflevector(x,x,2,2,2,2,6,6,6,6);
        default:return __builtin_shufflevector(x,x,3,3,3,3,7,7,7,7);
        }
    }
    static Quad highProduct(Quad a,Quad b){
#if defined(__aarch64__)
        const auto low=vmull_u16(vget_low_u16(a),vget_low_u16(b));
        const auto high=vmull_high_u16(a,b);
        return vuzp2q_u16(vreinterpretq_u16_u32(low),vreinterpretq_u16_u32(high));
#else
        return (Quad)_mm_mulhi_epu16((__m128i)a,(__m128i)b);
#endif
    }
#if defined(__aarch64__)
    static std::pair<Quad,Quad> fullProduct(Quad a,Quad b){
        const auto first=vmull_u16(vget_low_u16(a),vget_low_u16(b));
        const auto second=vmull_high_u16(a,b);
        const auto lo=vreinterpretq_u16_u32(first),hi=vreinterpretq_u16_u32(second);
        return {vuzp1q_u16(lo,hi),vuzp2q_u16(lo,hi)};
    }
#endif
    static std::pair<Quad,Quad> signedProduct(Quad a,Quad b){
#if defined(__aarch64__)
        const auto x=vreinterpretq_s16_u16(a),y=vreinterpretq_s16_u16(b);
        const auto first=vmull_s16(vget_low_s16(x),vget_low_s16(y));
        const auto second=vmull_high_s16(x,y);
        const auto lo=vreinterpretq_u16_s32(first),hi=vreinterpretq_u16_s32(second);
        return {vuzp1q_u16(lo,hi),vuzp2q_u16(lo,hi)};
#else
        return {a*b,(Quad)_mm_mulhi_epi16((__m128i)a,(__m128i)b)};
#endif
    }
    static Quad signMask(Quad a){return -(a>>15);}
    static Quad choose(Quad mask,Quad yes,Quad no){return (yes&mask)|(no&~mask);}
    static Quad one(H v){return Quad{}+v;}
    template<unsigned Fn> void multiplyPacked(unsigned vs,unsigned vt,unsigned vd,unsigned e){
        const Quad a=lanes(vr_[vs]),b=selected(vr_[vt],e);
        Quad lo,mid,hi{};
        constexpr unsigned kind=Fn&7;
        if constexpr(kind==7||kind<4){
            // Signed-by-signed VMADH and fractional ops can widen directly,
            // with no per-operand sign fixups.
            const auto product=signedProduct(a,b);
            lo=product.first;mid=product.second;
        }else{
#if defined(__aarch64__)
            // Widen once and deinterleave both halves for mixed-sign VMADN
            // and VMADM. VMUDL/VMADL need only the high half.
            if constexpr(kind!=4){
                const auto product=fullProduct(a,b);
                lo=product.first;mid=product.second;
            }else
#endif
            {lo=a*b;mid=highProduct(a,b);}
            if constexpr(kind==5)mid-=signMask(a)&b;
            if constexpr(kind==6)mid-=signMask(b)&a;
        }
        if constexpr(kind==4){lo=mid;mid=Quad{};}
        else if constexpr(kind==7){hi=mid;mid=lo;lo=Quad{};}
        else if constexpr(kind==5||kind==6)hi=signMask(mid);
        else{
            // Fractional multiply doubles the product. VMULF/U alone add
            // 0x8000. Preserve the 33rd bit and a carry across zero.
            hi=signMask(mid);
            const Quad carry=lo>>15;
            mid=(mid<<1)+carry;
            lo<<=1;
            if constexpr(Fn<2){
                mid+=lo>>15;
                lo^=one(0x8000);
                hi&=~(Quad)(mid==Quad{});
            }
        }
        if constexpr(Fn>=8){
            const Quad l=lo+accLo_,m=mid+accMid_;
            const Quad borrow=(Quad)(l<lo);
            hi+=accHi_-(Quad)(m<mid)-(borrow&(Quad)(m==one(65535)));
            mid=m-borrow;lo=l;
        }
        accLo_=lo;accMid_=mid;accHi_=hi;
        Quad out;
        const Quad fits=(Quad)(hi==signMask(mid)),negative=signMask(hi);
        if constexpr(Fn==4||Fn==6)out=lo;
        else if constexpr(Fn==12||Fn==14)out=choose(fits,lo,~negative);
        else if constexpr(Fn==1||Fn==9)out=choose(fits,mid,one(65535))&~negative;
        else out=choose(fits,mid,negative^one(32767));
        putLanes(vr_[vd],out);
    }
    void binaryPacked(unsigned fn,unsigned vs,unsigned vt,unsigned vd,unsigned e){
        const Quad a=lanes(vr_[vs]),b=selected(vr_[vt],e);
        Quad value;
        switch(fn){
        case 0x10:case 0x11:{
            const Quad bits={1,2,4,8,16,32,64,128};
            const Quad carry=(Quad)((bits&one(vco_))!=Quad{});
            const Quad sum=fn==0x10?a+b-carry:a-b+carry;
            const Quad same=fn==0x10?~(a^b):(a^b);
            const Quad overflow=signMask(same&(a^sum));
            putLanes(vr_[vd],choose(overflow,signMask(a)^one(32767),sum));
            accLo_=sum;vco_=0;return;
        }
        case 0x28:value=a&b;break;
        case 0x29:value=~(a&b);break;
        case 0x2a:value=a|b;break;
        case 0x2b:value=~(a|b);break;
        case 0x2c:value=a^b;break;
        default:value=~(a^b);break;
        }
        putLanes(vr_[vd],value);accLo_=value;
    }
#endif
    // Decode VMUL / VMAC once per vector so the eight lanes execute
    // the same arithmetic without an opcode switch inside the loop.
    void multiply(unsigned fn,unsigned vs,unsigned vt,unsigned vd,unsigned e){
#ifndef FRESH64_REFERENCE_SP
        switch(fn){
            case 0:return multiplyLanes<0>(fn,vs,vt,vd,e);
            case 1:return multiplyLanes<1>(fn,vs,vt,vd,e);
            case 2:return multiplyLanes<2>(fn,vs,vt,vd,e);
            case 3:return multiplyLanes<3>(fn,vs,vt,vd,e);
            case 4:return multiplyLanes<4>(fn,vs,vt,vd,e);
            case 5:return multiplyLanes<5>(fn,vs,vt,vd,e);
            case 6:return multiplyLanes<6>(fn,vs,vt,vd,e);
            case 7:return multiplyLanes<7>(fn,vs,vt,vd,e);
            case 8:return multiplyLanes<8>(fn,vs,vt,vd,e);
            case 9:return multiplyLanes<9>(fn,vs,vt,vd,e);
            case 10:return multiplyLanes<10>(fn,vs,vt,vd,e);
            case 11:return multiplyLanes<11>(fn,vs,vt,vd,e);
            case 12:return multiplyLanes<12>(fn,vs,vt,vd,e);
            case 13:return multiplyLanes<13>(fn,vs,vt,vd,e);
            case 14:return multiplyLanes<14>(fn,vs,vt,vd,e);
            case 15:return multiplyLanes<15>(fn,vs,vt,vd,e);
        }
#else
        multiplyLanes<16>(fn,vs,vt,vd,e);
#endif
    }
    template<unsigned Opcode>
    void multiplyLanes(unsigned runtimeFn,unsigned vs,unsigned vt,unsigned vd,unsigned e){
#ifdef FRESH64_RSP_SIMD
        if constexpr(Opcode!=2&&Opcode!=3&&Opcode!=10&&Opcode!=11)
            return multiplyPacked<Opcode>(vs,vt,vd,e);
#endif
        const unsigned fn=Opcode<16?Opcode:runtimeFn;
        const auto src=vr_[vs],other=vr_[vt];
        Vec out{};
        for(unsigned i=0;i<8;++i){
            const U u=src[i],v=other[sel(e,i)];
            const S s=sx(u,16),t=sx(v,16);
            S next=0;
            switch(fn){
            case 0:case 1:next=s*t*2+32768;break;
            case 2:case 10:{
                next=accumulator(i);
                if((fn==2 && next>=0)||(fn==10 && next<0))next+=t*((vs&1)?65536:1);
                break;
            }
            case 3:next=(s*t+(s*t<0?31:0))*65536;break;
            case 4:case 12:next=S((u*v)>>16);break;
            case 5:case 13:next=s*v;break;
            case 6:case 14:next=u*t;break;
            case 7:case 15:next=s*t*65536;break;
            case 8:case 9:next=s*t*2;break;
            case 11:{
                next=accumulator(i);
                const S upper=floorShift(next,16);
                if((U(upper)&32u)==0){
                    if(upper<0)next+=S{32}*65536;
                    else if(upper>=32)next-=S{32}*65536;
                }
                break;
            }
            default:break;
            }
            if(fn==8 || fn==9 || fn>=12)next+=accumulator(i);
            setAcc(i,next);
#ifdef FRESH64_REFERENCE_SP
            const S mid=floorShift(accumulator(i),16);
#else
            // Dropping the bottom 16 bits leaves a signed 32-bit value,
            // including the wrap and carry at bit 47.
            const S mid=sx(U(rawAcc(i)>>16),32);
#endif
            const H lo=H(rawAcc(i));
            if(fn==1 || fn==9)out[i]=H(mid<0?0:mid>32767?65535:mid);
            else if(fn==3 || fn==11)out[i]=H(sat(floorShift(accumulator(i),17))&0xfff0u);
            else if(fn==4 || fn==6)out[i]=lo;
            else if(fn==12 || fn==14)out[i]=H(mid<-32768?0:mid>32767?65535:lo);
            else out[i]=sat(mid);
        }
        vr_[vd]=out;
    }
#ifndef FRESH64_REFERENCE_SP
    template<bool subtract>
    void addVector(unsigned vs,unsigned vt,unsigned vd,unsigned e){
        const auto src=vr_[vs],other=vr_[vt];
        Vec result{};
        for(unsigned i=0;i<8;++i){
            const auto x=sx(src[i],16),y=sx(other[sel(e,i)],16);
            const S value=subtract?x-y-((vco_>>i)&1):x+y+((vco_>>i)&1);
            setLow(i,H(value));result[i]=sat(value);
        }
        vr_[vd]=result;vco_=0;
    }
#endif
    void operate(U op){
        const unsigned e=(op>>21)&15,vt=(op>>16)&31,vs=(op>>11)&31,vd=(op>>6)&31,fn=op&63;
        if(fn<16){multiply(fn,vs,vt,vd,e);return;}
#ifdef FRESH64_RSP_SIMD
        if(fn==0x10||fn==0x11||(fn>=0x28&&fn<=0x2d))return binaryPacked(fn,vs,vt,vd,e);
#endif
#ifndef FRESH64_REFERENCE_SP
        if(fn==0x10)return addVector<false>(vs,vt,vd,e);
        if(fn==0x11)return addVector<true>(vs,vt,vd,e);
#endif
        if(fn==0x37 || fn==0x3f)return; // VNOP / VNULL
        if(fn>=0x30 && fn<=0x36 && fn!=0x33){divide(fn,vs,vt,vd,e);return;}
        const auto src=vr_[vs],other=vr_[vt];
        if(fn==0x33){ // VMOV selects one lane; the broadcast also reaches ACC_LO.
            for(unsigned i=0;i<8;++i)setLow(i,other[sel(e,i)]);
            const unsigned de=vs&7;
            vr_[vd][de]=other[sel(e,de)];return;
        }
        Vec out{};
        H carry=0,compare=0;
        uint8_t extension=0;
        for(unsigned i=0;i<8;++i){
            const H a=src[i],b=other[sel(e,i)],lo=H(1u<<i),hi=H(1u<<(8+i));
            const S s=sx(a,16),t=sx(b,16);
            const bool oldLo=vco_&lo,oldHi=vco_&hi;
            S value=0;
            switch(fn){
            case 0x10:value=s+t+oldLo;out[i]=sat(value);break;
            case 0x11:value=s-t-oldLo;out[i]=sat(value);break;
            case 0x13:value=s<0?-t:s>0?t:0;out[i]=sat(value);break;
            case 0x14:value=U(a)+b;out[i]=H(value);if(value>65535)carry|=lo;break;
            case 0x15:value=S(a)-b;out[i]=H(value);if(a<b)carry|=lo;if(a!=b)carry|=hi;break;
            case 0x1d:out[i]=e>=8 && e<=10?H(rawAcc(i)>>(16*(10-e))):0;continue;
            case 0x20:case 0x21:case 0x22:case 0x23:{
                const bool useS=fn==0x20?(s<t || (s==t && oldLo && oldHi)):
                    fn==0x21?(s==t && !oldHi):fn==0x22?(s!=t || oldHi):
                    (s>t || (s==t && !(oldLo && oldHi)));
                if(useS)compare|=lo;
                out[i]=fn==0x21?b:fn==0x22?a:useS?a:b;value=out[i];break;
            }
            case 0x24:{ // VCL consumes VCH's signs, carry and extension state.
                bool l=vcc_&lo,h=vcc_&hi;
                if(!oldHi){
                    if(oldLo){
                        const U sum=U(a)+b;
                        l=(vce_&lo)?(sum<=65535 || H(sum)==0):sum==0;
                    }else h=a>=b;
                }
                if(l)compare|=lo;
                if(h)compare|=hi;
                out[i]=oldLo?(l?H(-t):a):(h?b:a);value=out[i];break;
            }
            case 0x25:{
                const bool neg=(a^b)&0x8000u;
                const S difference=neg?s+t:s-t;
                if(neg)carry|=lo;
                if(difference && (!neg || difference!=-1))carry|=hi;
                if(neg && difference==-1)extension|=uint8_t(lo);
                if(neg?difference<=0:t<0)compare|=lo;
                if(neg?t<0:difference>=0)compare|=hi;
                out[i]=neg?(difference<=0?H(-t):a):(difference>=0?b:a);
                value=out[i];break;
            }
            case 0x26:{
                const bool neg=(a^b)&0x8000u;
                const bool l=neg?s+t+1<=0:t<0,h=neg?t<0:s>=t;
                if(l)compare|=lo;
                if(h)compare|=hi;
                out[i]=neg?(l?H(~b):a):(h?b:a);value=out[i];break;
            }
            case 0x27:out[i]=(vcc_&lo)?a:b;value=out[i];break;
            case 0x28:out[i]=H(a&b);value=out[i];break;
            case 0x29:out[i]=H(~(a&b));value=out[i];break;
            case 0x2a:out[i]=H(a|b);value=out[i];break;
            case 0x2b:out[i]=H(~(a|b));value=out[i];break;
            case 0x2c:out[i]=H(a^b);value=out[i];break;
            case 0x2d:out[i]=H(~(a^b));value=out[i];break;
            case 0x12:case 0x16:case 0x17:case 0x18:case 0x19:case 0x1a:case 0x1b:case 0x1c:
            case 0x1e:case 0x1f:case 0x2e:case 0x2f:case 0x38:case 0x39:case 0x3a:
            case 0x3b:case 0x3c:case 0x3d:case 0x3e:
                value=s+t;out[i]=0;break; // observed VZERO encodings
            default:throw std::runtime_error("Unsupported RSP vector arithmetic instruction");
            }
            setLow(i,H(value));
        }
        if(fn==0x10 || fn==0x11 || fn==0x27)vco_=0;
        if(fn==0x14 || fn==0x15)vco_=carry;
        if(fn>=0x20 && fn<=0x26){
            vcc_=compare;vco_=fn==0x25?carry:0;
            if(fn>=0x24)vce_=fn==0x25?extension:0;
        }
        vr_[vd]=out;
    }
public:
    // CPU native blocks access only GPRs and guarded RDRAM. SP can
    // execute an independent straight-line sequence in its private memory
    // over the same cycles. End before COP0/BREAK or an unknown branch
    // successor; never speculate across a pending branch delay slot.
    unsigned independentPrefix(const Sp& sp,unsigned limit)const{
        if(pending_||sp.halted()||sp.singleStep())return 0;
        unsigned pc=sp.readPc(),n=0;
        while(n<limit){
            const auto op=sp.readMem(Sp::BankSize+pc,4);
            const unsigned p=op>>26,fn=op&63;
            if(p==16||(p==0&&fn==13))break;
            ++n;
            if((p>=1&&p<=7)||(p==0&&(fn==8||fn==9)))break;
            pc=(pc+4)&0xffc;
        }
        return n;
    }
    void pcWritten(){pending_=false;}
    U reg(unsigned i) const {return gpr_.at(i);}
    H lane(unsigned v,unsigned i) const {return vr_.at(v).at(i);}
    unsigned instructions=0;
    template<class DpRead,class DpWrite>
    void step(Sp& sp,DpRead&& dpRead,DpWrite&& dpWrite){
        if(sp.halted())return;
        stepFetched(sp,sp.instruction(),dpRead,dpWrite);
    }
    // Idle dispatch has already checked halt and examined this IMEM word
    // to stop before SP control transfers. No DMA can run between the two.
    template<class DpRead,class DpWrite>
    void stepFetched(Sp& sp,U op,DpRead&& dpRead,DpWrite&& dpWrite){
        const auto pc=sp.readPc();
        const unsigned p=op>>26,a=(op>>21)&31,b=(op>>16)&31,d=(op>>11)&31,q=(op>>6)&31;
        const U x=gpr_[a],y=gpr_[b],addr=x+U(sx(op,16));
        const U advance=pending_?pendingPc_:pc+4;
        bool branch=false;
        U branchPc=0;
        const auto jump=[&](U dst){branch=true;branchPc=dst;};
        const auto cond=[&](bool yes){if(yes)jump(pc+4+U(sx(op,16)*4));};
        switch(p){
        case 0:
            switch(op&63){
            case 0:gpr_[d]=y<<q;break;
            case 2:gpr_[d]=y>>q;break;
            case 3:gpr_[d]=sar(y,q);break;
            case 4:gpr_[d]=y<<(x&31);break;
            case 6:gpr_[d]=y>>(x&31);break;
            case 7:gpr_[d]=sar(y,x&31);break;
            case 8:jump(x);break;
            case 9:gpr_[d]=(pc+8)&0xfff;jump(x);break;
            case 13:sp.onBreak();break;
            case 32:case 33:gpr_[d]=x+y;break;
            case 34:case 35:gpr_[d]=x-y;break;
            case 36:gpr_[d]=x&y;break;
            case 37:gpr_[d]=x|y;break;
            case 38:gpr_[d]=x^y;break;
            case 39:gpr_[d]=~(x|y);break;
            case 42:gpr_[d]=sx(x,32)<sx(y,32);break;
            case 43:gpr_[d]=x<y;break;
            default:throw std::runtime_error("Unsupported RSP SPECIAL instruction");
            }
            break;
        case 1:
            if(b==16 || b==17)gpr_[31]=(pc+8)&0xfff;
            else if(b>1)throw std::runtime_error("Unsupported RSP REGIMM instruction");
            cond((sx(x,32)<0)==((b&1)==0));break;
        case 2:case 3:if(p==3)gpr_[31]=(pc+8)&0xfff;jump(op<<2);break;
        case 4:cond(x==y);break;
        case 5:cond(x!=y);break;
        case 6:cond(sx(x,32)<=0);break;
        case 7:cond(sx(x,32)>0);break;
        case 8:case 9:gpr_[b]=addr;break; // RSP has no integer overflow exception.
        case 10:gpr_[b]=sx(x,32)<sx(op,16);break;
        case 11:gpr_[b]=x<U(sx(op,16));break;
        case 12:gpr_[b]=x&(op&65535u);break;
        case 13:gpr_[b]=x|(op&65535u);break;
        case 14:gpr_[b]=x^(op&65535u);break;
        case 15:gpr_[b]=op<<16;break;
        case 16:
            if(d>=16)throw std::runtime_error("Unsupported RSP COP0 register");
            if(a==0)gpr_[b]=d<8?sp.readReg(d):dpRead(d-8);
            else if(a==4){if(d<8)sp.writeReg(d,y);else dpWrite(d-8,y);}
            else throw std::runtime_error("Unsupported RSP COP0 instruction");
            break;
        case 18:
            if(a>=16){operate(op);break;}
            switch(a){
            case 0:{const unsigned e=(op>>7)&15;
                gpr_[b]=U(sx((byte(vr_[d],e)<<8)|byte(vr_[d],(e+1)&15),16));break;}
            case 2:gpr_[b]=U(sx(control(d),16));break;
            case 4:{const unsigned e=(op>>7)&15;
                byte(vr_[d],e,y>>8);if(e<15)byte(vr_[d],e+1,y);break;}
            case 6:control(d,H(y));break;
            default:throw std::runtime_error("Unsupported RSP COP2 transfer");
            }
            break;
        case 32:gpr_[b]=U(sx(load(sp,addr,1),8));break;
        case 33:gpr_[b]=U(sx(load(sp,addr,2),16));break;
        case 35:case 39:gpr_[b]=load(sp,addr,4);break;
        case 36:gpr_[b]=load(sp,addr,1);break;
        case 37:gpr_[b]=load(sp,addr,2);break;
        case 40:store(sp,addr,1,y);break;
        case 41:store(sp,addr,2,y);break;
        case 43:store(sp,addr,4,y);break;
        case 50:case 58:vectorMem(sp,op,p==58);break;
        default:throw std::runtime_error("Unsupported RSP scalar instruction");
        }
        gpr_[0]=0;
        sp.writePc(advance);
        pending_=branch;pendingPc_=branchPc;
        ++instructions;
        sp.onInstructionComplete();
    }
};
}
