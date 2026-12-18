#include "transfer_pak.hpp"
#include <array>
#include <iostream>
#include <stdexcept>

int main(){
    TransferPak pak;
    std::array<uint8_t,32> block{};
    const auto require=[](bool ok){if(!ok)throw std::runtime_error("Transfer Pak fixture mismatch");};
    const auto write=[&](uint16_t a,uint8_t b){block.fill(b);require(pak.write(a,block.data()));};
    const auto read=[&](uint16_t a,uint8_t b){
        require(pak.read(a,block.data()));
        for(auto v:block)require(v==b);
    };
    read(0x8000,0);
    write(0x8000,0x84);read(0x8000,0x84);read(0xb000,0xc0);
    std::vector<uint8_t> rom(4*0x4000);
    for(unsigned i=0;i<4;++i)std::fill_n(rom.begin()+i*0x4000,0x4000,uint8_t(i+0x30));
    rom[0x147]=3;rom[0x148]=1;rom[0x149]=3;
    require(pak.insert(rom));
    read(0xb000,0x80);
    read(0xc000,0);
    write(0xb000,1);read(0xb000,0x8d);read(0xb000,0x89);
    write(0xa000,0);read(0xc000,0x30);
    write(0xe000,2);
    write(0xa000,1);read(0xc000,0x32);
    write(0xa000,0);write(0xc000,0x0a);
    write(0xa000,1);write(0xe000,1);write(0xc000,2);
    write(0xa000,2);write(0xe000,0x69);read(0xe000,0x69);
    require(pak.saveDirty() && pak.saveBytes().at(2*0x2000)==0x69);
    auto saved=pak.saveBytes();
    write(0x8000,0xfe);read(0xb000,0);read(0xe000,0);
    require(pak.insert(rom,saved));require(!pak.saveDirty());
    write(0x8000,0x84);write(0xb000,1);
    write(0xa000,2);read(0xe000,0xff);
    require(!pak.read(0xc001,block.data()));
    require(!pak.insert({0x00}));
    auto other=rom;other[0x147]=0x10;require(!pak.insert(other));
    pak.eject();read(0xc000,0xff);
    auto plain=std::vector<uint8_t>(0x8000,0xad);
    plain[0x147]=0;plain[0x148]=0;plain[0x149]=0;
    require(pak.insert(plain));write(0xa000,0);read(0xc000,0xad);
    write(0xa000,1);read(0xc000,0xad);
    auto mbc3=rom;mbc3[0x147]=0x13;
    require(pak.insert(mbc3));
    write(0xa000,0);write(0xe000,3);
    write(0xa000,1);read(0xc000,0x33);write(0xc000,8);
    write(0xa000,2);read(0xe000,0xff);
    auto mbc5=std::vector<uint8_t>(512*0x4000,0x13);
    mbc5[0x147]=0x1b;mbc5[0x148]=8;mbc5[0x149]=4;
    std::fill_n(mbc5.begin()+257*0x4000,0x4000,0xb6);
    require(pak.insert(std::move(mbc5)));
    write(0xa000,0);write(0xf000,1);
    write(0xa000,1);read(0xc000,0xb6);
    write(0xa000,0);write(0xf000,0);write(0xe000,0);
    write(0xa000,1);read(0xc000,0x13);
    std::cout<<"PASS: Transfer Pak probe, reset/status, window banking, alternate MBC reads, RAM gates and save round-trip\n";
}
