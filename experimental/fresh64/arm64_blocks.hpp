#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
#include <utility>
#if defined(__linux__) && defined(__aarch64__)
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace fresh64::arm64 {
using W=std::uint32_t;
using D=std::uint64_t;
constexpr unsigned minOps=4,normalOps=24,maxOps=31,maxWindow=240;
inline W guestWord(const std::uint8_t* p){
    return (W(p[0])<<24)|(W(p[1])<<16)|(W(p[2])<<8)|p[3];
}

// Only register operations that cannot trap. Each block uses caller-save
// registers. Arguments: guest registers, RDRAM base, safe cycle budget,
// and the live byte range owned by graphics (start and extent).
class Emit {
    static constexpr unsigned a=8,b=9,out=10,zr=31;
    std::vector<W>& code;
    unsigned previous=0;
    std::vector<std::pair<unsigned,unsigned>> bailouts,forwardExits;
    bool ended=false;
    bool protectedRam=false,linkedLoop=false,chainStores=false;
    unsigned codePage=0;
    void w(W x){code.push_back(x);}
    unsigned fetch(unsigned guest,unsigned scratch){
        if(!guest)return zr;
        if(guest==previous)return out;
        w(0xf9400000u|(guest<<10)|scratch);
        return scratch;
    }
    void store(unsigned guest){
        w(0xf9000000u|(guest<<10)|out);
        previous=guest;
    }
    void imm16(unsigned reg,unsigned n,bool sign){
        const bool negative=sign&&(n&0x8000u);
        w((negative?0x92800000u:0xd2800000u)|((negative?(n^0xffffu):n)<<5)|reg);
    }
    void binary(W op,unsigned x,unsigned y){w(op|(y<<16)|(x<<5)|out);}
    void lessThan(unsigned x,unsigned y,bool logical){
        w(0xeb00001fu|(y<<16)|(x<<5)); // CMP Xx,Xy
        // CSET W10, LO or LT (CSINC with the inverse condition).
        w(0x1a9f07e0u|((logical?2u:10u)<<12)|out);
    }
    void sxtw(){w(0x93407c00u|(out<<5)|out);}
public:
    explicit Emit(std::vector<W>& result,bool protect=false,bool stores=false,unsigned pc=0):
        code(result),protectedRam(protect),chainStores(stores),codePage((pc&0x7fffffu)>>12){code.clear();}
    void result(unsigned v){w(0x52800000u|(v<<5));w(0xd65f03c0u);}
    bool instruction(W op,unsigned index,bool ram,bool branches){
        const unsigned kind=op>>26,rs=(op>>21)&31,rt=(op>>16)&31,
            rd=(op>>11)&31,sa=(op>>6)&31,fn=op&63,imm=op&65535;
        // End at ordinary branches; their delay slot stays in the interpreter.
        if(branches&&(kind==2||kind==3||(kind>=4&&kind<=7)||(kind==1&&rt<=1))){
            if(kind==2||kind==3){result(index+1+0x300u);ended=true;return true;}
            const auto x=fetch(rs,a),y=kind>=4&&kind<=5?fetch(rt,b):zr;
            w(0xeb00001fu|(y<<16)|(x<<5)); // CMP Xrs,Xrt
            const unsigned cond=kind==1?(rt==0?11:10):kind==4?0:kind==5?1:kind==6?13:12;
            w(0x54000000u|(3u<<5)|cond); // skip the not-taken return
            result(index+1+0x100u);result(index+1+0x300u);ended=true;return true;
        }
        const bool read=kind==0x20||kind==0x21||kind==0x23||kind==0x24||kind==0x25||kind==0x27||kind==0x37;
        const bool write=kind==0x28||kind==0x29||kind==0x2b||kind==0x3f;
        if(ram&&(read||write)){
            const unsigned size=(kind==0x37||kind==0x3f)?8:(kind==0x23||kind==0x2b||kind==0x27)?4:(kind==0x21||kind==0x25||kind==0x29)?2:1;
            const auto rsReg=fetch(rs,a);
            imm16(14,imm,true);
            w(0x0b000000u|(14<<16)|(rsReg<<5)|11); // W11 = wrapped guest address
            w(0x52a00000u|(0xdf80u<<5)|12); // mask cached/uncached 8 MiB aliases
            if(size>1)w(0x72800000u|((size-1)<<5)|12);
            w(0x0a000000u|(12<<16)|(11<<5)|12);
            w(0x52a00000u|(0x8000u<<5)|13);
            w(0x6b00001fu|(13<<16)|(12<<5)); // CMP W12,W13
            bailouts.emplace_back(unsigned(code.size()),index);
            w(0x54000001u); // B.NE patched to return before this instruction
            w(0x53005800u|(11<<5)|11); // UBFX W11,W11,#0,#23
            if(protectedRam){
                // Unsigned [address,address+size) overlap. Aligned, already
                // checked RDRAM addresses cannot wrap, but subtraction can;
                // wrap makes accesses entirely before the range compare high.
                w(0x4b03016cu); // SUB W12,W11,W3 (offset from protected start)
                if(size>1){
                    w(0x1100018cu|((size-1)<<10)); // ADD W12,W12,#size-1
                    w(0x1100008du|((size-1)<<10)); // ADD W13,W4,#size-1
                }
                w(0x6b00019fu|((size>1?13u:4u)<<16)); // CMP W12,W13 or W4
                bailouts.emplace_back(unsigned(code.size()),index);
                w(0x54000003u); // B.LO: overlap, resume before this guest op
            }
            w(0x8b000000u|(11<<16)|(1<<5)|12); // X12 = RAM base + W11
            if(read){
                const W base=size==8?0xf9400000u:size==4?0xb9400000u:size==2?0x79400000u:0x39400000u;
                if(rt){
                    w(base|(12<<5)|out);
                    if(size>=2)w((size==8?0xdac00c00u:size==4?0x5ac00800u:0x5ac00400u)|(out<<5)|out);
                    if(kind==0x23)sxtw();
                    if(kind==0x20||kind==0x21)w(0x93400000u|((size*8-1)<<10)|(out<<5)|out);
                    store(rt);
                }
                return true;
            }
            const auto rtReg=fetch(rt,b);
            unsigned value=rtReg;
            if(size>=2){value=13;w((size==8?0xdac00c00u:size==4?0x5ac00800u:0x5ac00400u)|(rtReg<<5)|value);}
            const W base=size==8?0xf9000000u:size==4?0xb9000000u:size==2?0x79000000u:0x39000000u;
            w(base|(12<<5)|value);
            if(chainStores){
                // W11 is the already checked, aligned physical address.
                // A store outside this code page cannot change any emitted
                // opcode. For a same-page store retire it exactly once and
                // re-dispatch before reading any possibly modified code.
                w(0x53000000u|(12u<<16)|(22u<<10)|(11u<<5)|12u); // UBFX W12,W11,#12,#11
                w(0x7100019fu|(codePage<<10)); // CMP W12,#codePage
                bailouts.emplace_back(unsigned(code.size()),index+1);
                w(0x54000000u); // B.EQ, resume after completed store
                return true;
            }
            result(index+1);ended=true;return true;
        }
        if(kind==0x2f)return true; // CACHE: coherent backing memory, as in interpreter.
        W alu=0;
        bool sign32=false;
        if(kind==0){
            if(fn==0||fn==2||fn==3){
                if(!rd)return true;
                const auto x=fetch(rt,a);
                const unsigned r=fn==0?((32-sa)&31):sa,s=fn==0?31-sa:31;
                w((fn==3?0x13000000u:0x53000000u)|(r<<16)|(s<<10)|(x<<5)|out);
                sxtw();store(rd);return true;
            }
            // MIPS III 64-bit shifts operate on all 64 bits, including
            // sign-extended noncanonical values, without trapping.
            if(fn==0x38||fn==0x3a||fn==0x3b||fn==0x3c||fn==0x3e||fn==0x3f){
                if(!rd)return true;
                const auto x=fetch(rt,a),shift=sa+(fn>=0x3c?32u:0u);
                const bool left=(fn&3u)==0;
                const unsigned r=left?((64-shift)&63):shift,s=left?63-shift:63;
                w(((fn&3u)==3?0x93400000u:0xd3400000u)|(r<<16)|(s<<10)|(x<<5)|out);
                store(rd);return true;
            }
            if(fn==0x14||fn==0x16||fn==0x17){
                if(!rd)return true;
                const auto x=fetch(rt,a),y=fetch(rs,b);
                binary(fn==0x14?0x9ac02000u:fn==0x16?0x9ac02400u:0x9ac02800u,x,y);
                store(rd);return true;
            }
            if(fn==0x2a||fn==0x2b){
                if(!rd)return true;
                const auto x=fetch(rs,a),y=fetch(rt,b);
                lessThan(x,y,fn==0x2b);store(rd);return true;
            }
            if(fn==4||fn==6||fn==7){
                if(!rd)return true;
                const auto x=fetch(rt,a),y=fetch(rs,b);
                binary(fn==4?0x1ac02000u:fn==6?0x1ac02400u:0x1ac02800u,x,y);
                sxtw();store(rd);return true;
            }
            switch(fn){
            case 0x21:alu=0x0b000000;sign32=true;break; // ADDU
            case 0x23:alu=0x4b000000;sign32=true;break; // SUBU
            case 0x24:alu=0x8a000000;break;
            case 0x25:alu=0xaa000000;break;
            case 0x26:alu=0xca000000;break;
            case 0x27:alu=0xaa000000;break;
            case 0x2d:alu=0x8b000000;break; // DADDU
            case 0x2f:alu=0xcb000000;break; // DSUBU
            default:return false;
            }
            if(!rd)return true;
            const auto x=fetch(rs,a),y=fetch(rt,b);
            binary(alu,x,y);
            if(fn==0x27)w(0xaa200000u|(out<<16)|(zr<<5)|out); // MVN
            if(sign32)sxtw();
            store(rd);return true;
        }
        if(kind==0x0a||kind==0x0b){
            if(!rt)return true;
            const auto x=fetch(rs,a);
            imm16(b,imm,true); // SLTIU also sign-extends its immediate.
            lessThan(x,b,kind==0x0b);store(rt);return true;
        }
        if(kind==0x0f){
            if(!rt)return true;
            w(0x52a00000u|(imm<<5)|out);
            sxtw();store(rt);return true;
        }
        switch(kind){
        case 0x09:alu=0x0b000000;sign32=true;break; // ADDIU
        case 0x19:alu=0x8b000000;break; // DADDIU
        case 0x0c:alu=0x8a000000;break;
        case 0x0d:alu=0xaa000000;break;
        case 0x0e:alu=0xca000000;break;
        default:return false;
        }
        if(!rt)return true;
        const auto x=fetch(rs,a);
        const int delta=int(imm)-((imm&0x8000u)?65536:0);
        if((kind==0x09||kind==0x19)&&delta>=-4095&&delta<=4095&&x!=zr){
            const W base=sign32?0x11000000u:0x91000000u;
            w(base|(delta<0?0x40000000u:0u)|(unsigned(delta<0?-delta:delta)<<10)|(x<<5)|out);
        }else{
            imm16(b,imm,kind==0x09||kind==0x19);
            binary(alu,x,b);
        }
        if(sign32)sxtw();
        store(rt);return true;
    }
    // Empty-drive IPL loops often have an early forward exit followed
    // by a back edge. Keep the untaken path in native code, including
    // the architected delay slot. A taken branch exits with its original
    // PC and the exact retired prefix, even after earlier iterations.
    bool forwardGuard(W op,W delay,unsigned index){
        const unsigned kind=op>>26;
        if(!chainStores||kind<4||kind>7||!(op&65535u)||(op&0x8000u))return false;
        const auto before=code.size();
        const auto x=fetch((op>>21)&31,a),y=kind<=5?fetch((op>>16)&31,b):zr;
        w(0xeb00001fu|(y<<16)|(x<<5));
        const unsigned cond=kind==4?0:kind==5?1:kind==6?13:12;
        w(0x1a9f07efu|((cond^1u)<<12)); // CSET W15
        if(!instruction(delay,index+1,false,false)){code.resize(before);return false;}
        forwardExits.emplace_back(unsigned(code.size()),(index<<11)|0x700u|(index+2));
        w(0x3500000fu); // CBNZ W15, taken exit patched in finish()
        return true;
    }
    // Fuse a register-only delay slot into the branch. Link a known
    // self-loop back to its already emitted body, within the host budget.
    bool hotBranch(W op,W delay,unsigned index,unsigned pc){
        const unsigned kind=op>>26;
        if(kind!=2&&(kind<4||kind>7))return false;
        const auto before=code.size();
        if(kind==2)w(0x5280002fu); // W15 = taken
        else{
            const auto x=fetch((op>>21)&31,a),y=kind<=5?fetch((op>>16)&31,b):zr;
            w(0xeb00001fu|(y<<16)|(x<<5));
            const unsigned cond=kind==4?0:kind==5?1:kind==6?13:12;
            w(0x1a9f07efu|((cond^1u)<<12)); // CSET W15, condition
        }
        // Register-only instructions leave condition register W15 intact.
        if(!instruction(delay,index+1,false,false)){
            code.resize(before);return false;
        }
        const auto count=index+2;
        const auto branchPc=pc+4*index;
        const auto imm=int(op&0xffffu)-((op&0x8000u)?65536:0);
        const auto target=kind==2?(((branchPc+4)&0xf0000000u)|((op&0x03ffffffu)<<2)):
            branchPc+4+unsigned(imm*4);
        const unsigned flags=(index<<11)|0x500u;
        if(target==pc){
            // W17 accumulates whole prior iterations. A guarded load can
            // still exit midway through the current iteration, returning
            // exactly the retired prefix plus that accumulated count.
            // Same-page stores in a guarded loop exit after the store.
            linkedLoop=true;
            w(0x11000231u|(count<<10)); // ADD W17,W17,#count
            w(0x51000042u|(count<<10)); // SUB W2,W2,#count
            const auto notTaken=code.size();
            w(0x3400000fu); // CBZ W15, not-taken exit
            w(0x7100005fu|(count<<10)); // CMP W2,#count
            const auto back=code.size();
            w(0x54000002u|((W(1-back)&0x7ffffu)<<5)); // B.HS to loop body (word 1)
            w(0x52800000u|((flags|0x200u)<<5));
            w(0x0b110000u); // ADD W0,W0,W17
            w(0xd65f03c0u);
            code[notTaken]|=W(code.size()-notTaken)<<5;
            w(0x52800000u|(flags<<5));
            w(0x0b110000u);
            w(0xd65f03c0u);
        }else{
            w(0x3500000fu|(3u<<5)); // CBNZ W15, taken exit
            result(flags|count);result(flags|count|0x200u);
        }
        ended=true;return true;
    }
    bool terminal()const{return ended;}
    void finish(unsigned n){
        if(!ended)result(n);
        for(const auto& f:bailouts){
            const W offset=W(code.size())-f.first;
            code[f.first]|=offset<<5;
            if(linkedLoop){
                // Separate actual retired count from the precise PC
                // offset in the last iteration. The earlier iterations
                // looped back, not forward to consecutive addresses.
                w(0x52800000u|(((f.second<<8)|f.second)<<5));
                w(0x72a00020u); // MOVK W0,#1,LSL #16: linked bailout flag
                w(0x0b110000u); // ADD W0,W0,W17
                w(0xd65f03c0u);
            }else result(f.second);
        }
        for(const auto& f:forwardExits){
            code[f.first]|=(W(code.size())-f.first)<<5;
            w(0x52800000u|(f.second<<5)); // exact delay-retired branch exit
            if(linkedLoop)w(0x0b110000u); // include complete earlier iterations
            w(0xd65f03c0u);
        }
    }
};

inline unsigned translate(const std::uint8_t* bytes,unsigned limit,std::vector<W>& code,
                          bool ram=false,bool branches=false,bool chain=false,unsigned pc=0,
                          bool protectedRam=false,bool chainStores=false){
    Emit emit(code,protectedRam,chainStores,pc);
    unsigned n=0;
    const auto available=std::min(limit,chainStores?maxOps:normalOps);
    if(chain)code.push_back(0x52800011u); // MOV W17,#0, before any linked loop
    while(n<available){
        const auto op=guestWord(bytes+4*n);
        if(branches&&chain&&n+1<available&&emit.forwardGuard(op,guestWord(bytes+4*(n+1)),n)){
            n+=2;continue;
        }
        if(branches&&chain&&n+1<available&&emit.hotBranch(op,guestWord(bytes+4*(n+1)),n,pc)){
            n+=2;break;
        }
        if(!emit.instruction(op,n,ram,branches))break;
        ++n;
        if(emit.terminal())break;
    }
    if(n<minOps){code.clear();return 0;}
    emit.finish(n);
    return n;
}

class Cache {
#if defined(__linux__) && defined(__aarch64__)
    using Native=unsigned(*)(D*,std::uint8_t*,unsigned,unsigned,unsigned);
    struct Entry {
        void* mem=nullptr;
        unsigned pc=0,count=0;
        bool allowRam=false,chain=false,guarded=false,chainStores=false;
        std::array<std::uint8_t,maxOps*4> guest{};
    };
    // Keep cold probe counters separate. The previous direct-mapped table
    // unmapped a compiled block on the first unrelated PC collision, even
    // for code that can never compile. Two ways retain hot colliding loops.
    struct Set {Entry way[2]; unsigned victim=0;};
    struct Probe {unsigned pc=0,hits=0;};
    std::array<Set,512> sets{};
    std::array<Probe,4096> probes{};
    std::vector<W> temp;
    std::size_t page=0;
    bool disabled=false;
    void retire(Entry& e){
        if(e.mem)munmap(e.mem,page);
        e={};
    }
#endif
public:
    D blocks=0,ops=0,linkedOps=0;
    Cache()=default;
    Cache(const Cache&)=delete;
    Cache& operator=(const Cache&)=delete;
    ~Cache(){
#if defined(__linux__) && defined(__aarch64__)
        for(auto& set:sets)for(auto& e:set.way)retire(e);
#endif
    }
    unsigned run(unsigned pc,const std::uint8_t* guest,unsigned available,D* regs,
                 std::uint8_t* ram,bool allowRam,unsigned window,bool chain,
                 unsigned protectedStart=0,unsigned protectedBytes=0,bool chainStores=false){
#if defined(__linux__) && defined(__aarch64__)
        if(disabled||available<minOps)return 0;
        const bool guarded=allowRam&&protectedBytes;
        const auto key=(pc>>2)^(pc>>12)^(pc>>19)^(allowRam?0u:128u)^(chain?0u:64u)^(guarded?256u:0u)^(chainStores?512u:0u);
        auto& set=sets[key&(sets.size()-1)];
        for(unsigned i=0;i<2;++i){
            auto& e=set.way[i];
            if(!e.mem||e.pc!=pc||e.allowRam!=allowRam||e.chain!=chain||e.guarded!=guarded||e.chainStores!=chainStores)continue;
            // Notice replaced code even when the new scheduler window is
            // shorter than the old block. Never inspect beyond that window.
            if(std::memcmp(e.guest.data(),guest,std::min(e.count,available)*4)==0){
                if(e.count>available)return 0;
                set.victim=i^1;
                const auto n=reinterpret_cast<Native>(e.mem)(regs,ram,window,protectedStart,protectedBytes);
                ++blocks;ops+=n&255u;if((n&255u)>e.count)linkedOps+=n&255u;return n;
            }
            retire(e); // Modified guest code, including DMA or CPU stores.
            break;
        }
        auto& candidate=probes[key&(probes.size()-1)];
        if(candidate.pc!=pc)candidate={pc,0};
        if((++candidate.hits&31u)!=8u)return 0;
        const auto n=translate(guest,available,temp,allowRam,true,chain,pc,guarded,chainStores);
        if(!n)return 0;
        if(!page){
            const long p=sysconf(_SC_PAGESIZE);
            if(p<=0){disabled=true;return 0;}
            page=std::size_t(p);
        }
        const auto bytes=temp.size()*sizeof(W);
        if(bytes>page)return 0;
        auto* mem=mmap(nullptr,page,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        if(mem==MAP_FAILED){disabled=true;return 0;}
        std::memcpy(mem,temp.data(),bytes);
        if(mprotect(mem,page,PROT_READ|PROT_EXEC)!=0){munmap(mem,page);disabled=true;return 0;}
        __builtin___clear_cache(static_cast<char*>(mem),static_cast<char*>(mem)+bytes);
        const auto slot=!set.way[0].mem?0u:!set.way[1].mem?1u:set.victim;
        auto& e=set.way[slot];
        retire(e);set.victim=slot^1;
        e.pc=pc;e.allowRam=allowRam;e.chain=chain;e.guarded=guarded;e.chainStores=chainStores;
        std::copy_n(guest,n*4,e.guest.begin());
        e.mem=mem;e.count=n;
        const auto ran=reinterpret_cast<Native>(e.mem)(regs,ram,window,protectedStart,protectedBytes);
        ++blocks;ops+=ran&255u;if((ran&255u)>e.count)linkedOps+=ran&255u;return ran;
#else
        (void)pc;(void)guest;(void)available;(void)regs;(void)ram;(void)allowRam;(void)window;(void)chain;(void)protectedStart;(void)protectedBytes;(void)chainStores;return 0;
#endif
    }
};
}
