#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

// Domains and first byte: Nintendo Pro Manual Ch. 27.
// https://ultra64.ca/files/documentation/online-manuals/man-v5-2/allman52/pro-man/pro27/27-02.htm
// Three-bank layout: SaveTest-N64 hardware probe and SummerCart64 hardware map.
// https://github.com/meeq/SaveTest-N64
// https://github.com/Polprzewodnikowy/SummerCart64/blob/main/docs/01_memory_map.md
class CartridgeSram {
public:
    enum class Kind { None, K32, BankedK96, ContiguousK128 };
    static constexpr uint32_t Base = 0x08000000u;
    static constexpr uint32_t BankStride = 0x40000u;
    static constexpr std::size_t BankBytes = 32768u;
    static constexpr std::size_t bytes(Kind k) {
        switch(k){
        case Kind::K32: return BankBytes;
        case Kind::BankedK96: return 3*BankBytes;
        case Kind::ContiguousK128: return 4*BankBytes;
        default: return 0;
        }
    }
    void configure(Kind k) {
        data_.assign(bytes(k), 0);
        kind_ = k;
        dirty_ = false;
    }
    Kind kind() const {return kind_;}
    const std::vector<uint8_t>& image() const {return data_;}
    bool loadImage(const std::vector<uint8_t>& image) {
        if(image.size()!=data_.size())return false;
        data_=image;
        dirty_=false;
        return true;
    }
    bool dirty() const {return dirty_;}
    void markClean() {dirty_=false;}

    // addr is already physical; CPU aliases/alignment and PI DMA are handled
    // upstream. Raw image is byte-addressed, in increasing guest bus order.
    // No undocumented aliases or peripheral open-bus values are synthesized.
    bool read(uint32_t addr,uint8_t* out,std::size_t length) const {
        std::size_t offset=0;
        if(!offsetFor(addr,length,offset)||(length&&!out))return false;
        if(length)std::copy_n(data_.data()+offset,length,out);
        return true;
    }
    bool write(uint32_t addr,const uint8_t* in,std::size_t length) {
        std::size_t offset=0;
        if(!offsetFor(addr,length,offset)||(length&&!in))return false;
        if(length){
            auto* target=data_.data()+offset;
            if(!std::equal(in,in+length,target)){
                std::copy_n(in,length,target);
                dirty_=true;
            }
        }
        return true;
    }
private:
    Kind kind_=Kind::None;
    bool dirty_=false;
    std::vector<uint8_t> data_;
    bool offsetFor(uint32_t addr,std::size_t length,std::size_t& offset) const {
        if(addr<Base || kind_==Kind::None)return false;
        const auto delta=addr-Base;
        if(kind_==Kind::BankedK96){
            const auto bank=delta/BankStride;
            const auto within=delta%BankStride;
            if(bank>=3 || within>=BankBytes || length>BankBytes-within)return false;
            offset=bank*BankBytes+within;
            return true;
        }
        offset=delta;
        return offset<data_.size() && length<=data_.size()-offset;
    }
};
