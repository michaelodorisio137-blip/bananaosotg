#pragma once
#include "game_storage.hpp"
#include "cartridge_rtc.hpp"
#include "joybus_devices.hpp"
#include "transfer_pak.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>

// Functional PIF packet dispatcher. Host adapters never reinterpret wire bytes.
struct Joybus {
    struct Controller {
        bool connected=false;
        uint16_t buttons=0;
        int8_t x=0,y=0;
    };
    enum class Accessory { None, ControllerPak, RumblePak, TransferPak };
    enum class PortDevice { Controller, Mouse, Voice };
    struct Pak {
        Accessory type=Accessory::None;
        bool dirty=false, motor=false, badAddress=false;
        std::array<uint8_t,32768> memory{};
        TransferPak transfer;
    };
    static constexpr std::size_t Size=64, Control=Size-1;
    using Packet=std::array<uint8_t,Size>;
    Packet pif{};
    std::array<Controller,4> ports{};
    std::array<uint64_t,4> padReads{},pressedReads{};
    std::array<PortDevice,4> devices{};
    std::array<JoybusMouse,4> mice{};
    std::array<JoybusVru,4> voices{};
    std::array<Pak,4> paks{};
    std::array<uint8_t,2048> eeprom{};
    unsigned eepromSize=0;
    bool eepromDirty=false;
    CartridgeRtc rtc;

    Joybus(){eeprom.fill(0xff);}

