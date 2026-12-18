#include "cartridge_sram.hpp"
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>
static void require(bool condition){if(!condition)throw std::runtime_error("SRAM fixture assertion failed");}
int main(){
    using Kind=CartridgeSram::Kind;
    CartridgeSram ram;
    std::array<uint8_t,4> src={0x12,0x34,0x56,0x78}, dst{};
    require(!ram.read(0x08000000,dst.data(),dst.size()));
    ram.configure(Kind::K32);
    require(ram.image().size()==32768 && !ram.dirty());
    require(ram.write(0x08000001,src.data(),src.size()) && ram.dirty());
    require(ram.image()[1]==0x12 && ram.image()[4]==0x78);
    ram.markClean();
    require(ram.write(0x08000001,src.data(),src.size()) && !ram.dirty());
    require(!ram.write(0x08007ffe,src.data(),src.size()) && !ram.dirty());
    require(!ram.read(0x08008000,dst.data(),1) && !ram.read(0x08040000,dst.data(),1));
    require(!ram.write(0x07ffffff,src.data(),1) && !ram.read(0xffffffff,dst.data(),1));
    require(!ram.read(0x08000000,dst.data(),std::numeric_limits<std::size_t>::max()));
    require(ram.read(0x08000001,dst.data(),dst.size()) && dst==src);
    const auto backup=ram.image();
    ram.configure(Kind::BankedK96);
    require(ram.image().size()==98304 && !ram.loadImage(backup));
    for(unsigned i=0;i<3;++i){
        const auto bank=0x08000000u+i*0x40000u;
        require(ram.write(bank,src.data()+i,1));
        require(ram.image()[i*32768]==src[i]);
        require(!ram.read(bank+32768,dst.data(),1));
        require(!ram.read(bank+32767,dst.data(),2));
    }
    require(!ram.write(0x080c0000,src.data(),1));
    CartridgeSram reopened;
    reopened.configure(Kind::BankedK96);
    require(reopened.loadImage(ram.image()) && !reopened.dirty());
    require(reopened.read(0x08080000,dst.data(),1) && dst[0]==0x56);
    ram.configure(Kind::ContiguousK128);
    require(ram.image().size()==131072);
    require(ram.write(0x0801fffc,src.data(),src.size()));
    require(ram.read(0x0801fffc,dst.data(),dst.size()) && dst==src);
    require(!ram.read(0x08020000,dst.data(),1));
    std::cout<<"PASS: 32K SRAM, three distinct 32K banks, 128K homebrew, byte order and image round-trip\n";
}
