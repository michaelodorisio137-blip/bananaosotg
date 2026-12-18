#pragma once
#include <cstdint>
#include <charconv>
#include <istream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fresh64 {
// Original, limited GameShark button decoder. No auto-downloaded cheat codes.
// Supported code types: 88 (8-bit GS write), 89 (16-bit GS write).
class GsButton {
    struct Code {uint32_t address;uint16_t value;uint8_t width;};
    std::vector<Code> codes_;
    static uint32_t hex(const std::string& token,unsigned digits){
        uint32_t n=0;
        auto r=std::from_chars(token.data(),token.data()+token.size(),n,16);
        if(token.size()!=digits||r.ec!=std::errc{}||r.ptr!=token.data()+token.size())
            throw std::runtime_error("Invalid GS hex code");
        return n;
    }
public:
    std::size_t size()const{return codes_.size();}
    void clear(){codes_.clear();}
    void load(std::istream& input,std::size_t ramSize){
        std::vector<Code> staged;
        std::string line;
        while(std::getline(input,line)){
            line.resize(line.find('#')==std::string::npos?line.size():line.find('#'));
            std::istringstream row(line);std::string address,value,extra;
            if(!(row>>address))continue;
            if(!(row>>value)||(row>>extra))throw std::runtime_error("Expected GS address and value");
            const auto raw=hex(address,8),v=hex(value,4),type=raw>>24;
            const auto addr=raw&0xffffffu;
            const unsigned width=type==0x88?1:type==0x89?2:0;
            if(!width||(addr&(width-1))||addr>ramSize||width>ramSize-addr||(width==1&&v>255))
                throw std::runtime_error("Unsupported or out-of-range GS button code");
            if(staged.size()==1024)throw std::runtime_error("Too many GS button codes");
            staged.push_back({addr,uint16_t(v),uint8_t(width)});
        }
        if(input.bad())throw std::runtime_error("Unable to read GS button configuration");
        codes_.swap(staged);
    }
    template<class Write>void press(Write&& write)const{
        for(const auto& c:codes_)write(c.address,c.value,c.width);
    }
};
}
