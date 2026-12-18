#include "rsp_core.hpp"
#include <array>
#include <iostream>
#include <stdexcept>

using U=uint32_t;
using H=uint16_t;
using V=std::array<H,8>;
using fresh64::Sp;
using fresh64::RspCore;
static void require(bool yes,const char* msg){if(!yes)throw std::runtime_error(msg);}
static constexpr U imm(unsigned p,unsigned a,unsigned b,unsigned value){
    return (U(p)<<26)|(a<<21)|(b<<16)|(value&65535u);
}
static constexpr U move(unsigned p,unsigned a,unsigned b,unsigned d,unsigned e=0){
    return (U(p)<<26)|(a<<21)|(b<<16)|(d<<11)|(e<<7);
}
static constexpr U mem(bool st,unsigned kind,unsigned vt,unsigned base,unsigned offset,unsigned e=0){
    return (U(st?58:50)<<26)|(base<<21)|(vt<<16)|(kind<<11)|(e<<7)|(offset&127);
}
static constexpr U vec(unsigned op,unsigned vd,unsigned vs,unsigned vt,unsigned e=0){
    return (18u<<26)|0x02000000u|(e<<21)|(vt<<16)|(vs<<11)|(vd<<6)|op;
}
struct Test {
    Sp sp;
    RspCore rsp;
    unsigned location=0;
    std::array<U,8> dp{};
    void emit(U word){sp.writeMem(4096+location,word,4);location=(location+4)&4095;}
    void start(unsigned pc=0){sp.writePc(pc);rsp.pcWritten();sp.writeReg(4,0x105);}
    void run(unsigned n=256) {
        for(unsigned i=0;i<n && !sp.halted();++i)
            rsp.step(sp,[&](unsigned d){return dp.at(d);},[&](unsigned d,U x){dp.at(d)=x;});
        require(sp.halted(),"RSP program did not halt before timeout");
    }
    void data(unsigned a,const V& x){for(unsigned i=0;i<8;++i)sp.writeMem(a+i*2,x[i],2);}
    void compare(unsigned vr,const V& x,const char* why){
        for(unsigned i=0;i<8;++i)require(rsp.lane(vr,i)==x[i],why);
    }
};

static void scalar(){
    Test t;
    t.emit(imm(9,0,1,0xffe));       // DMEM address wraps at 0x1000
    t.emit(imm(15,0,2,0x9876));
    t.emit(imm(13,2,2,0x5432));
    t.emit(imm(43,1,2,0));
    t.emit(imm(35,1,3,0));
    t.emit(imm(4,2,3,2));           // branch to index 8
    t.emit(imm(9,0,4,7));           // delay slot executes
    t.emit(imm(9,0,4,9));           // skipped
    t.emit(0x0c00000du);           // call index 13
    t.emit(imm(9,4,4,1));           // branch delay
    t.emit(move(16,4,4,8));         // DP write
    t.emit(move(16,0,6,8));         // DP read
    t.emit(13);
    t.emit(0x03e00008u);            // return
    t.emit(imm(9,4,4,2));           // return delay
    t.start();t.run();
    require(t.rsp.reg(3)==0x98765432 && t.sp.dmem[0xffe]==0x98 && t.sp.dmem[1]==0x32,
            "Unaligned DMEM wrap or guest byte order");
    require(t.rsp.reg(31)==40 && t.dp[0]==10 && t.rsp.reg(6)==10,"Branch delay, link or shared COP0 bus");
    require(t.sp.interrupt(),"BREAK must raise IRQ when enabled");
    Test w;
    w.location=4092;w.emit(imm(9,0,13,1));w.emit(imm(9,13,13,2));w.emit(13);
    w.start(4092);w.run();
    require(w.rsp.reg(13)==3 && w.sp.readPc()==8,"12-bit IMEM PC wrap");
    // Hardware-observed BREAK behavior inside taken/not-taken delay slots.
    for(unsigned opcode:{4u,5u}){
        Test delay;
        delay.emit(imm(opcode,0,0,6));delay.emit(13);
        delay.start();delay.run();
        require(delay.sp.readPc()==(opcode==4?0x1cu:8u),"BREAK stopped at wrong delay-slot successor");
    }
}

