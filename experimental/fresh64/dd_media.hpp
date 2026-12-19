#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>
namespace fresh64::dd {
using Bytes=std::vector<uint8_t>;
inline uint32_t be(const Bytes& b,size_t p,unsigned n=4){
    if(p>b.size()||n>b.size()-p)throw std::runtime_error("64DD metadata outside image");
    uint32_t v=0;for(unsigned i=0;i<n;++i)v=(v<<8)|b[p+i];return v;
}
inline uint32_t crc32(const uint8_t* p,size_t n){
    uint32_t c=~0u;while(n--){c^=*p++;for(unsigned i=0;i<8;++i)c=(c>>1)^(0xedb88320u&uint32_t(0-int(c&1)));}return ~c;
}
struct Ipl {
    static constexpr uint32_t Base=0x06000000u,Size=0x400000u;
    Bytes bytes;
    void load(Bytes b){
        if(b.size()!=Size)throw std::runtime_error("64DD IPL must be exactly 4 MiB");
        const auto magic=be(b,0);
        if(magic==0x27804007u){for(size_t i=0;i<b.size();i+=2)std::swap(b[i],b[i+1]);}
        else if(magic==0x40072780u){for(size_t i=0;i<b.size();i+=4){std::swap(b[i],b[i+3]);std::swap(b[i+1],b[i+2]);}}
        if(be(b,0)!=0x80270740u || be(b,8)!=0x80260000u)throw std::runtime_error("Unsupported 64DD IPL header");
        bytes=std::move(b);
    }
    bool read(uint32_t addr,uint8_t* out,size_t n)const{
        if(addr<Base || bytes.empty())return false;
        const size_t at=addr-Base;
        if(at>bytes.size()||n>bytes.size()-at)return false;
        std::copy_n(bytes.data()+at,n,out);return true;
    }
};
// Logical NDD, retail type 6 (ROM-only). Physical geometry is the documented
// two-head type-6 layout with the synthetic launcher disk's explicit defect map.
class Disk {
public:
    static constexpr size_t Size=0x3dec800u, Blocks=4316, FirstUser=24, FirstBlock=232*85;
    static constexpr uint32_t LauncherEntry=0x80000400u;
    static constexpr std::array<unsigned,8> tracks={158,158,149,149,149,149,149,114};
    static constexpr std::array<unsigned,9> sectorBytes={232,216,208,192,176,160,144,128,112};
    struct Block {size_t offset;unsigned sectorSize,head,track,physicalBlock;};
    Bytes bytes;std::vector<Block> blocks;
    uint32_t entry=0;unsigned initialBlocks=0;
    bool launcher=false;
    void load(Bytes b){
        if(b.size()!=Size)throw std::runtime_error("Expected logical NDD size 0x3dec800");
        if(be(b,0)!=0x2263ee56u || b[4]!=0x10 || b[5]!=0x16)
            throw std::runtime_error("Expected formatted US retail type-6 logical NDD (format/type 0x16)");
        // Both primary system data and redundant copy must be bit-identical.
        if(!std::equal(b.begin(),b.begin()+232,b.begin()+8*FirstBlock))throw std::runtime_error("NDD system copy mismatch");
        initialBlocks=be(b,6,2);entry=be(b,0x1c);
        if(!initialBlocks || (entry&3) || entry<0x80000400u || entry>=0x80800000u)
            throw std::runtime_error("Invalid NDD boot span");
        blocks.clear();size_t offset=0;
        unsigned starts[8]{};for(unsigned i=1;i<8;++i)starts[i]=starts[i-1]+tracks[i-1];
        for(unsigned head=0;head<2;++head){
            for(unsigned zi=0;zi<8;++zi){
                const unsigned z=head?7-zi:zi,di=head*8+z;
                const unsigned lo=di?b[7+di]:0,hi=b[8+di];
                if(hi<lo || hi-lo!=12 || hi>192)throw std::runtime_error("Invalid NDD zone defect table");
                std::array<bool,158> defective{};
                for(unsigned j=lo;j<hi;++j){unsigned t=b[0x20+j];if(t>=tracks[z]||defective[t])throw std::runtime_error("Invalid NDD defect track");defective[t]=true;}
                unsigned logicalTrack=0;
                for(unsigned j=0;j<tracks[z];++j){
                    const unsigned t=head?tracks[z]-1-j:j;if(defective[t])continue;
                    for(unsigned k=0;k<2;++k){
                        const unsigned size=sectorBytes[z+head];
                        blocks.push_back({offset,size,head,starts[z]+t,k^(logicalTrack&1)});
                        offset+=size*85;
                    }
                    ++logicalTrack;
                }
            }
        }
        if(blocks.size()!=Blocks || offset!=Size || initialBlocks>Blocks-FirstUser)
            throw std::runtime_error("Invalid NDD geometry");
        const auto loadSize=blocks[FirstUser+initialBlocks-1].offset+85*blocks[FirstUser+initialBlocks-1].sectorSize-blocks[FirstUser].offset;
        if(loadSize>0x80800000u-entry)throw std::runtime_error("NDD boot span exceeds RDRAM");
        launcher=be(b,14*FirstBlock)==0x4d363442u; // original M64B disk identifier
        bytes=std::move(b);
    }
    size_t bootBytes()const{
        const auto& last=blocks.at(FirstUser+initialBlocks-1);
        return last.offset+85*last.sectorSize-blocks.at(FirstUser).offset;
    }
    const uint8_t* bootData()const{return bytes.data()+blocks.at(FirstUser).offset;}
    int find(unsigned head,unsigned track,unsigned physicalBlock)const{
        for(size_t i=0;i<blocks.size();++i){const auto& b=blocks[i];if(b.head==head&&b.track==track&&b.physicalBlock==physicalBlock)return int(i);}return -1;
    }
    bool readSector(unsigned lba,unsigned sector,uint8_t* out,size_t n)const{
        if(lba>=blocks.size()||sector>=85)return false;
        // The documented retail probe and reserved/error blocks fail.
        if(lba==2||lba==3||lba==10||lba==11||lba==12||(lba>=16&&lba<24))return false;
        const auto& b=blocks[lba];if(n!=b.sectorSize)return false;
        std::copy_n(bytes.data()+b.offset+sector*n,n,out);return true;
    }
};
enum class Stage { Off, DiskIpl3, DiskIplApplication, DiskApplication, Launcher, CartridgeIpl3, CartridgeApplication };
inline const char* stageName(Stage s){
    switch(s){case Stage::Off:return "off";case Stage::DiskIpl3:return "64DD IPL3";case Stage::DiskIplApplication:return "64DD IPL application";
    case Stage::DiskApplication:return "64DD disk application";
    case Stage::Launcher:return "NDD launcher";case Stage::CartridgeIpl3:return "cartridge IPL3";case Stage::CartridgeApplication:return "cartridge application";}return "unknown";
}
inline uint8_t cartSeed(uint32_t fingerprint){
    switch(fingerprint){case 0x6170a4a1u:case 0x90bb6cb5u:case 0x009e9ea3u:return 0x3f;
    case 0x0b050ee0u:return 0x78;case 0x98bc2c86u:return 0x91;case 0xacc8580au:return 0x85;
    default:throw std::runtime_error("Unknown cartridge IPL3 CIC fingerprint");}
}
}
