#include "flash_ram.hpp"
#include <array>
#include <stdexcept>
#include <iostream>
using fresh64::FlashRam;
static void check(bool d,const char* m){if(!d)throw std::runtime_error(m);}
int main(){
    FlashRam old;
    FlashRam newer(FlashRam::Model::MX29L1101A), mei(FlashRam::Model::MN63F8MPN);
    for(auto* f:{&old,&newer,&mei}){
        std::array<uint8_t,8> id{};
        check(f->write32(FlashRam::Command,0xe1000000),"ID command");
        check(f->dmaRead(0,id.data(),id.size()),"DMA ID");
        const auto model=uint32_t(f->model());
        check(id==std::array<uint8_t,8>{0x11,0x11,0x80,1,uint8_t(model>>24),uint8_t(model>>16),
                                         uint8_t(model>>8),uint8_t(model)},"big endian silicon ID");
        check(!f->write32(FlashRam::Command,0x78000000),"erase without setup");
        check(f->write32(FlashRam::Command,0xf0000000),"array command");
        f->bytes[16]=0x5a;
        uint8_t x=0;
        check(f->dmaRead(f==&old?8:16,&x,1) && x==0x5a,"chip-address scaling");
        check(!f->dmaRead(f==&old?0x3ffe:0x7ffe,id.data(),8),"read crossing 32 KiB burst rejected");
        check(f->write32(FlashRam::Command,0xb4000000),"page buffer command");
        const std::array<uint8_t,2> in{0xc3,0xaa};
        check(f->dmaWrite(0,in.data(),in.size()),"page data");
        check(f->write32(FlashRam::Command,0xa5000501),"page 0x101 with ignored high bits");
        check(f->dirty && f->bytes[0x8080]==0xc3 && f->bytes[0x8081]==0xaa &&
              f->bytes[0x8082]==0xff,"programmed page changed");
        uint32_t status=0;
        check(f->read32(0,status) && (status&0x84)==0x84,"program status");
        check(f->write32(FlashRam::Command,0xb4000000),"second page load");
        const uint8_t overwrite=0x5a;
        check(f->dmaWrite(0,&overwrite,1) && f->write32(FlashRam::Command,0xa5000101) &&
              f->bytes[0x8080]==0x42 && f->bytes[0x8081]==0xaa,"program cannot raise bits / page reset");
        f->bytes[0x4000]=0; f->bytes[0xc000]=0;
        check(f->write32(FlashRam::Command,0x4b00017f) && f->write32(FlashRam::Command,0x78000000),"erase sector");
        check(f->bytes[0x8080]==0xff && f->bytes[0x4000]==0 && f->bytes[0xc000]==0,"sector boundaries");
        check(f->read32(0,status) && (status&0x88)==0x88,"erase status");
        check(f->write32(FlashRam::Command,0x3c000000) && f->write32(FlashRam::Command,0x78000000) &&
              f->bytes[0x4000]==0xff && f->bytes[0xc000]==0xff,"whole chip erase");
    }
    const uint8_t a=0xa5,b=0x5a;
    for(auto* f:{&old,&mei}){
        check(f->write32(FlashRam::Command,0xb4000000) && f->dmaWrite(0,&a,1) &&
              f->dmaWrite(0,&b,1),"write same internal page byte");
        uint8_t out=0xff;
        check(f->dmaRead(0,&out,1) && out==(f==&old?0x5a:0),"variant-specific internal page writes");
    }
    std::cout<<"PASS: FlashRAM ID, word/byte addressing, 32 KiB bursts, program, sector/chip erase, status\n";
}

