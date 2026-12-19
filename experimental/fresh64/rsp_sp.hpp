#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <stdexcept>

namespace fresh64 {
// SP peripheral only; the scalar/vector executor and the MI router are callers.
// SGI RSP Programmer's Guide, pp. 83-96, and N64brew hardware observations:
// https://n64brew.dev/wiki/Reality_Signal_Processor/Interface
class Sp {
public:
    static constexpr uint32_t DmemBase=0x04000000u, ImemBase=0x04001000u;
    static constexpr uint32_t RegBase=0x04040000u, PcBase=0x04080000u;
    static constexpr uint32_t Halt=1, Broke=2, DmaBusy=4, DmaFull=8, SingleStep=32, InterruptOnBreak=64, Signal0=128;
    static constexpr unsigned BankSize=4096;
    std::array<uint8_t,BankSize> dmem{},imem{};

    bool halted() const {return state_&Halt;}
    bool dmaWritesRdram() const {return active_&&!current_.intoSp;}
    bool singleStep() const {return state_&SingleStep;}
    bool interrupt() const {return irq_;}
    void onBreak(){
        state_|=Halt|Broke;
        if(state_&InterruptOnBreak)irq_=true;
    }
    void onInstructionComplete(){
        if(singleStep())state_|=Halt;
    }
    uint32_t readPc() const{return pc_;}
    void writePc(uint32_t v){pc_=v&0xffcu;}
    // PC is masked on every write, so this is an aligned, in-bank IMEM
    // fetch. Read current bytes every time; CPU stores and DMA remain visible.
    uint32_t instruction()const{
#ifdef FRESH64_REFERENCE_SP
        return readMem(BankSize+pc_,4);
#elif defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        uint32_t v;std::memcpy(&v,imem.data()+pc_,4);return __builtin_bswap32(v);
#else
        const auto* p=imem.data()+pc_;
        return (uint32_t(p[0])<<24)|(uint32_t(p[1])<<16)|(uint32_t(p[2])<<8)|p[3];
#endif
    }
    uint32_t readMem(unsigned offset,unsigned width) const{
        checkMem(offset,width);
        const auto& bank=(offset&BankSize)?imem:dmem;
        const unsigned from=offset&(BankSize-1);
#if !defined(FRESH64_REFERENCE_SP) && defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
        if(width==4){uint32_t v;std::memcpy(&v,bank.data()+from,4);return __builtin_bswap32(v);}
        if(width==2){uint16_t v;std::memcpy(&v,bank.data()+from,2);return __builtin_bswap16(v);}
#endif
        uint32_t v=0;
        for(unsigned i=0;i<width;++i)v=(v<<8)|bank[from+i];
        return v;
    }
    void writeMem(unsigned offset,uint32_t data,unsigned width){
        checkMem(offset,width);
        auto& bank=(offset&BankSize)?imem:dmem;
        const unsigned from=offset&(BankSize-1);
        for(unsigned i=0;i<width;++i)bank[from+i]=uint8_t(data>>(8*(width-i-1)));
    }

    uint32_t readReg(unsigned index){
        switch(index){
        case 0:return current_.sp;
        case 1:return current_.dram;
        case 2:
        case 3:return (current_.remainingLength&0xff8u)|(current_.remainingRows<<12)|(current_.skip<<20);
        case 4:return state_|(active_?DmaBusy:0)|(pending_?DmaFull:0);
        case 5:return pending_.has_value();
        case 6:return active_;
        case 7:{
            const bool old=semaphore_;
            semaphore_=true;
            return old;
        }
        default:throw std::out_of_range("Invalid SP register");
        }
    }
    void writeReg(unsigned index,uint32_t v){
        switch(index){
        case 0:latchedSp_=v&0x1ff8u;break;
        case 1:latchedDram_=v&0xfffff8u;break;
        case 2:enqueue(v,true);break;
        case 3:enqueue(v,false);break;
        case 4:writeStatus(v);break;
        case 5:
        case 6:break; // DMA flags are read-only.
        case 7:semaphore_=false;break;
        default:throw std::out_of_range("Invalid SP register");
        }
    }
    // Models one 8-byte DMA beat; callers choose how to schedule these beats.
    // Absent RDRAM reads are zero and writes discarded in this functional model.
    void tick(uint8_t* rdram,std::size_t size){
        if(!active_)return;
        auto& x=current_;
        auto& bank=(x.sp&BankSize)?imem:dmem;
        const unsigned offset=x.sp&(BankSize-1);
        for(unsigned i=0;i<8;++i){
            const auto a=x.dram+i;
            const bool mapped=rdram && a<size;
            if(x.intoSp)bank[offset+i]=mapped?rdram[a]:0;
            else if(mapped)rdram[a]=bank[offset+i];
        }
        x.sp=(x.sp&BankSize)|((offset+8)&(BankSize-1));
        x.dram=(x.dram+8)&0xffffffu;
        if(x.remainingLength){
            x.remainingLength-=8;
        }else if(x.remainingRows){
            --x.remainingRows;
            x.remainingLength=x.initialLength;
            x.dram=(x.dram+x.skip)&0xffffffu;
        }else{
            x.remainingLength=0xff8u;
            active_=pending_.has_value();
            if(pending_){x=*pending_;pending_.reset();}
        }
    }
private:
    struct Transfer{
        uint32_t sp=0,dram=0,initialLength=0,remainingLength=0,remainingRows=0,skip=0;
        bool intoSp=false;
    };
    Transfer current_{};
    std::optional<Transfer> pending_;
    uint32_t latchedSp_=0,latchedDram_=0,state_=Halt,pc_=0;
    bool active_=false,semaphore_=false,irq_=false;

    static void checkMem(unsigned offset,unsigned width){
        if((width!=1 && width!=2 && width!=4) || offset>=2*BankSize ||
           (offset&(BankSize-1))+width>BankSize)
            throw std::out_of_range("Invalid SP memory access");
    }
    void enqueue(uint32_t descriptor,bool intoSp){
        const uint32_t length=descriptor&0xff8u;
        const Transfer req{latchedSp_,latchedDram_,length,length,(descriptor>>12)&255u,
                           (descriptor>>20)&0xff8u,intoSp};
        if(!active_){current_=req;active_=true;}
        else if(!pending_)pending_=req;
    }
    static void applyPair(uint32_t command,unsigned clearBit,uint32_t& target,uint32_t flag){
        const auto bits=(command>>clearBit)&3u;
        if(bits==1)target&=~flag;
        if(bits==2)target|=flag;
    }
    void writeStatus(uint32_t command){
        applyPair(command,0,state_,Halt);
        if(command&4)state_&=~Broke;
        const auto intr=(command>>3)&3u;
        if(intr==1)irq_=false;
        if(intr==2)irq_=true;
        applyPair(command,5,state_,SingleStep);
        applyPair(command,7,state_,InterruptOnBreak);
        for(unsigned i=0;i<8;++i)applyPair(command,9+2*i,state_,Signal0<<i);
    }
};
}

