#pragma once
#include "install.h"
#include <memory>
namespace azeez::mods {
// Own this for the whole child-process lifetime, including waitpid. The stem
// remains the original stem for emulators that derive saves from the basename.
class Session {
    std::string dir_, path_;
public:
    explicit Session(const std::string& runtime,const std::string& original,
                     const std::string& patch,uint32_t sourceCRC,uint32_t patchCRC){
        auto name=original.substr(original.find_last_of('/')+1);
        if(name.empty()||name=="."||name==".."||name.size()>240||
            name.find_first_of("\r\n")!=std::string::npos||
            name.find('\0')!=std::string::npos)
            throw std::runtime_error("invalid ROM name");
        dir_=runtime+"/mikeos-mod-XXXXXX";
        if(!mkdtemp(&dir_[0]))throw std::runtime_error("cannot create private patch session");
        try{
            path_=dir_+"/"+name;
            install(original,patch,path_,sourceCRC,patchCRC);
        }catch(...){ if(!path_.empty())unlink(path_.c_str()); rmdir(dir_.c_str()); throw; }
    }
    Session(const Session&)=delete;
    Session& operator=(const Session&)=delete;
    ~Session(){unlink(path_.c_str());rmdir(dir_.c_str());}
    const std::string& rom() const{return path_;}
};
}
