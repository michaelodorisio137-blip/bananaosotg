#include "dd_asic.hpp"
#include <cassert>
#include <fstream>
#include <iterator>
#include <iostream>
int main(int argc,char** argv){
    using namespace fresh64::dd;
    assert(argc==2);
    std::ifstream file(argv[1],std::ios::binary);
    Disk disk;disk.load(Bytes(std::istreambuf_iterator<char>(file),{}));
    assert(disk.launcher&&disk.entry==Disk::LauncherEntry&&disk.initialBlocks==1);
    assert(disk.blocks.size()==Disk::Blocks);
    assert(disk.bootBytes()==Disk::FirstBlock);
    const Bytes program={0x3c,0x08,0xa5,0xff,0x3c,0x09,0x4d,0x36,0x35,0x29,0x34,0x42,0xad,0x09,0,0};
    const auto block=disk.blocks.at(Disk::FirstUser);
    assert(disk.find(block.head,block.track,block.physicalBlock)==int(Disk::FirstUser));
    Bytes data(block.sectorSize);
    assert(!disk.readSector(12,0,data.data(),data.size()));
    assert(disk.readSector(24,0,data.data(),data.size()));
    assert(std::equal(program.begin(),program.end(),data.begin()));
    Asic dd;dd.attach(std::move(disk));
    const std::array<uint8_t,4> micro={0xde,0xad,0xbe,0xef};
    std::array<uint8_t,4> readback{};
    assert(dd.dmaWrite(Asic::Base+0x580,micro.data(),micro.size()));
    assert(dd.dmaRead(Asic::Base+0x580,readback.data(),readback.size())&&readback==micro);
    assert(dd.read(Asic::Base+0x580)==0xdeadbeefu);
    assert(!dd.dmaWrite(Asic::End-2,micro.data(),micro.size()));
    assert((dd.status&(Asic::Present|Asic::Reset))==(Asic::Present|Asic::Reset));
    const auto ticks=[&dd](unsigned n){while(n--)dd.tick();};
    dd.write(Asic::Base+0x508,9u<<16);ticks(64);
    assert(dd.irq()&&!(dd.status&Asic::Reset));
    dd.write(Asic::Base+0x510,0x01000000);assert(!dd.irq());
    dd.write(Asic::Base+0x500,(block.head<<28)|(block.track<<16));
    dd.write(Asic::Base+0x508,1u<<16);
    ticks(63);assert(dd.status&Asic::Busy);ticks(1);assert(dd.irq()&&!(dd.status&Asic::Busy));
    dd.write(Asic::Base+0x510,0x01000000);
    dd.write(Asic::Base+0x528,(block.sectorSize-1)<<16);
    dd.write(Asic::Base+0x510,0xc0000000|(block.physicalBlock?90u<<16:0u));
    ticks(32);assert(dd.irq()&&(dd.status&Asic::DataReq));
    assert(dd.read(Asic::Base+0x508)&Asic::BmIrq);assert(!dd.irq());
    std::fill(data.begin(),data.end(),0);
    assert(dd.dmaRead(Asic::Base+0x400,data.data(),data.size()));
    assert(std::equal(program.begin(),program.end(),data.begin()));
    ticks(32);assert(dd.index==1&&(dd.status&Asic::DataReq));
    dd.write(Asic::Base+0x510,0x10000000);
    assert(!dd.irq()&&!dd.transferBlocks);
    std::cout<<"PASS: logical NDD, launcher payload, 64DD seek/interrupt and sector DMA\n";
}
