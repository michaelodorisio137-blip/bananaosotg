#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

// Transfer Pak accessory blocks, after Joybus address/CRC handling.
// Register protocol: libdragon TPAK API and TransferBoy hardware notes.
// Cartridge decoding: Pan Docs, The Cartridge Header / MBC1 / MBC3 / MBC5.
class TransferPak {
    enum class Mapper { plain, mbc1, mbc3, mbc5 };
    std::vector<uint8_t> rom_, ram_;
    Mapper mapper_=Mapper::plain;
    unsigned romBank_=1, aux_=0, mode_=0, bank_=0, reset_=0;
    bool power_=false, access_=false, ramEnabled_=false, dirty_=false;

    void resetMapper() {
        romBank_=1; aux_=0; mode_=0; ramEnabled_=mapper_==Mapper::plain;
    }
    size_t ramIndex(unsigned addr) const {
        if(!ramEnabled_ || addr<0xa000 || addr>=0xc000 || ram_.empty())
            return ram_.size();
        const unsigned bank=mapper_==Mapper::mbc1?(mode_?aux_:0):aux_;
        if(mapper_==Mapper::mbc3 && bank>3)return ram_.size();
        return (size_t(bank)*0x2000u + addr-0xa000u) & (ram_.size()-1);
    }
    uint8_t cartRead(unsigned addr) const {
        if(rom_.empty())return 0xff;
        if(addr<0x8000){
            unsigned page=addr<0x4000?0:romBank_;
            if(mapper_==Mapper::mbc1){
                if(addr>=0x4000 || mode_)page|=aux_<<5;
            }
            return rom_[(size_t(page)*0x4000u+(addr&0x3fff)) & (rom_.size()-1)];
        }
        const size_t idx=ramIndex(addr);
        return idx<ram_.size()?ram_[idx]:0xff;
    }
    void cartWrite(unsigned addr,uint8_t value) {
        if(rom_.empty())return;
        if(addr>=0x8000){
            const size_t idx=ramIndex(addr);
            if(idx<ram_.size() && ram_[idx]!=value){ram_[idx]=value;dirty_=true;}
        }else if(mapper_!=Mapper::plain){
            if(addr<0x2000)ramEnabled_=(value&15)==10;
            else if(addr<0x4000){
                if(mapper_==Mapper::mbc5){
                    if(addr<0x3000)romBank_=(romBank_&0x100)|value;
                    else romBank_=(romBank_&255)|((value&1)<<8);
                }else{
                    romBank_=value&(mapper_==Mapper::mbc1?31:127);
                    if(!romBank_)romBank_=1;
                }
            }else if(addr<0x6000)aux_=value&(mapper_==Mapper::mbc1?3:15);
            else if(mapper_==Mapper::mbc1)mode_=value&1;
        }
    }
public:
    bool insert(std::vector<uint8_t> rom,std::vector<uint8_t> save={}) {
        if(rom.size()<0x8000 || rom[0x148]>8 || rom.size()!=(size_t(0x8000)<<rom[0x148]))
            return false;
        Mapper mapper;
        bool needsRam;
        switch(rom[0x147]){
        case 0x00: mapper=Mapper::plain;needsRam=false;break;
        case 0x08: case 0x09: mapper=Mapper::plain;needsRam=true;break;
        case 0x01: mapper=Mapper::mbc1;needsRam=false;break;
        case 0x02: case 0x03: mapper=Mapper::mbc1;needsRam=true;break;
        case 0x11: mapper=Mapper::mbc3;needsRam=false;break;
        case 0x12: case 0x13: mapper=Mapper::mbc3;needsRam=true;break;
        case 0x19: mapper=Mapper::mbc5;needsRam=false;break;
        case 0x1a: case 0x1b: mapper=Mapper::mbc5;needsRam=true;break;
        default:return false;
        }
        constexpr size_t sizes[]={0,0,8192,32768,131072,65536};
        const unsigned code=rom[0x149];
        if(code>=sizeof sizes/sizeof *sizes || needsRam!=(sizes[code]!=0))return false;
        const auto n=sizes[code];
        if((mapper==Mapper::plain && (rom.size()!=0x8000 || n>8192)) ||
           ((mapper==Mapper::mbc1 || mapper==Mapper::mbc3) &&
            (rom.size()>0x200000 || n>32768)))return false;
        if(!save.empty() && save.size()!=n)return false;
        if(save.empty())save.assign(n,0xff);
        mapper_=mapper;rom_=std::move(rom);ram_=std::move(save);
        dirty_=false;resetMapper();return true;
    }
    void eject() {rom_.clear();ram_.clear();dirty_=false;resetMapper();}
    const std::vector<uint8_t>& saveBytes() const {return ram_;}
    bool saveDirty() const {return dirty_;}
    void markSaveClean() {dirty_=false;}
    bool read(uint16_t addr,uint8_t* out) {
        if(!out || (addr&31))return false;
        uint8_t byte=0;
        if(power_){
            if(addr<0x2000 || (addr>=0x8000 && addr<0xa000))byte=0x84;
            else if((addr>=0x2000 && addr<0x3000) || (addr>=0xa000 && addr<0xb000))byte=uint8_t(bank_);
            else if((addr>=0x3000 && addr<0x4000) || (addr>=0xb000 && addr<0xc000)){
                byte=uint8_t(0x80 | (rom_.empty()?0x40:0) | (reset_<<2) | unsigned(access_));
                if(reset_==3 || (!access_ && reset_))--reset_;
            }else if(addr>=0xc000 && access_){
                const unsigned gb=bank_*0x4000u + (addr-0xc000);
                for(unsigned i=0;i<32;++i)out[i]=cartRead(gb+i);
                return true;
            }
        }
        std::fill_n(out,32,byte);return true;
    }
    bool write(uint16_t addr,const uint8_t* data) {
        if(!data || (addr&31))return false;
        const unsigned v=data[0];
        if(addr>=0x8000 && addr<0xa000){
            if(v==0x84 && !power_){power_=true;access_=false;bank_=3;reset_=0;}
            else if(v==0xfe){power_=false;access_=false;}
        }else if(power_ && addr>=0xa000 && addr<0xb000)bank_=v<4?v:0;
        else if(power_ && addr>=0xb000 && addr<0xc000){
            if((v&1) && !access_){reset_=3;resetMapper();}
            access_=(v&1)!=0;
        }else if(power_ && access_ && addr>=0xc000){
            const unsigned gb=bank_*0x4000u + (addr-0xc000);
            for(unsigned i=0;i<32;++i)cartWrite(gb+i,data[i]);
        }
        return true;
    }
};
