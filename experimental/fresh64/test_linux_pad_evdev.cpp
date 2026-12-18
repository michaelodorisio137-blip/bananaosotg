#include "joybus_linux.hpp"
#include <cassert>
#include <cstdarg>
#include <cstdlib>
#include <iostream>
#include <thread>

using namespace fresh64::linux_input;
namespace {
struct Fake {bool exists=true;bool builtin=false;bool ff=false;bool started=false;bool available=false;bool down=false;bool select=false;int effect=0;int closes=0;int removals=0;};
std::array<Fake,6> pads{};
constexpr int first=110;
bool fake(int fd){return fd>=first && fd<first+int(pads.size());}
Fake& get(int fd){return pads.at(unsigned(fd-first));}
}
extern "C" int __real_open(const char*,int,...);
extern "C" int __real_close(int);
extern "C" ssize_t __real_read(int,void*,size_t);
extern "C" ssize_t __real_write(int,const void*,size_t);
extern "C" int __real_ioctl(int,unsigned long,...);
extern "C" int __wrap_open(const char* path,int flags,...){
    const char* slash=strrchr(path,'/');
    if(slash && !strncmp(slash,"/event",6) && slash[6]>='1' && slash[6]<='6' && !slash[7]){
        auto index=unsigned(slash[6]-'1');
        if(pads[index].exists)return first+int(index);
        errno=ENOENT;return -1;
    }
    if(flags&O_CREAT){
        va_list args;va_start(args,flags);const int mode=va_arg(args,int);va_end(args);
        return __real_open(path,flags,mode);
    }
    return __real_open(path,flags);
}
extern "C" int __wrap_close(int fd){
    if(!fake(fd))return __real_close(fd);
    ++get(fd).closes;return 0;
}
extern "C" int __wrap_ioctl(int fd,unsigned long request,...){
    va_list args;va_start(args,request);
    if(request==EVIOCRMFF){
        int effect=va_arg(args,int);va_end(args);
        if(!fake(fd))return __real_ioctl(fd,request,effect);
        auto& d=get(fd);assert(effect==d.effect);
        ++d.removals;return 0;
    }
    void* arg=nullptr;
    if(request==EVIOCGID)arg=va_arg(args,input_id*);
    else if(request==EVIOCSMASK)arg=va_arg(args,input_mask*);
    else if(request==EVIOCSFF)arg=va_arg(args,ff_effect*);
    else if(_IOC_NR(request)==_IOC_NR(EVIOCGNAME(1)))arg=va_arg(args,char*);
    else if(_IOC_NR(request)>=_IOC_NR(EVIOCGABS(0)) && _IOC_NR(request)<=_IOC_NR(EVIOCGABS(ABS_MAX)))
        arg=va_arg(args,input_absinfo*);
    else arg=va_arg(args,unsigned char*);
    va_end(args);
    if(!fake(fd))return __real_ioctl(fd,request,arg);
    auto& d=get(fd);
    if(!d.exists){errno=ENODEV;return -1;}
    auto set_bit=[&](unsigned bit){static_cast<unsigned char*>(arg)[bit/8]|=1u<<(bit%8);};
    if(_IOC_NR(request)==_IOC_NR(EVIOCGBIT(EV_KEY,1))){
        set_bit(fd==first+5?KEY_F1:BTN_GAMEPAD);return 0;
    }
    if(_IOC_NR(request)==_IOC_NR(EVIOCGBIT(EV_FF,1))){
        if(d.ff)set_bit(FF_RUMBLE);
        return 0;
    }
    if(_IOC_NR(request)==_IOC_NR(EVIOCGKEY(1))){
        if(d.down)set_bit(BTN_SOUTH);
        if(d.select)set_bit(BTN_SELECT);
        return 0;
    }
    if(request==EVIOCGID){
        auto* id=static_cast<input_id*>(arg);id->vendor=d.builtin?0x484b:0x1234;id->product=0x1101;
        return 0;
    }
    if(_IOC_NR(request)==_IOC_NR(EVIOCGNAME(1))){
        const char* name=d.builtin?"retrogame_joypad":"external-pad";
        std::strcpy(static_cast<char*>(arg),name);
        return int(std::strlen(name))+1;
    }
    if(request==EVIOCSFF && d.ff){
        auto* effect=static_cast<ff_effect*>(arg);
        assert(effect->type==FF_RUMBLE && effect->id==-1 && effect->replay.length>0);
        effect->id=42;d.effect=42;return 0;
    }
    errno=EINVAL;return -1;
}
extern "C" ssize_t __wrap_read(int fd,void* out,size_t size){
    if(!fake(fd))return __real_read(fd,out,size);
    auto& d=get(fd);
    if(!d.exists){errno=ENODEV;return -1;}
    if(!d.available){errno=EAGAIN;return -1;}
    d.available=false;
    input_event events[3]{};
    events[0].type=EV_KEY;events[0].code=fd==first+5?KEY_F1:BTN_SOUTH;events[0].value=d.down?1:0;
    events[1].type=EV_KEY;events[1].code=BTN_SELECT;events[1].value=d.select?1:0;
    events[2].type=EV_SYN;events[2].code=SYN_REPORT;
    assert(size>=sizeof events);
    std::memcpy(out,events,sizeof events);return sizeof events;
}
extern "C" ssize_t __wrap_write(int fd,const void* in,size_t size){
    if(!fake(fd))return __real_write(fd,in,size);
    auto& d=get(fd);
    if(!d.exists){errno=ENODEV;return -1;}
    auto* e=static_cast<const input_event*>(in);
    assert(size==sizeof *e && e->type==EV_FF && e->code==d.effect);
    d.started=e->value==1;
    return ssize_t(size);
}
int main(){
    char dirname[]="/tmp/fresh64-evdev-test.XXXXXX";
    assert(mkdtemp(dirname));
    std::array<std::string,6> paths;
    for(unsigned i=0;i<paths.size();++i){
        paths[i]=std::string(dirname)+"/event"+std::to_string(i+1);
        const int fd=__real_open(paths[i].c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);
        assert(fd>=0);
        __real_close(fd);
    }
    pads[4].builtin=true;pads[4].ff=true;pads[4].down=true;
    pads[0].down=true;
    {
        LinuxPads host(dirname,true);
        host.poll();
        auto snapshot=host.snapshot();
        for(const auto& s:snapshot)assert(s.connected);
        assert(snapshot[0].buttons==B && snapshot[1].buttons==A);
        assert(snapshot[2].buttons==0 && pads[3].closes==1); // no fifth slot
        pads[5].down=true;pads[5].available=true;
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
        host.poll();
        assert(host.takeMenu()&&!host.takeMenu()&&host.snapshot()[0].buttons==B);
        Joybus bus;pollJoybus(bus,host);
        bus.pif.fill(0xff);bus.pif[0]=1;bus.pif[1]=4;bus.pif[2]=1;bus.pif[7]=0xfe;bus.pif.back()=1;bus.exchange();
        assert(bus.pif[3]==0x40 && bus.pif[4]==0 && bus.pif[5]==0 && bus.pif[6]==0);
        pads[4].select=true;pads[4].available=true;
        assert(pollJoybus(bus,host)==1 && bus.ports[0].buttons==B);
        assert(pollJoybus(bus,host)==0);
        pads[4].select=false;pads[4].available=true;
        assert(pollJoybus(bus,host)==0);
        bus.paks[0].type=Joybus::Accessory::RumblePak;
        auto rumble=[&](bool on){
            bus.pif.fill(0xff);bus.pif[0]=35;bus.pif[1]=1;bus.pif[2]=3;
            auto addr=Joybus::addressWithCrc(0xc000);bus.pif[3]=uint8_t(addr>>8);bus.pif[4]=uint8_t(addr);
            std::fill_n(bus.pif.begin()+5,32,uint8_t(on));bus.pif[38]=0xfe;bus.pif.back()=1;
            bus.exchange();forwardRumble(bus,host);assert(pads[4].started==on);
        };
        rumble(true);rumble(false);
        assert(host.set_rumble(0,true) && pads[4].started);
        assert(host.set_rumble(0,false) && !pads[4].started);
        assert(!host.set_rumble(1,true));
        pads[0].down=false;pads[0].available=true;
        pads[2].exists=false; // third external pad unplugged
        host.poll();
        snapshot=host.snapshot();
        assert(snapshot[0].buttons==B && snapshot[1].buttons==0 && snapshot[2].connected);
        assert(snapshot[3].connected && pads[2].closes==1 && pads[3].closes==1);
        pads[4].exists=false;pads[3].exists=false;
        host.poll();
        assert(!host.snapshot()[0].connected && !host.snapshot()[3].connected);
        assert(pads[4].removals==1);
        pollJoybus(bus,host);assert(!bus.ports[0].connected&&!bus.paks[0].motor); // external pads cannot steal RG DS port 1
    }
    assert(pads[5].closes==1);
    for(const auto& p:paths)assert(unlink(p.c_str())==0);
    assert(rmdir(dirname)==0);
    std::cout<<"PASS: mocked Linux device scans, all four slots, hot unplug, and FF_RUMBLE ioctl/event path\n";
}