    // Polynomial remainder of the aligned 16-bit address (including five
    // trailing zero bits); x^5+x^4+x^2+1. Data uses CRC-8 polynomial 0x85.
    static uint16_t addressWithCrc(uint16_t address) {
        uint32_t rem=address&0xffe0u;
        for(int bit=15;bit>=5;--bit)if(rem&(1u<<bit))rem^=0x35u<<(bit-5);
        return uint16_t((address&0xffe0u)|rem);
    }
    static uint8_t dataCrc(const uint8_t* data) {
        uint8_t crc=0;
        for(unsigned i=0;i<32;++i){
            crc^=data[i];
            for(unsigned bit=0;bit<8;++bit)crc=uint8_t((crc<<1)^((crc&128u)?0x85u:0u));
        }
        return crc;
    }
    static std::string pakFile(unsigned p){return "controller-pak-"+std::to_string(p+1)+".mpk";}
    void loadStorage(const GameStorage& game) {
        for(unsigned p=0;p<paks.size();++p)if(paks[p].type==Accessory::ControllerPak){
            paks[p].memory.fill(0);
            game.read(pakFile(p),paks[p].memory.data(),paks[p].memory.size());
            paks[p].dirty=false;
        }
        if(eepromSize==512 || eepromSize==2048){
            eeprom.fill(0xff);
            game.read("cartridge.eep",eeprom.data(),eepromSize);
            eepromDirty=false;
        }
    }
    void flushStorage(const GameStorage& game) {
        for(unsigned p=0;p<paks.size();++p)if(paks[p].dirty){
            game.write(pakFile(p),paks[p].memory.data(),paks[p].memory.size());
            paks[p].dirty=false;
        }
        if(eepromDirty && (eepromSize==512 || eepromSize==2048)){
            game.write("cartridge.eep",eeprom.data(),eepromSize);
            eepromDirty=false;
        }
    }
    bool accessory(Pak& pak,const uint8_t* in,unsigned tx,uint8_t* out,unsigned rx){
        const bool writing=tx==35 && rx==1 && in[0]==3;
        if(!writing && !(tx==3 && rx==33 && in[0]==2))return false;
        const auto wire=uint16_t((unsigned(in[1])<<8)|in[2]);
        const auto address=uint16_t(wire&0xffe0);
        if(wire!=addressWithCrc(address)){
            pak.badAddress=true;
            return false;
        }
        const bool present=pak.type!=Accessory::None;
        if(writing){
            if(pak.type==Accessory::ControllerPak && address<0x8000){
                std::copy_n(in+3,32,pak.memory.begin()+address);
                pak.dirty=true;
            } else if(pak.type==Accessory::RumblePak && address==0xc000){
                pak.motor=(in[3]&1u)!=0;
            } else if(pak.type==Accessory::TransferPak && !pak.transfer.write(address,in+3)){
                return false;
            }
            out[0]=uint8_t(dataCrc(in+3)^(present?0:0xffu));
        }else{
            std::fill_n(out,32,uint8_t(0));
            if(pak.type==Accessory::ControllerPak && address<0x8000)
                std::copy_n(pak.memory.begin()+address,32,out);
            else if(pak.type==Accessory::RumblePak && address>=0x8000 && address<0x9000)
                std::fill_n(out,32,uint8_t(0x80));
            else if(pak.type==Accessory::TransferPak && !pak.transfer.read(address,out))
                return false;
            out[32]=uint8_t(dataCrc(out)^(present?0:0xffu));
        }
        return true;
    }
    bool controller(unsigned port,const uint8_t* in,unsigned tx,uint8_t* out,unsigned rx){
        if(devices[port]==PortDevice::Mouse)return mice[port].command(in,tx,out,rx);
        if(devices[port]==PortDevice::Voice)return voices[port].command(in,tx,out,rx);
        auto& pak=paks[port];
        const auto& pad=ports[port];
        if(!pad.connected)return false;
        if(tx==1 && rx==3 && (in[0]==0 || in[0]==0xff)){
            out[0]=5;out[1]=0;
            out[2]=uint8_t((pak.type==Accessory::None?2:1)|(pak.badAddress?4:0));
            pak.badAddress=false;
            if(in[0]==0xff)pak.motor=false;
            return true;
        }
        if(tx==1 && rx==4 && in[0]==1){
            ++padReads[port];
            if(pad.buttons)++pressedReads[port];
            out[0]=uint8_t(pad.buttons>>8);
            out[1]=uint8_t(pad.buttons);
            out[2]=uint8_t(pad.x);
            out[3]=uint8_t(pad.y);
            return true;
        }
        return accessory(pak,in,tx,out,rx);
    }
    bool cartridge(const uint8_t* in,unsigned tx,uint8_t* out,unsigned rx){
        if(in[0]>=6 && in[0]<=8)return rtc.command(in,tx,out,rx);
        if(eepromSize!=512 && eepromSize!=2048)return false;
        if(tx==1 && rx==3 && (in[0]==0 || in[0]==0xff)){
            out[0]=0;out[1]=uint8_t(eepromSize==512?0x80:0xc0);out[2]=0;
            return true;
        }
        if(tx<2)return false;
        const unsigned start=unsigned(in[1])*8;
        if(start>=eepromSize)return false;
        if(tx==2 && rx==8 && in[0]==4){
            std::copy_n(eeprom.begin()+start,8,out);
            return true;
        }
        if(tx==10 && rx==1 && in[0]==5){
            std::copy_n(in+2,8,eeprom.begin()+start);
            eepromDirty=true;out[0]=0;
            return true;
        }
        return false;
    }
    // SI write configures the channel layout; each subsequent SI read
    // performs a fresh transaction over that same layout. Some SDK packet
    // builders leave a stray length byte just before the end marker.
    static constexpr std::size_t Inactive=Size;
    std::array<std::size_t,5> channels{Inactive,Inactive,Inactive,Inactive,Inactive};
    void clearChannels(){channels.fill(Inactive);}
    void setupChannels(){
        clearChannels();
        unsigned port=0;
        for(std::size_t cursor=0;cursor<Control && port<channels.size();){
            const unsigned descriptor=pif[cursor];
            if(descriptor==0xfe)break;
            if(descriptor==0xff){++cursor;continue;}
            if(descriptor==0 || descriptor==0xfd){++cursor;++port;continue;}
            if(cursor+1>=Control)break;
            if(pif[cursor+1]==0xfe)break;
            const unsigned tx=descriptor&63u,rx=pif[cursor+1]&63u;
            if(!tx || tx+rx>Control-cursor-2){
                pif[cursor+1]=uint8_t(rx|0x80u);
                break; // invalid guest buffer cannot overrun RAM or abort the host
            }
            channels[port++]=cursor;
            cursor+=2+tx+rx;
        }
        pif[Control]&=uint8_t(~1u);
    }
    void transfer(){
        for(unsigned port=0;port<channels.size();++port){
            const auto cursor=channels[port];
            if(cursor==Inactive)continue;
            const unsigned tx=pif[cursor]&63u,rx=pif[cursor+1]&63u;
            auto& status=pif[cursor+1];
            if(!tx || tx+rx>Control-cursor-2){status=uint8_t(rx|0x80u);continue;}
            const auto* in=pif.data()+cursor+2;
            auto* out=pif.data()+cursor+2+tx;
            const bool ok=port<ports.size()?controller(port,in,tx,out,rx):
                          port==ports.size() && cartridge(in,tx,out,rx);
            status=uint8_t(rx|(ok?0:0x80u));
        }
    }
    // Synchronous convenience for isolated byte-level device fixtures.
    void exchange() {setupChannels();transfer();}
};
