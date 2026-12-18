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
    assert(disk.bytes[4]==0x10&&disk.bytes[5]==0x16);
    // Type-only 0x06 was the actual failed IPL boot image. Detect this before
    // running guest code; fixture still verifies the independently authored image.
    auto invalid=disk.bytes;invalid[5]=0x06;invalid[8*Disk::FirstBlock+5]=0x06;
    bool rejected=false;
    try{Disk wrong;wrong.load(std::move(invalid));}catch(const std::runtime_error&){rejected=true;}
    assert(rejected);
    assert(disk.bootBytes()==Disk::FirstBlock);
    const Bytes program={0x3c,0x08,0xa5,0xff,0x3c,0x09,0x4d,0x36,0x35,0x29,0x34,0x42,0xad,0x09,0,0};
    const auto block=disk.blocks.at(Disk::FirstUser);
    assert(disk.find(block.head,block.track,block.physicalBlock)==int(Disk::FirstUser));
    Bytes data(block.sectorSize);
    assert(!disk.readSector(12,0,data.data(),data.size()));
    assert(disk.readSector(24,0,data.data(),data.size()));
    assert(std::equal(program.begin(),program.end(),data.begin()));
    Asic dd;dd.attach(std::move(disk),false);
    const std::array<uint8_t,4> micro={0xde,0xad,0xbe,0xef};
    std::array<uint8_t,4> readback{};
    assert(dd.dmaWrite(Asic::Base+0x580,micro.data(),micro.size()));
    assert(dd.dmaRead(Asic::Base+0x580,readback.data(),readback.size())&&readback==micro);
    assert(dd.read(Asic::Base+0x580)==0xdeadbeefu);
    assert(!dd.dmaWrite(Asic::End-2,micro.data(),micro.size()));
    assert((dd.status&(Asic::Present|Asic::Reset))==Asic::Reset);
    const auto ticks=[&dd](unsigned n){while(n--)dd.tick();};
    dd.write(Asic::Base+0x508,9u<<16);ticks(64);
    assert(dd.irq()&&!(dd.status&Asic::Reset));
    dd.write(Asic::Base+0x510,0x01000000);assert(!dd.irq());
    assert(!(dd.read(Asic::Base+0x508)&Asic::Present)&&dd.emptyObserved);
    dd.write(Asic::Base+0x510,0xc0000000);
    assert(dd.irq()&&!dd.transferBlocks);
    assert(!dd.dmaRead(Asic::Base+0x400,data.data(),data.size()));
    dd.write(Asic::Base+0x510,0x10000000);
    assert(dd.insert()&&!dd.insert());
    assert((dd.status&(Asic::Present|Asic::Changed|Asic::Reset))==(Asic::Present|Asic::Changed));
    assert(dd.read(Asic::Base+0x580)==0xdeadbeefu);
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
    // Full read of all 85 user sectors, then C2 and gap interrupts.
    dd.write(Asic::Base+0x510,0xc0000000|(block.physicalBlock?90u<<16:0u));
    for(unsigned sector=0;sector<85;++sector){
        ticks(32);assert(dd.index==sector);assert(dd.read(Asic::Base+0x508)&Asic::DataReq);
        assert(dd.dmaRead(Asic::Base+0x400,data.data(),data.size()));
        Bytes expected(data.size());assert(dd.media.readSector(Disk::FirstUser,sector,expected.data(),expected.size())&&data==expected);
    }
    for(unsigned i=85;i<88;++i){
        ticks(32);assert(dd.index==i);assert((dd.read(Asic::Base+0x508)&(Asic::BmIrq|Asic::DataReq|Asic::C2Req))==Asic::BmIrq);
    }
    ticks(32);assert(dd.index==88&&(dd.read(Asic::Base+0x508)&Asic::C2Req));
    Bytes c2(data.size()*4,0xff);assert(dd.dmaRead(Asic::Base,c2.data(),c2.size()));
    assert(std::all_of(c2.begin(),c2.end(),[](auto b){return b==0;}));
    ticks(32);assert(dd.index==89&&!dd.transferBlocks);
    assert(dd.read(Asic::Base+0x508)&Asic::BmIrq);
    // Real retail probe is a corrupt-media read, not a missing sector or drive.
    const auto bad=dd.media.blocks[12];
    dd.write(Asic::Base+0x500,(bad.head<<28)|(bad.track<<16));
    dd.write(Asic::Base+0x508,1u<<16);ticks(64);dd.write(Asic::Base+0x510,0x01000000);
    dd.write(Asic::Base+0x528,(bad.sectorSize-1)<<16);
    dd.write(Asic::Base+0x510,0xc0000000|(bad.physicalBlock?90u<<16:0u));
    ticks(32);assert((dd.read(Asic::Base+0x508)&(Asic::BmIrq|Asic::DataReq|Asic::BmError))==(Asic::BmIrq|Asic::DataReq));
    assert((dd.bm&0x00600000)==0x00600000&&dd.dmaRead(Asic::Base+0x400,data.data(),data.size()));
    assert(std::all_of(data.begin(),data.end(),[](auto b){return b==0xff;}));
    dd.write(Asic::Base+0x510,0x10000000);assert(!dd.irq()&&!dd.transferBlocks);
    std::cout<<"PASS: full NDD block DMA, C2/gap IRQ and retail unreadable-sector behavior\n";
}
