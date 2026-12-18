#include "joybus.hpp"
#include <array>
#include <cstdlib>
#include <iostream>
#include <stdexcept>
#include <vector>
static void check(bool ok,const char* why){if(!ok)throw std::runtime_error(why);}
static std::vector<uint8_t> command(Joybus& bus,unsigned port,const std::vector<uint8_t>& request,unsigned rx){
    bus.pif.fill(0);
    bus.pif[port]=uint8_t(request.size());
    bus.pif[port+1]=uint8_t(rx);
    std::copy(request.begin(),request.end(),bus.pif.begin()+port+2);
    const auto end=port+2+request.size()+rx;
    bus.pif[end]=0xfe;bus.pif.back()=1;
    bus.exchange();
    check(bus.pif.back()==0,"PIF did not clear execute flag");
    std::vector<uint8_t> result{bus.pif[port+1]};
    result.insert(result.end(),bus.pif.begin()+port+2+request.size(),bus.pif.begin()+end);
    return result;
}
int main(){
    auto connected=[]{
        Joybus b;
        for(auto& p:b.ports)p.connected=true;
        b.paks[0].type=Joybus::Accessory::ControllerPak;
        b.paks[1].type=Joybus::Accessory::ControllerPak;
        b.paks[2].type=Joybus::Accessory::RumblePak;
        b.eepromSize=512;
        return b;
    };
    auto bus=connected();
    check(Joybus::addressWithCrc(0x20)==0x35 &&
          Joybus::addressWithCrc(0xc000)==0xc01b,"Pak command address CRC differs from reference");
    const std::vector<uint8_t> pakRead{2,0,0x35};
    std::vector<uint8_t> pakWrite{3,0,0x35};
    for(unsigned i=0;i<32;++i)pakWrite.push_back(uint8_t(i));
    const auto write=command(bus,0,pakWrite,1);
    check(write[0]==1 && write.back()==0x33,"Controller Pak data CRC differs from reference");
    const auto read=command(bus,0,pakRead,33);
    check(read[0]==33 && read.back()==0x33 &&
          std::equal(pakWrite.begin()+3,pakWrite.end(),read.end()-33),"Pak read did not return written bytes");
    check(command(bus,1,pakRead,33).back()==0,"Pak writes leaked into another port");
    check(command(bus,0,{2,0,0x20},33)[0]==0xa1,"Bad Pak address checksum accepted");
    check(command(bus,0,{0},3).back()==5 && command(bus,0,{0},3).back()==1,"Controller CRC status did not clear");
    const auto probe=command(bus,2,{2,0x80,1},33);
    check(probe[0]==33 && probe[1]==0x80 && probe.back()==0xb8,"Rumble Pak ID/CRC failed");
    std::vector<uint8_t> motor(35,1);motor[0]=3;motor[1]=0xc0;motor[2]=0x1b;
    check(command(bus,2,motor,1)[0]==1 && bus.paks[2].motor,"Rumble motor did not turn on");
    check(command(bus,2,{0xff},3)[0]==3 && !bus.paks[2].motor,"Rumble motor did not reset");
    check(command(bus,3,pakRead,33).back()==0xff,"Absent Pak did not return inverted CRC");
    const std::vector<uint8_t> eeWrite{5,63,1,2,3,4,5,6,7,8};
    check(command(bus,4,{0},3)==std::vector<uint8_t>({3,0,0x80,0}),"4Kbit EEPROM ID");
    check(command(bus,4,eeWrite,1).back()==0 && command(bus,4,{4,63},8).back()==8,"EEPROM read/write");
    check(command(bus,4,{4,64},8)[0]==0x88,"4Kbit EEPROM accepted a 16Kbit block");
    bus.eepromSize=2048;
    check(command(bus,4,{0},3)[2]==0xc0 && command(bus,4,{4,255},8)[0]==8,"16Kbit EEPROM capacity");
    bus.eepromSize=512;

    std::array<char,28> tmp{};
    const std::string pattern="/tmp/f64-game-XXXXXX";
    std::copy(pattern.begin(),pattern.end(),tmp.begin());
    check(::mkdtemp(tmp.data())!=nullptr,"Failed to make test directory");
    const auto root=std::filesystem::path(tmp.data());
    struct Cleanup{std::filesystem::path root;~Cleanup(){std::error_code e;std::filesystem::remove_all(root,e);}} cleanup{root};
    auto named=[&](const std::string& title){
        std::vector<uint8_t> rom(64);
        std::copy(title.begin(),title.end(),rom.begin()+0x20);
        GameStorage s;s.setTitle(rom);s.bind(root);return s;
    };
    const auto first=named(" RACE/ONE ");
    check(first.file("controller-pak-1.mpk").parent_path().filename()=="RACE%2FONE","Header title not safely preserved");
    bus.flushStorage(first);
    auto reopened=connected();reopened.loadStorage(named("RACE/ONE"));
    check(command(reopened,0,pakRead,33).back()==0x33 &&
          command(reopened,4,{4,63},8).back()==8,"Per-game Pak or EEPROM did not survive reopen");
    auto another=connected();another.loadStorage(named("RACE TWO"));
    check(command(another,0,pakRead,33).back()==0 &&
          command(another,4,{4,63},8).back()==0xff,"Storage leaked to another internal ROM title");
    auto none=named("");
    check(!none.available(),"Blank ROM names must not share a save directory");
    std::cout<<"PASS: Pak CRC, Controller Pak storage/port isolation, Rumble, EEPROM and header-title saves\n";
}
