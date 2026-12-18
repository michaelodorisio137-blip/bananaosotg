#pragma once

#include <algorithm>
#include <array>
#include <bitset>
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <string>
#include <sys/ioctl.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace fresh64::linux_input {

struct Snapshot {
    bool connected=false;
    std::uint16_t buttons=0;
    std::int8_t x=0,y=0;
    bool gs=false,filter=false;
};

enum : std::uint16_t {
    A=0x8000, B=0x4000, Z=0x2000, Start=0x1000,
    Up=0x0800, Down=0x0400, Left=0x0200, Right=0x0100,
    L=0x0020, R=0x0010, CUp=0x0008, CDown=0x0004, CLeft=0x0002, CRight=0x0001
};

class PadEvents {
    struct Axis { int minimum=0, maximum=0, flat=0, value=0; };
    std::array<Axis,ABS_CNT> abs{};
    std::bitset<KEY_CNT> keys;
    Snapshot published;
    bool builtin=false, dropped=false;
    bool menuDown=false,menuPending=false;
    std::uint16_t masked=0;
    unsigned gsPresses=0,filterPresses=0;
    static int mapped_axis(const Axis& a) {
        if(a.maximum<=a.minimum)return 0;
        const auto min=std::int64_t(a.minimum), max=std::int64_t(a.maximum);
        const auto mid=min+(max-min)/2;
        const auto delta=std::int64_t(a.value)-mid;
        const auto half=delta<0?mid-min:max-mid;
        const auto dead=std::min(std::max<std::int64_t>(a.flat,half/8),half);
        const auto mag=delta<0?-delta:delta;
        if(mag<=dead || half<=dead)return 0;
        const auto amount=std::min<std::int64_t>(80,(mag-dead)*80/(half-dead));
        return int(delta<0?-amount:amount);
    }
    bool trigger(unsigned axis) const {
        const auto& a=abs[axis];
        return a.maximum>a.minimum &&
            2*(std::int64_t(a.value)-a.minimum)>std::int64_t(a.maximum)-a.minimum;
    }
    void publish() {
        std::uint16_t b=0;
        auto set=[&](bool pressed,std::uint16_t mask){if(pressed)b|=mask;};
        set(keys[builtin?BTN_EAST:BTN_SOUTH],A);
        set(keys[builtin?BTN_SOUTH:BTN_EAST] || keys[builtin?BTN_NORTH:BTN_WEST],B);
        set(keys[builtin?BTN_WEST:BTN_NORTH] || keys[BTN_TL2] || keys[BTN_TR2] || (!builtin && (trigger(ABS_Z)||trigger(ABS_RZ))),Z);
        set(keys[BTN_START],Start);
        set(keys[BTN_DPAD_UP] || abs[ABS_HAT0Y].value<0,Up);
        set(keys[BTN_DPAD_DOWN] || abs[ABS_HAT0Y].value>0,Down);
        set(keys[BTN_DPAD_LEFT] || abs[ABS_HAT0X].value<0,Left);
        set(keys[BTN_DPAD_RIGHT] || abs[ABS_HAT0X].value>0,Right);
        set(keys[BTN_TL],L);set(keys[BTN_TR],R);
        const int cx=mapped_axis(abs[ABS_RX]),cy=mapped_axis(abs[ABS_RY]);
        // C-buttons are exclusively the four right-stick directions.
        set(cy<=-44,CUp);set(cy>=44,CDown);
        set(cx<=-44,CLeft);set(cx>=44,CRight);
        const bool gs=keys[BTN_SELECT];
        if(gs&&!published.gs)++gsPresses;
        const bool filter=keys[BTN_THUMBL];
        if(filter&&!published.filter)++filterPresses;
        const bool menu=keys[BTN_MODE]||keys[KEY_F1]||(builtin&&keys[BTN_THUMBR]);
        menuPending|=menu&&!menuDown;
        menuDown=menu;
        masked&=b;
        published={true,std::uint16_t(b&~masked),std::int8_t(mapped_axis(abs[ABS_X])),std::int8_t(-mapped_axis(abs[ABS_Y])),gs,filter};
    }
public:
    void connect(bool is_builtin) {disconnect();builtin=is_builtin;publish();}
    void disconnect(){abs={};keys.reset();published={};builtin=false;dropped=false;gsPresses=filterPresses=0;
        menuPending=menuDown=false;masked=0;}
    void axis(unsigned code,const input_absinfo& a) {
        if(code<ABS_CNT)abs[code]={a.minimum,a.maximum,a.flat,a.value};
    }
    void key(unsigned code,bool down){if(code<KEY_CNT)keys[code]=down;}
    void resynced(){dropped=false;if(published.connected)publish();}
    // A true return requests EVIOCGKEY/EVIOCGABS before further events.
    bool feed(const input_event& e) {
        if(!published.connected)return false;
        if(e.type==EV_SYN && e.code==SYN_DROPPED){dropped=true;return false;}
        if(dropped)return e.type==EV_SYN && e.code==SYN_REPORT;
        if(e.type==EV_KEY)key(e.code,e.value!=0);
        else if(e.type==EV_ABS && e.code<ABS_CNT)abs[e.code].value=e.value;
        else if(e.type==EV_SYN && e.code==SYN_REPORT)publish();
        return false;
    }
    Snapshot snapshot() const{return published;}
    bool takeMenu(){return std::exchange(menuPending,false);}
    void endMenu(){
        masked|=published.buttons&(Up|Down|A|B|Start);
        published.buttons&=~masked;
        gsPresses=filterPresses=0;
        menuPending=false;
    }
    unsigned takeGsPresses(){const auto n=gsPresses;gsPresses=0;return n;}
    unsigned takeFilterPresses(){const auto n=filterPresses;filterPresses=0;return n;}
};

