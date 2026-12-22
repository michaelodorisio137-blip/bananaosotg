#pragma once
// Main menu owner: unique launch-scoped IPC directory, real core readiness,
// and a profile separate from emulator save/state paths.
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <sstream>
#include <sys/mman.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

namespace classic_layer {
constexpr uint32_t MAGIC=0x52594c4d, VERSION=1;
struct State { uint32_t magic,version,kind,value; };
static_assert(sizeof(State)==16,"classic layer IPC ABI");
inline bool privateDir(const std::string& p) {
    struct stat st{};
    return !lstat(p.c_str(),&st)&&S_ISDIR(st.st_mode)&&st.st_uid==geteuid()&&!(st.st_mode&077);
}
inline bool secureRead(const std::string& p,void* dst,size_t size) {
    int fd=open(p.c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0)return false;
    struct stat st{};
    bool ok=!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_uid==geteuid()&&!(st.st_mode&077)&&
       st.st_size==(off_t)size&&read(fd,dst,size)==(ssize_t)size;
    close(fd);return ok;
}
inline bool allowed(const std::string& s) {
    return s=="nes"||s=="snes"||s=="megadrive"||s=="genesis"||s=="mastersystem"||s=="sms"||s=="gamegear"||s=="gg";
}
class Link {
    std::string path_,root_;
public:
    Link()=default;
    Link(const Link&)=delete;Link& operator=(const Link&)=delete;
    ~Link(){
        if(path_.empty())return;
        for(const char* n:{"control","meta","ready"})unlink((path_+"/"+n).c_str());
        rmdir(path_.c_str());
    }
    void begin(bool enabled,const std::string& sys,const std::string& profiles) {
        if(!enabled||!allowed(sys))return;
        char d[]="/run/banana/classic-layers.XXXXXX";
        if(mkdtemp(d)){path_=d;root_=profiles;}
    }
    const std::string& dir() const{return path_;}
    void child() const {
        unsetenv("MIKEOS_LAYER_CONTROL");unsetenv("MIKEOS_LAYER_SESSION_DIR");unsetenv("MIKEOS_LAYER_PROFILE_ROOT");
        if(!path_.empty()){
            setenv("MIKEOS_LAYER_SESSION_DIR",path_.c_str(),1);
            setenv("MIKEOS_LAYER_PROFILE_ROOT",root_.c_str(),1);
        }
    }
};
class Panel {
    std::string dir_,profiles_,file_;
    State* state_=nullptr;
    unsigned count_=0,caps_=0;
    uint32_t defaults_=0;
    double next_=-1,started_=-1;
    bool failed_=false;
    const char* status_="not started";
    bool valid(uint32_t value) const {
        if(value>>(2*count_))return false;
        for(unsigned i=0;i<count_;i++){
            unsigned m=(value>>(2*i))&3;
            if(m==3||(m==2&&!(caps_&(1u<<i))))return false;
        }
        return true;
    }
public:
    Panel()=default;Panel(const Panel&)=delete;Panel& operator=(const Panel&)=delete;
    ~Panel(){clear();}
    void clear(){
        if(state_)munmap(state_,sizeof(State));
        state_=nullptr;dir_.clear();profiles_.clear();file_.clear();
        count_=caps_=defaults_=0;next_=started_=-1;failed_=false;
    }
    void begin(const std::string& dir,const std::string& profiles){
        clear();if(dir.empty()||!privateDir(dir))return;
        dir_=dir;profiles_=profiles;
    }
    bool ready()const{return state_!=nullptr;}
    const char* status() const{return status_;}
    bool error()const{return failed_;}
    unsigned count()const{return count_;}
    bool extended(unsigned i)const{return i<count_&&(caps_&(1u<<i));}
    unsigned mode(unsigned i)const{return state_&&i<count_?(__atomic_load_n(&state_->value,__ATOMIC_RELAXED)>>(2*i))&3u:0;}
    const char* name(unsigned i)const{
        static const char* nes[]={"Background","Sprites"};
        static const char* snes[]={"BG1","BG2","BG3","BG4","Sprites"};
        static const char* md[]={"Plane A","Plane B","Window","Sprites"};
        if(!state_||i>=count_)return "";
        return state_->kind==2?snes[i]:state_->kind==3?md[i]:nes[i];
    }
    bool poll(double now){
        if(state_)return false;
        if(dir_.empty()){status_="no session directory";return false;}
        if(started_<0)started_=now;
        if(now<next_)return false;
        if(now-started_>60000){dir_.clear();return false;}
        next_=now+500;
        uint32_t ack[2]{};
        if(!secureRead(dir_+"/ready",ack,sizeof ack)||ack[0]!=MAGIC){status_="awaiting core ACK";return false;}
        if(!privateDir(profiles_)){status_="invalid profile directory";return false;}
        // The metadata is fixed-format and bounded, not an arbitrary path.
        int fd=open((dir_+"/meta").c_str(),O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
        if(fd<0){status_="missing metadata";return false;}
        struct stat st{};char buf[128]{};
        bool ok=!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_uid==geteuid()&&!(st.st_mode&077)&&
           st.st_size>0&&st.st_size<(off_t)sizeof(buf)&&read(fd,buf,st.st_size)==st.st_size;
        close(fd);if(!ok){status_="metadata file invalid";return false;}
        std::istringstream in(buf);unsigned k=0,n=0,c=0,v=0;std::string hash,extra;
        if(!(in>>k>>n>>c>>v>>hash)||in>>extra||k!=ack[1]||k<1||k>5||
           n!=(k==2?5u:k==3?4u:2u)||c>>n||
           hash.size()!=64||hash.find_first_not_of("0123456789abcdef")!=std::string::npos){status_="metadata parse invalid";return false;}
        count_=n;caps_=c;defaults_=v;
        if(!valid(v)){status_="invalid defaults";return false;}
        fd=open((dir_+"/control").c_str(),O_RDWR|O_CLOEXEC|O_NOFOLLOW);
        if(fd<0)return false;
        ok=!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_uid==geteuid()&&!(st.st_mode&077)&&
           st.st_size==sizeof(State);
        State* s=ok?(State*)mmap(nullptr,sizeof(State),PROT_READ|PROT_WRITE,MAP_SHARED,fd,0):nullptr;
        close(fd);
        if(!s||s==MAP_FAILED){status_="control map failed";return false;}
        if(s->magic!=MAGIC||s->version!=VERSION||s->kind!=k||!valid(s->value)){munmap(s,sizeof(State));status_="control invalid";return false;}
        status_="ready";state_=s;file_=profiles_+"/"+std::to_string(k)+"-"+hash+".profile";
        return true;
    }
    bool set(uint32_t value){
        failed_=false;
        if(!ready()||!valid(value)){failed_=true;return false;}
        // Persist first. Only then expose a single atomic word to the core.
        // Never truncate a mapped file, never touch a ROM or game save.
        std::string tmp=file_+".new.XXXXXX";
        int fd=mkstemp(&tmp[0]);
        if(fd<0){failed_=true;return false;}
        State data{MAGIC,VERSION,state_->kind,value};
        bool ok=fchmod(fd,0600)==0&&write(fd,&data,sizeof data)==sizeof data&&fsync(fd)==0;
        if(close(fd)!=0)ok=false;
        if(ok)ok=rename(tmp.c_str(),file_.c_str())==0;
        if(!ok){unlink(tmp.c_str());failed_=true;return false;}
        __atomic_store_n(&state_->value,value,__ATOMIC_RELEASE);
        return true;
    }
    bool choose(unsigned i,unsigned m) {
        if(!ready()||i>=count_||m>2||(m==2&&!extended(i))){failed_=true;return false;}
        uint32_t v=__atomic_load_n(&state_->value,__ATOMIC_RELAXED);
        return set((v&~(3u<<(i*2)))|(m<<(i*2)));
    }
    bool reset(){return set(defaults_);}
};
} // namespace classic_layer
