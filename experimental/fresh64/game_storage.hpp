#pragma once
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>
#include <unistd.h>

// Every per-game artifact is rooted at the N64 header title (0x20..0x33)
// of the byte-order-normalized cartridge. No filename or content hash.
class GameStorage {
    std::string key;
    std::filesystem::path root;
public:
    void setTitle(const std::vector<uint8_t>& rom){
        if(rom.size()<0x34)throw std::runtime_error("Missing N64 cartridge title");
        std::size_t first=0x20,last=0x34;
        while(first<last && (rom[last-1]==' ' || !rom[last-1]))--last;
        while(first<last && (rom[first]==' ' || !rom[first]))++first;
        key.clear();
        constexpr char hex[]="0123456789ABCDEF";
        for(std::size_t i=first;i<last;++i){
            const unsigned c=rom[i];
            if((c>='a' && c<='z')||(c>='A' && c<='Z')||(c>='0' && c<='9')||
               c=='-'||c=='_'||c==' ')key+=char(c);
            else{key+='%';key+=hex[c>>4];key+=hex[c&15];}
        }
    }
    void bind(std::filesystem::path folder){root=std::move(folder);}
    bool available() const {return !root.empty() && !key.empty();}
    std::filesystem::path file(const std::string& leaf) const {
        if(!available() || leaf.empty() || leaf=="." || leaf==".." ||
           leaf.find_first_of("/\\:")!=std::string::npos)
            throw std::runtime_error("Invalid per-game storage path or missing ROM title");
        return root/key/leaf;
    }
    bool read(const std::string& leaf,uint8_t* out,std::size_t size) const {
        const auto path=file(leaf);
        std::ifstream in(path,std::ios::binary);
        if(!in){
            if(!std::filesystem::exists(path))return false;
            throw std::runtime_error("Unable to open "+path.string());
        }
        std::vector<uint8_t> temp(size);
        in.read(reinterpret_cast<char*>(temp.data()),size);
        if(!in || in.peek()!=EOF || in.bad())
            throw std::runtime_error("Wrong save size or read error: "+path.string());
        std::copy(temp.begin(),temp.end(),out);
        return true;
    }
    void write(const std::string& leaf,const uint8_t* data,std::size_t size) const {
        const auto path=file(leaf);
        std::filesystem::create_directories(path.parent_path());
        const auto pattern=path.string()+".XXXXXX";
        std::vector<char> tmp(pattern.begin(),pattern.end());tmp.push_back(0);
        int fd=::mkstemp(tmp.data());
        if(fd<0)throw std::system_error(errno,std::generic_category(),"Cannot stage game save");
        try{
            while(size){
                const auto n=::write(fd,data,size);
                if(n<0 && errno==EINTR)continue;
                if(n<=0)throw std::system_error(n<0?errno:EIO,std::generic_category(),"Cannot write game save");
                data+=n;size-=std::size_t(n);
            }
            if(::fsync(fd)!=0)throw std::system_error(errno,std::generic_category(),"Cannot sync game save");
            const int closed=::close(fd);fd=-1;
            if(closed!=0)throw std::system_error(errno,std::generic_category(),"Cannot close game save");
            std::filesystem::rename(tmp.data(),path);
        }catch(...){
            if(fd>=0)::close(fd);
            ::unlink(tmp.data());
            throw;
        }
    }
};