static void arithmetic(){
    Test t;
    t.data(0,{0xffff,0x7fff,0x8000,0x4000,0xc000,0x8000,7,8});
    t.data(16,{1,1,0x8000,0x4000,0x4000,0x7fff,9,10});
    t.emit(mem(false,4,1,0,0));t.emit(mem(false,4,2,0,1));
    t.emit(vec(0x14,3,1,2));                        // VADDC, carries in lanes 0, 2 and 4
    t.emit(move(18,2,4,0));                         // CFC2 VCO
    t.emit(vec(0x10,4,1,2));                        // VADD saturates, consumes carries
    t.emit(move(18,2,5,0));
    t.emit(vec(0x1d,5,0,0,10));                    // capture unclamped accumulator low
    t.emit(vec(0x00,6,1,2));                        // rounded signed Q15 multiply
    t.emit(vec(0x1d,7,0,0,9));
    t.emit(vec(0x1d,8,0,0,10));
    t.emit(vec(0x2c,9,1,2,8));                     // broadcast first lane
    t.emit(vec(0x21,10,1,2));                       // VEQ always copies VT
    t.emit(vec(0x22,11,1,2));                       // VNE always copies VS
    t.emit(vec(0x27,12,1,2));                       // merge by prior compare flags
    t.emit(13);t.start();t.run();
    require(t.rsp.reg(4)==21 && t.rsp.reg(5)==0,"VCO generation/consumption");
    t.compare(3,{0,0x8000,0,0x8000,0,0xffff,16,18},"VADDC low bits");
    t.compare(4,{1,0x7fff,0x8000,0x7fff,1,0xffff,16,18},"VADD output saturation");
    t.compare(5,{1,0x8000,1,0x8000,1,0xffff,16,18},"VADD accumulator low must not saturate");
    require(t.rsp.lane(6,2)==0x7fff && t.rsp.lane(7,2)==0x8000 &&
            t.rsp.lane(8,2)==0x8000 && t.rsp.lane(6,3)==0x2000 &&
            t.rsp.lane(6,4)==0xe000,"VMULF rounding, saturation and accumulator parts");
    t.compare(9,{0xfffe,0x7ffe,0x8001,0x4001,0xc001,0x8001,6,9},"Broadcast or logic");
    t.compare(10,{1,1,0x8000,0x4000,0x4000,0x7fff,9,10},"VEQ selects VT");
    t.compare(11,{0xffff,0x7fff,0x8000,0x4000,0xc000,0x8000,7,8},"VNE selects VS");
    t.compare(12,{0xffff,0x7fff,0x8000,0x4000,0xc000,0x8000,7,8},"VMRG flags");
}

static void clipping(){
    Test t;
    t.data(0,{1,1,1,1,1,1,1,1});
    t.data(16,{0xfffe,0xfffe,0xfffe,0xfffe,0xfffe,0xfffe,0xfffe,0xfffe});
    t.data(32,{2,2,2,2,2,2,2,2});
    t.emit(mem(false,4,1,0,0));t.emit(mem(false,4,2,0,1));t.emit(mem(false,4,3,0,2));
    t.emit(vec(0x25,4,1,2));
    t.emit(move(18,2,4,0));t.emit(move(18,2,5,1));t.emit(move(18,2,6,2));
    t.emit(vec(0x24,5,2,3)); // VCE handles the 0xffff+1 style carry edge.
    t.emit(move(18,2,7,0));t.emit(move(18,2,8,1));t.emit(move(18,2,9,2));
    t.emit(vec(0x26,6,1,2));t.emit(13);
    t.start();t.run();
    require(t.rsp.lane(4,5)==2 && t.rsp.reg(4)==255 && t.rsp.reg(5)==0xffffffffu &&
            t.rsp.reg(6)==255,"VCH high-half clip edge");
    require(t.rsp.lane(5,5)==0xfffe && t.rsp.reg(7)==0 && t.rsp.reg(8)==0xffffffffu &&
            t.rsp.reg(9)==0,"VCL consumed extension and carry edge");
    require(t.rsp.lane(6,5)==1,"VCR complement versus VCH negation");
}

