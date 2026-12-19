#pragma once
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>
#if defined(__linux__) && defined(__aarch64__)
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace fresh64::arm64 {
using W=std::uint32_t;
using D=std::uint64_t;
constexpr unsigned minOps=4,maxOps=24;
inline W guestWord(const std::uint8_t* p){
    return (W(p[0])<<24)|(W(p[1])<<16)|(W(p[2])<<8)|p[3];
}

// Only register operations that cannot trap. Each block uses caller-save
// registers and has one argument: the guest's 32 64-bit general registers.
class Emit {
    static constexpr unsigned a=8,b=9,out=10,zr=31;
    std::vector<W>& code;
    unsigned previous=0;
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
    void sxtw(){w(0x93407c00u|(out<<5)|out);}
public:
    explicit Emit(std::vector<W>& result):code(result){code.clear();}
    bool instruction(W op){
        const unsigned kind=op>>26,rs=(op>>21)&31,rt=(op>>16)&31,
            rd=(op>>11)&31,sa=(op>>6)&31,fn=op&63,imm=op&65535;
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
        imm16(b,imm,kind==0x09||kind==0x19);
        binary(alu,x,b);
        if(sign32)sxtw();
        store(rt);return true;
    }
    void finish(){w(0xd65f03c0u);}
};

inline unsigned translate(const std::uint8_t* bytes,unsigned limit,std::vector<W>& code){
    Emit emit(code);
    unsigned n=0;
    while(n<std::min(limit,maxOps)&&emit.instruction(guestWord(bytes+4*n)))++n;
    if(n<minOps){code.clear();return 0;}
    emit.finish();
    return n;
}

class Cache {
#if defined(__linux__) && defined(__aarch64__)
    using Native=void(*)(D*);
    struct Entry {
        void* mem=nullptr;
        unsigned pc=0,count=0,hits=0;
        std::array<std::uint8_t,maxOps*4> guest{};
    };
    std::array<Entry,256> entries{};
    std::vector<W> temp;
    std::size_t page=0;
    bool disabled=false;
    void retire(Entry& e){
        if(e.mem)munmap(e.mem,page);
        e={};
    }
#endif
public:
    D blocks=0,ops=0;
    Cache()=default;
    Cache(const Cache&)=delete;
    Cache& operator=(const Cache&)=delete;
    ~Cache(){
#if defined(__linux__) && defined(__aarch64__)
        for(auto& e:entries)retire(e);
#endif
    }
    unsigned run(unsigned pc,const std::uint8_t* guest,unsigned available,D* regs){
#if defined(__linux__) && defined(__aarch64__)
        if(disabled||available<minOps)return 0;
        auto& e=entries[((pc>>2)^(pc>>12)^(pc>>19))&(entries.size()-1)];
        if(e.pc!=pc){retire(e);e.pc=pc;}
        if(e.mem){
            // Notice replaced code even when the new scheduler window is
            // shorter than the old block. Never inspect beyond that window.
            if(std::memcmp(e.guest.data(),guest,std::min(e.count,available)*4)==0){
                if(e.count>available)return 0;
                reinterpret_cast<Native>(e.mem)(regs);
                ++blocks;ops+=e.count;return e.count;
            }
            retire(e);e.pc=pc; // instructions changed, including DMA/CPU writes
        }
        if((++e.hits&31u)!=8u)return 0;
        const auto n=translate(guest,available,temp);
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
        std::copy_n(guest,n*4,e.guest.begin());
        e.mem=mem;e.count=n;
        reinterpret_cast<Native>(e.mem)(regs);
        ++blocks;ops+=n;return n;
#else
        (void)pc;(void)guest;(void)available;(void)regs;return 0;
#endif
    }
};
}
