#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

namespace fresh64 {
// Device protocol, independent from PI scheduling and save storage.
// Hardware reference: https://n64brew.dev/wiki/Flash
// Nintendo retail silicon IDs: https://jrra.zone/n64/doc/pro-man/pro28/28-03.htm
class FlashRam {
public:
    enum class Model : uint32_t {
        MX29L0000=0x00c20000, MX29L0001=0x00c20001, MX29L1100=0x00c2001e,
        MX29L1101A=0x00c2001d, MX29L1101B=0x00c20084, MX29L1101C=0x00c2008e,
        MN63F8MPN=0x003200f1,
    };
    static constexpr std::size_t Size=0x20000, PageSize=128;
    static constexpr uint32_t Command=0x10000;
    std::array<uint8_t,Size> bytes{};
    bool dirty=false;
    explicit FlashRam(Model model=Model::MX29L1100):model_(model){bytes.fill(0xff);reset();}
    Model model() const{return model_;}
    void reset(){
        mode_=Mode::Array;
        previous_=Mode::Array;
        page_=0;
        status_=initialStatus();
        open_=false;
        oldStatusFirst_=false;
        buffer_.fill(0xff);
    }
    void select(Model model){
        model_=model;
        reset(); // Nonvolatile array persists.
    }
    bool write32(uint32_t offset,uint32_t value){
        if(offset==Command)return instruction(value);
        if(offset>=Size || (offset&1u))return false;
        if(mode_==Mode::Status && (model_==Model::MN63F8MPN || (!offset && !value))){
            status_=initialStatus();
            return true;
        }
        if(mode_!=Mode::Buffer)return false;
        const std::array<uint8_t,4> in{
            uint8_t(value>>24),uint8_t(value>>16),uint8_t(value>>8),uint8_t(value)};
        return dmaWrite(offset,in.data(),in.size());
    }
    bool read32(uint32_t offset,uint32_t& value){
        if(offset&1u)return false;
        std::array<uint8_t,4> out{};
        if(!dmaRead(offset,out.data(),out.size()))return false;
        value=0;
        for(auto b:out)value=(value<<8)|b;
        return true;
    }
    bool dmaWrite(uint32_t offset,const uint8_t* src,std::size_t length){
        if(mode_!=Mode::Buffer || !src || !length || offset>=PageSize ||
           length>PageSize-offset)return false;
        for(std::size_t i=0;i<length;++i){
            auto& b=buffer_[offset+i];
            b=(model_==Model::MN63F8MPN)?uint8_t(b&src[i]):src[i];
        }
        return true;
    }
    bool dmaRead(uint32_t offset,uint8_t* dst,std::size_t length){
        if(!dst || !length || offset>=Size)return false;
        switch(mode_){
        case Mode::Array: {
            const auto pos=std::size_t(offset)*(wordIndexed()?2u:1u);
            if(pos>=Size || length>Size-pos || length>ReadBurst-pos%ReadBurst)return false;
            std::copy_n(bytes.data()+pos,length,dst);
            return true;
        }
        case Mode::Buffer:
            if(offset>=PageSize || length>PageSize-offset)return false;
            std::copy_n(buffer_.data()+offset,length,dst);
            return true;
        case Mode::Identity:
            if(matsushita() && offset>=Command)open_=true;
            if(open_){openBus(offset,dst,length);return true;}
            for(std::size_t i=0;i<length;++i)
                dst[i]=idByte(matsushita() && i>=8?6+i%2:i%8);
            return true;
        case Mode::Status:
            if(offset>=Command)open_=true;
            if(open_){openBus(offset,dst,length);return true;}
            for(std::size_t i=0;i<length;++i){
                if(i<2 && oldStatusFirst_)dst[i]=priorByte(offset,unsigned(i));
                else dst[i]=(i%2)?status_:0;
            }
            oldStatusFirst_=false;
            return true;
        case Mode::EraseAll:
        case Mode::EraseSector:
            return false;
        }
        return false;
    }
private:
    static constexpr std::size_t SectorSize=0x4000, ReadBurst=0x8000;
    static constexpr uint8_t Ready=0x80, ProgramOk=4, EraseOk=8;
    enum class Mode { Array, Buffer, Status, Identity, EraseAll, EraseSector };
    std::array<uint8_t,PageSize> buffer_{};
    Model model_;
    Mode mode_=Mode::Array, previous_=Mode::Array;
    uint16_t page_=0;
    uint8_t status_=Ready;
    bool open_=false, oldStatusFirst_=false;
    bool matsushita() const{return model_==Model::MN63F8MPN;}
    bool wordIndexed() const {
        return model_==Model::MX29L1100 || model_==Model::MX29L0000 || model_==Model::MX29L0001;
    }
    uint8_t initialStatus() const{return uint8_t(Ready|(wordIndexed()?EraseOk|ProgramOk:0));}
    uint8_t idByte(std::size_t i) const {
        const uint32_t word=i<4?0x11118001u:uint32_t(model_);
        return uint8_t(word>>(24-8*(i%4)));
    }
    static void openBus(uint32_t offset,uint8_t* dst,std::size_t length){
        for(std::size_t i=0;i<length;++i)dst[i]=uint8_t(offset>>((i%2)?0:8));
    }
    uint8_t priorByte(uint32_t offset,unsigned i) const{
        if(previous_==Mode::Identity)return idByte(i);
        if(previous_==Mode::Buffer && offset+i<PageSize)return buffer_[offset+i];
        if(previous_==Mode::Array)return bytes[2u*offset+i];
        return 0;
    }
    bool instruction(uint32_t command){
        const auto page=uint16_t(command&1023u);
        const auto was=mode_;
        switch(command>>24){
        case 0x3c:mode_=Mode::EraseAll;break;
        case 0x4b:page_=page;mode_=Mode::EraseSector;break;
        case 0x78:{
            if(mode_!=Mode::EraseSector && mode_!=Mode::EraseAll)return false;
            const bool all=mode_==Mode::EraseAll;
            const auto start=all?0:(page_/128)*SectorSize;
            const auto len=all?Size:SectorSize;
            std::fill_n(bytes.data()+start,len,0xff);
            dirty=true;status_|=EraseOk;mode_=Mode::Status;
            break;
        }
        case 0xa5:{
            if(mode_!=Mode::Buffer)return false;
            auto* dst=bytes.data()+page*PageSize;
            for(std::size_t i=0;i<PageSize;++i)dst[i]&=buffer_[i];
            buffer_.fill(0xff);dirty=true;status_|=ProgramOk;mode_=Mode::Status;
            break;
        }
        case 0xb4:mode_=Mode::Buffer;break;
        case 0xd2:mode_=Mode::Status;break;
        case 0xe1:mode_=Mode::Identity;break;
        case 0xf0:mode_=Mode::Array;break;
        default:return false;
        }
        open_=false;
        if(mode_==Mode::Status){
            if(was!=Mode::Status)previous_=was;
            oldStatusFirst_=(model_==Model::MX29L1100 && was!=Mode::Status);
        }
        return true;
    }
};
}