static void transfersAndDivider(){
    Test t;
    for(unsigned i=0;i<48;++i)t.sp.dmem[i]=uint8_t(i);
    t.data(0x100,{1,2,4,0,0x8000,0xffff,0,0});
    t.emit(imm(9,0,5,5));
    t.emit(mem(false,4,1,5,0));                    // LQV first 11 bytes
    t.emit(mem(false,5,1,5,1));                    // LRV final 5 bytes
    t.emit(mem(true,4,1,0,4));                     // SQV aligned
    t.emit(mem(false,6,2,5,0));                    // LPV misaligned
    t.emit(mem(true,6,2,0,16));                    // SPV recovers input bytes
    t.emit(mem(false,11,16,0,0));                  // transpose into v16-v23
    t.emit(mem(true,11,16,0,10));                  // transpose back
    t.emit(mem(false,4,3,0,16));                   // operands for divider
    t.emit(vec(0x30,4,0,3,0));                     // reciprocal 1
    t.emit(vec(0x32,4,1,3,6));                     // high result, latch 0
    t.emit(vec(0x31,4,2,3,1));                     // full-width 2
    t.emit(vec(0x32,4,3,3,6));                     // high result
    t.emit(vec(0x34,4,4,3,2));                     // square root reciprocal 4
    t.emit(vec(0x36,4,5,3,6));                     // high result
    t.emit(vec(0x30,4,6,3,4));                     // -32768 hardware special case
    t.emit(vec(0x32,4,7,3,7));                     // high result
    t.emit(imm(9,0,9,0x1245));
    t.emit(move(18,4,9,1,15));                     // MTC2 clips final byte
    t.emit(move(18,0,10,1,15));                    // MFC2 wraps second byte to byte 0
    t.emit(13);t.start();t.run();
    for(unsigned i=0;i<16;++i){
        require(t.sp.dmem[64+i]==i+5,"LQV/LRV unaligned quad transfer");
        require(t.sp.dmem[160+i]==i,"LTV/STV transpose round-trip");
    }
    for(unsigned i=0;i<8;++i)require(t.sp.dmem[128+i]==i+5,"LPV/SPV packed transfer");
    t.compare(4,{0xc000,0x7fff,0xe000,0x3fff,0xe000,0x3fff,0,0xffff},
                "Divider output, high/low latch and negative edge");
    require(t.rsp.reg(10)==0x1205,"Vector byte clipping/wrap on COP2 transfers");
}
static void vectorCorpus(){
    // Reference signature covers all element selectors, a running accumulator,
    // saturated signed arithmetic, carry flags and overlapping destinations.
    uint64_t hash=14695981039346656037ull;
    for(unsigned e=0;e<16;++e){
        Test t;
        t.data(0,{0x8000,0x7fff,0x1111,0x9001,0xffff,0,0x7a02,0x8b0f});
        t.data(16,{0x8000,0x7fff,0x8001,0x3d04,0x1122,0xffff,0x7a06,0x8123});
        t.emit(mem(false,4,1,0,0));t.emit(mem(false,4,2,0,1));
        for(unsigned op=0;op<16;++op){
            t.emit(vec(op,3,op&1?2:1,2,e));
            for(unsigned part=0;part<3;++part)t.emit(vec(0x1d,4+part,0,0,8+part));
        }
        t.emit(vec(0x14,7,1,2,e));t.emit(vec(0x10,2,1,2,e));
        t.emit(vec(0x15,7,2,1,e));t.emit(vec(0x11,1,2,1,e));
        t.emit(vec(0x1d,8,0,0,10));t.emit(13);t.start();
        for(unsigned step=0;step<72;++step){
            t.rsp.step(t.sp,[](unsigned){return 0u;},[](unsigned,U){});
            for(unsigned v=1;v<=8;++v)for(unsigned i=0;i<8;++i)
                hash=(hash^t.rsp.lane(v,i))*1099511628211ull;
        }
        require(t.sp.halted(),"Vector corpus did not halt");
    }
    require(hash==0x4a60d823a4fda118ull,"Vector results or accumulator differ from the reference");
}
// The same stream runs on the reference, x86 SIMD and AArch64 NEON.
// Include carry propagation across both boundaries of all eight 48-bit lanes.
static void packedCorpus(){
    U seed=0x13f0627d;
    const auto next=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;};
    uint64_t hash=14695981039346656037ull;
    const auto add=[&](U v){hash=(hash^v)*1099511628211ull;};
    Test t;t.start();
    const auto run=[&](U op){
        t.rsp.stepFetched(t.sp,op,[](unsigned){return 0u;},[](unsigned,U){});
    };
    constexpr H edges[]={0,1,2,0x3fff,0x4000,0x7fff,0x8000,0x8001,0xc000,0xfffd,0xfffe,0xffff};
    constexpr unsigned ops[]={0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,0x10,0x11,0x14,0x15,
                              0x28,0x29,0x2a,0x2b,0x2c,0x2d};
    for(unsigned round=0;round<4096;++round){
        V x{},y{};
        for(unsigned i=0;i<8;++i){
            x[i]=(round&1)?H(next()):edges[next()%12];
            y[i]=(round&1)?H(next()):edges[next()%12];
        }
        t.data(0,x);t.data(16,y);
        run(mem(false,4,1,0,0));run(mem(false,4,2,0,1));
        for(unsigned j=0;j<16;++j){
            const auto op=ops[next()%(sizeof(ops)/sizeof(*ops))];
            const unsigned vd=1+next()%3;
            run(vec(op,vd,1,2,next()&15));
            for(unsigned i=0;i<8;++i)add(t.rsp.lane(vd,i));
            for(unsigned part=0;part<3;++part){
                run(vec(0x1d,4,0,0,8+part));
                for(unsigned i=0;i<8;++i)add(t.rsp.lane(4,i));
            }
        }
        run(mem(true,3,1,0,4,8));run(mem(false,3,2,0,4));
        for(unsigned i=0;i<8;++i)add(t.rsp.lane(2,i));
    }
    require(hash==0xba2fd4087d12a3ddull,"RSP packed arithmetic diverged from scalar reference");
    std::cout<<"PASS: 65536 mixed vector operations and all three accumulator planes\n";
}
int main(){
    packedCorpus();vectorCorpus();
    scalar();arithmetic();clipping();transfersAndDivider();
    std::cout<<"PASS: RSP scalar control, DMEM/IMEM wrap, vector carry/compare/MAC, transpose and divide\n";
}