class LinuxPads {
    using Clock=std::chrono::steady_clock;
    static constexpr std::array<unsigned,10> axes={ABS_X,ABS_Y,ABS_RX,ABS_RY,ABS_Z,ABS_RZ,
        ABS_HAT0X,ABS_HAT0Y,ABS_HAT1X,ABS_HAT1Y};
    struct Slot {
        int fd=-1, effect=-1;
        bool can_rumble=false, want_rumble=false;
        Clock::time_point next_rumble{};
        std::string path;
        PadEvents events;
    };
    struct Candidate {int fd=-1;bool builtin=false,can_rumble=false;std::string path;};
    std::array<Slot,4> slots;
    // The board can put its function button on a separate gpio-keys node.
    // Keep those nodes out of all four Joybus ports.
    std::vector<Slot> menuKeys;
    Clock::time_point nextMenuPoll{};
    std::string directory;
    bool reserveBuiltinPort=false;
    Clock::time_point next_scan{};
    template<std::size_t N>
    static bool bit(const std::array<unsigned char,N>& bits,unsigned n){
        return n/8<N && (bits[n/8]&(1u<<(n%8)));
    }
    static bool read_state(Slot& s){
        std::array<unsigned char,(KEY_CNT+7)/8> keys{};
        if(ioctl(s.fd,EVIOCGKEY(keys.size()),keys.data())<0)return false;
        for(unsigned i=0;i<KEY_CNT;++i)s.events.key(i,bit(keys,i));
        for(unsigned axis:axes){
            input_absinfo a{};
            if(ioctl(s.fd,EVIOCGABS(axis),&a)>=0)s.events.axis(axis,a);
        }
        s.events.resynced();
        return true;
    }
    static bool play(int fd,int effect,bool start){
        input_event event{};
        event.type=EV_FF;event.code=std::uint16_t(effect);event.value=start?1:0;
        ssize_t n;
        do{n=write(fd,&event,sizeof event);}while(n<0 && errno==EINTR);
        return n==sizeof event;
    }
    static void close_slot(Slot& s){
        if(s.effect>=0){play(s.fd,s.effect,false);ioctl(s.fd,EVIOCRMFF,s.effect);}
        if(s.fd>=0)close(s.fd);
        s=Slot{};
    }
    Candidate open_pad(std::string path){
        bool rw=true;
        int fd=open(path.c_str(),O_RDWR|O_NONBLOCK|O_CLOEXEC);
        if(fd<0){rw=false;fd=open(path.c_str(),O_RDONLY|O_NONBLOCK|O_CLOEXEC);}
        if(fd<0)return {};
        std::array<unsigned char,(KEY_CNT+7)/8> keys{};
        if(ioctl(fd,EVIOCGBIT(EV_KEY,keys.size()),keys.data())<0){close(fd);return {};}
        if(!bit(keys,BTN_GAMEPAD)){
            if(!reserveBuiltinPort||(!bit(keys,BTN_MODE)&&!bit(keys,KEY_F1))){close(fd);return {};}
            keys.fill(0);
            for(unsigned k:{BTN_MODE,KEY_F1})keys[k/8]|=1u<<(k%8);
            input_mask mask{EV_KEY,unsigned(keys.size()),reinterpret_cast<uintptr_t>(keys.data())};
            ioctl(fd,EVIOCSMASK,&mask);
            auto& node=menuKeys.emplace_back();
            node.fd=fd;node.path=std::move(path);node.events.connect(false);
            if(!read_state(node)){close_slot(node);menuKeys.pop_back();}
            else node.events.takeMenu();
            return {};
        }
        input_id id{};
        char name[128]{};
        const bool builtin=ioctl(fd,EVIOCGID,&id)>=0 && ioctl(fd,EVIOCGNAME(sizeof name),name)>=0 &&
            id.vendor==0x484b && id.product==0x1101 && std::strncmp(name,"retrogame_joypad",sizeof name)==0;
        std::array<unsigned char,(FF_CNT+7)/8> effects{};
        const bool ff=rw && ioctl(fd,EVIOCGBIT(EV_FF,effects.size()),effects.data())>=0 && bit(effects,FF_RUMBLE);
        return {fd,builtin,ff,std::move(path)};
    }
    void scan(){
        DIR* dir=opendir(directory.c_str());
        if(!dir)return;
        std::vector<Candidate> candidates;
        while(const auto* entry=readdir(dir)){
            std::string name=entry->d_name;
            if(name.compare(0,5,"event") || name.size()==5 ||
               name.find_first_not_of("0123456789",5)!=std::string::npos)continue;
            std::string path=directory+"/"+name;
            if(std::any_of(slots.begin(),slots.end(),[&](const Slot& s){return s.path==path;}))continue;
            if(std::any_of(menuKeys.begin(),menuKeys.end(),[&](const Slot& s){return s.path==path;}))continue;
            auto c=open_pad(std::move(path));
            if(c.fd>=0)candidates.push_back(std::move(c));
        }
        closedir(dir);
        std::sort(candidates.begin(),candidates.end(),[](const Candidate& a,const Candidate& b){
            if(a.builtin!=b.builtin)return a.builtin;
            return a.path.size()!=b.path.size()?a.path.size()<b.path.size():a.path<b.path;
        });
        for(auto& c:candidates){
            auto begin=slots.begin(),end=slots.end();
            if(reserveBuiltinPort){if(c.builtin)end=begin+1;else ++begin;}
            auto s=std::find_if(begin,end,[](const Slot& v){return v.fd<0;});
            if(s==end){close(c.fd);continue;}
            s->fd=c.fd;s->path=std::move(c.path);s->can_rumble=c.can_rumble;
            s->events.connect(c.builtin);
            if(!read_state(*s))close_slot(*s);
            else s->events.takeMenu(); // Don't pause on a key held at launch.
        }
    }
    static bool pump(Slot& s){
        input_event batch[32];
        for(unsigned count=0;count<16;++count){
            const auto n=read(s.fd,batch,sizeof batch);
            if(n<0){
                if(errno==EINTR)continue;
                return errno==EAGAIN || errno==EWOULDBLOCK;
            }
            if(n==0 || n%sizeof(input_event))return false;
            for(std::size_t j=0;j<std::size_t(n)/sizeof(input_event);++j)
                if(s.events.feed(batch[j])){if(!read_state(s))return false;break;}
        }
        return true;
    }
    static bool tick_rumble(Slot& s,Clock::time_point now){
        if(!s.want_rumble || now<s.next_rumble)return true;
        if(!play(s.fd,s.effect,true))return false;
        s.next_rumble=now+std::chrono::milliseconds(900);
        return true;
    }
public:
    explicit LinuxPads(std::string input_directory="/dev/input",bool reserve_builtin=false):directory(std::move(input_directory)),reserveBuiltinPort(reserve_builtin){}
    ~LinuxPads(){for(auto& s:slots)close_slot(s);for(auto& s:menuKeys)close_slot(s);}
    LinuxPads(const LinuxPads&)=delete;
    LinuxPads& operator=(const LinuxPads&)=delete;
    void poll(){
        const auto now=Clock::now();
        for(auto& s:slots){
            if(s.fd<0)continue;
            if(!pump(s)){close_slot(s);next_scan=now;continue;}
            if(!tick_rumble(s,now))s.want_rumble=false;
        }
        if(now>=nextMenuPoll){
            for(auto it=menuKeys.begin();it!=menuKeys.end();){
                if(pump(*it)){++it;continue;}
                close_slot(*it);it=menuKeys.erase(it);next_scan=now;
            }
            nextMenuPoll=now+std::chrono::milliseconds(5);
        }
        if(now>=next_scan){
            if((reserveBuiltinPort&&menuKeys.empty())||std::any_of(slots.begin(),slots.end(),[](const Slot& s){return s.fd<0;}))scan();
            next_scan=now+std::chrono::milliseconds(500);
        }
    }
    std::array<Snapshot,4> snapshot() const{
        std::array<Snapshot,4> result{};
        for(unsigned i=0;i<4;++i)result[i]=slots[i].events.snapshot();
        return result;
    }
    unsigned takeGsPresses(unsigned port){return port<slots.size()?slots[port].events.takeGsPresses():0;}
    bool takeMenu(){
        bool pressed=slots[0].events.takeMenu();
        for(auto& s:menuKeys)pressed|=s.events.takeMenu();
        return pressed;
    }
    void endMenu(){slots[0].events.endMenu();for(auto& s:menuKeys)s.events.endMenu();}
    unsigned takeFilterPresses(unsigned port){return port<slots.size()?slots[port].events.takeFilterPresses():0;}
    bool set_rumble(unsigned port,bool on){
        if(port>=slots.size())return false;
        auto& s=slots[port];
        if(!s.can_rumble)return false;
        if(!on){
            if(!s.want_rumble)return true;
            s.want_rumble=false;
            return s.effect<0 || play(s.fd,s.effect,false);
        }
        if(s.want_rumble)return true;
        if(s.effect<0){
            ff_effect fx{};
            fx.type=FF_RUMBLE;fx.id=-1;fx.replay.length=1800;
            fx.u.rumble.strong_magnitude=0xbfff;fx.u.rumble.weak_magnitude=0x5fff;
            if(ioctl(s.fd,EVIOCSFF,&fx)<0 || fx.id<0)return false;
            s.effect=fx.id;
        }
        s.want_rumble=true;s.next_rumble=Clock::now();
        if(!tick_rumble(s,s.next_rumble)){s.want_rumble=false;return false;}
        return true;
    }
};

} // namespace fresh64::linux_input
