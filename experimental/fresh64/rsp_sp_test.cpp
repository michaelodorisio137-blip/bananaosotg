#include "rsp_sp.hpp"
#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
using fresh64::Sp;
static void require(bool yes,const char* message){if(!yes)throw std::runtime_error(message);}
int main(){
    Sp sp;
    std::array<uint8_t,512> ram{};
    for(unsigned i=0;i<256;++i)ram[i]=uint8_t(i);
    require(sp.halted() && !sp.interrupt() && sp.readReg(4)==Sp::Halt,"power on HALT");
    sp.writeMem(0x0004,0x12345678,4);
    sp.writeMem(0x1004,0xabcd,2);
    require(sp.readMem(4,4)==0x12345678u && sp.readMem(0x1004,2)==0xabcd &&
            sp.readMem(5,1)==0x34,"SP banks or byte order");
    sp.writePc(0x1fff);
    require(sp.readPc()==0xffc,"PC wrap/alignment");
    sp.writeMem(0x1ffc,0x1234abcd,4);
    require(sp.instruction()==0x1234abcdu,"IMEM fetch at aligned bank end");
    sp.writeMem(0x1fff,0xef,1);
    require(sp.instruction()==0x1234abefu,"IMEM writes must be immediately visible");
    require(sp.readReg(7)==0 && sp.readReg(7)==1,"semaphore set on read");
    sp.writeReg(7,42);
    require(sp.readReg(7)==0,"semaphore clear on write");

    // 2 x 16 bytes, 8-byte RDRAM row gap, unaligned inputs/length.
    sp.writeReg(0,0x1ffb);sp.writeReg(1,0x13);
    require(sp.readReg(0)==0 && sp.readReg(1)==0,"pending addresses are not yet visible");
    sp.writeReg(2,(15u<<20)|(1u<<12)|14u);
    require(sp.readReg(0)==0x1ff8 && sp.readReg(1)==0x10 && sp.readReg(2)==0x801008u &&
            sp.readReg(3)==sp.readReg(2) && sp.readReg(6)==1,"active read descriptor");
    sp.writeReg(0,0x1ff8);sp.writeReg(1,0x104);
    sp.writeReg(3,0); // queue 8 bytes back out at the first copied location
    sp.writeReg(0,0x30);sp.writeReg(1,0x180);
    sp.writeReg(3,0); // ignored while full
    require(sp.readReg(0)==0x1ff8 && sp.readReg(1)==0x10 && sp.readReg(5)==1 &&
            (sp.readReg(4)&Sp::DmaFull),"pending readback isolation/full");
    sp.tick(ram.data(),ram.size());
    require(sp.readReg(0)==0x1000 && sp.readReg(1)==0x18 && sp.readReg(2)==0x801000u,
            "IMEM wrap and DMA decrement");
    sp.tick(ram.data(),ram.size());
    require(sp.readReg(1)==0x28 && sp.readReg(2)==0x800008u,"row count/rounded skip");
    sp.tick(ram.data(),ram.size());
    sp.tick(ram.data(),ram.size());
    require(sp.readReg(6)==1 && sp.readReg(5)==0 && sp.readReg(1)==0x100,
            "pending transfer became active");
    sp.tick(ram.data(),ram.size());
    require(sp.readReg(6)==0 && sp.readReg(0)==0x1000 && sp.readReg(1)==0x108 &&
            sp.readReg(2)==0xff8,"DMA completion registers");
    require(std::equal(ram.begin()+0x10,ram.begin()+0x18,sp.imem.begin()+0xff8) &&
            std::equal(ram.begin()+0x18,ram.begin()+0x20,sp.imem.begin()) &&
            std::equal(ram.begin()+0x28,ram.begin()+0x38,sp.imem.begin()+8) &&
            std::equal(ram.begin()+0x10,ram.begin()+0x18,ram.begin()+0x100) && ram[0x180]==0 &&
            sp.readMem(4,4)==0x12345678u,"DMA wrap/bank isolation/queue data");

    // Out-of-range RDRAM access must not alias a valid location or crash.
    sp.writeReg(0,0x38);sp.writeReg(1,0xfffff8);sp.writeReg(2,7);
    sp.dmem[0x38]=0x80;
    sp.tick(ram.data(),ram.size());
    require(sp.dmem[0x38]==0 && sp.readReg(1)==0 && sp.readReg(0)==0x40,"absent RDRAM read/address wrap");

    sp.writeReg(4,1|2);
    require(sp.halted(),"conflicting clear/set halt");
    sp.writeReg(4,1|(1u<<8)|(1u<<10)|(1u<<24));
    require(!sp.halted() && (sp.readReg(4)&0x4080u)==0x4080u,"halt clear and signals 0/7");
    sp.onBreak();
    require(sp.halted() && sp.interrupt() && (sp.readReg(4)&Sp::Broke),"break-driven SP interrupt");
    sp.writeReg(4,1|4|8|64|(1u<<9)|(1u<<23));
    require(!sp.halted() && !sp.interrupt() && !(sp.readReg(4)&0x4082u) && sp.singleStep(),
            "write clear bits and single step");
    sp.onInstructionComplete();
    require(sp.halted(),"single-step halt");
    sp.writeReg(4,16);
    require(sp.interrupt(),"forced SP interrupt");
    std::cout<<"PASS: SP MMIO, aligned strided DMA, bank wrap, queue, semaphore, flags, BREAK IRQ and single-step\n";
}

