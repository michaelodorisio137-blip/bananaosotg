#pragma once
#include "dd_media.hpp"
#include <chrono>
#include <ctime>
namespace fresh64::dd {
// Functional, read-only retail drive. Timing is a nominal guest-step model,
// not rotationally calibrated. The disk image has no correctable media errors.
class Asic {
public:
    static constexpr uint32_t Base=0x05000000,End=0x050005c0;
    static constexpr uint32_t DataReq=0x40000000,C2Req=0x10000000,BmError=0x08000000,BmIrq=0x04000000,
        MechIrq=0x02000000,Present=0x01000000,Busy=0x00800000,Reset=0x00400000,
        Stopped=0x00100000,Retracted=0x00080000,WriteProtect=0x00040000,MechError=0x00020000,Changed=0x00010000;
    Disk media;
    bool attached=false, inserted=false, emptyObserved=false;
    uint32_t status=0,data=0,track=0,bm=0,err=0,seq=0,hostSize=0,secSize=0,currentSector=0;
    std::array<uint8_t,64> micro{};
    std::array<uint8_t,232> sector{};
    std::array<uint8_t,928> c2{};
    unsigned command=0,commandTicks=0,sectorTicks=0,lba=0,index=0,transferBlocks=0;
    uint32_t sense=0;unsigned diskType=6;
    std::array<uint16_t,3> rtc{};
    bool rtcLatched=false;
    void attach(Disk disk,bool withDisk=true){
        media=std::move(disk);attached=true;inserted=withDisk&&!media.bytes.empty();reset();
    }
    bool insert(){
        if(!attached||inserted||media.bytes.empty())return false;
        inserted=true;status|=Present|Changed;return true;
    }
    void reset(){
        status=Reset|Changed|Stopped|Retracted|(inserted?Present:0u);data=track=bm=err=seq=hostSize=secSize=currentSector=sense=0;
        commandTicks=sectorTicks=transferBlocks=0;index=0;diskType=6;emptyObserved=false;
    }
    bool irq()const{return attached&&(status&(MechIrq|BmIrq));}
    static uint8_t bcd(unsigned n){return uint8_t((n/10)*16+n%10);}
    void latchRtc(){
        std::time_t t=std::time(nullptr);std::tm value{};
#if defined(__linux__)
        gmtime_r(&t,&value);
#else
        if(const auto* v=std::gmtime(&t))value=*v;
#endif
        rtc={uint16_t((bcd(unsigned(value.tm_year+1900)%100)<<8)|bcd(unsigned(value.tm_mon+1))),
             uint16_t((bcd(unsigned(value.tm_mday))<<8)|bcd(unsigned(value.tm_hour))),
             uint16_t((bcd(unsigned(value.tm_min))<<8)|bcd(unsigned(value.tm_sec)))};
        rtcLatched=true;
    }
    void fail(uint32_t code){sense=code;status|=MechError;}
    void finishCommand(){
        status&=~Busy;status|=MechIrq;
        switch(command){
        case 0:break;
        case 1:case 2:{
            const unsigned h=(data>>28)&1,t=(data>>16)&0xfff;
            if(!(status&Present)||media.find(h,t,0)<0){fail(0x00020000);break;}
            track=(data&0x1fff0000u)|0x60000000;status&=~(Stopped|Retracted);
            if(command==2)status|=WriteProtect;
            break;}
        case 3:track=0;break;
        case 4:status|=Stopped|Retracted;break;
        case 5:if(status&Present)status&=~(Stopped|Retracted);else fail(0x00040000);break;
        case 8:status&=~Changed;break;
        case 9:status&=~(Reset|Changed);break;
        case 10:data=data==0?0x01140000u:data==0x10000u?0x53000000u:0;break;
        case 11:if((data>>16)==6)diskType=6;else fail(0x00200000);break;
        case 12:data=sense;sense=0;status&=~MechError;break;
        case 13:status=(status&~Stopped)|Retracted;break;
        case 14:if(!(status&Present))fail(0x00020000);break;
        case 0x12:case 0x13:case 0x14:
            if(command==0x14||!rtcLatched)latchRtc();
            data=uint32_t(rtc[command-0x12])<<16;break;
        case 0x1b:data=0x00010000u;break;
        // Delays, RTC writes and calibration are not silently accepted.
        default:fail(0x00100000);break;
        }
    }
    void nextSector(){
        status&=~(DataReq|C2Req|BmError);status|=BmIrq;
        bm&=~0x00e10000u;err=0;
        currentSector=(index+(media.blocks[lba].physicalBlock?90:0))<<16;
        if(index<85){
            const auto size=media.blocks[lba].sectorSize;
            if(((hostSize>>16)&255)+1!=size){
                status|=BmError;bm=0x04000000;err=0x80000000;transferBlocks=0;return;
            }
            // Protected/reserved retail sectors are present but have invalid
            // correction codes. Return data and C1-error indications; the
            // guest libleo driver counts them and reports unrecoverable read.
            if(!media.readSector(lba,index,sector.data(),size)){
                sector.fill(0xff);bm|=0x00600000u;
            }
            status|=DataReq;
        }else if(index==88){c2.fill(0);status|=C2Req;} // clean virtual medium: no correction needed
        else if(index==89){
            if(transferBlocks>1){const auto& b=media.blocks[lba];const int next=media.find(b.head,b.track,b.physicalBlock^1);
                if(next<0){status|=BmError;bm=0x04000000;transferBlocks=0;return;}
                lba=unsigned(next);--transferBlocks;index=0;sectorTicks=32;return;}
            bm=0;transferBlocks=0;
        }
    }
    void tick(){
        if(!attached)return;
        if(commandTicks&&!--commandTicks)finishCommand();
        if(sectorTicks&&!--sectorTicks&&transferBlocks)nextSector();
    }
    void advance(){
        if(transferBlocks){++index;sectorTicks=32;}
    }
    bool dmaRead(uint32_t addr,uint8_t* out,size_t n){
        if(!attached)return false;
        if(addr>=Base+0x580&&addr<=End&&n<=End-addr){
            std::copy_n(micro.data()+(addr-Base-0x580),n,out);return true;
        }
        if(!transferBlocks)return false;
        if(addr==Base+0x400&&(status&DataReq)&&n==media.blocks[lba].sectorSize){
            std::copy_n(sector.begin(),n,out);status&=~DataReq;advance();return true;
        }
        if(addr==Base&&(status&C2Req)&&n==4*media.blocks[lba].sectorSize){
            std::copy_n(c2.begin(),n,out);status&=~C2Req;advance();return true;
        }
        return false;
    }
    bool dmaWrite(uint32_t addr,const uint8_t* in,size_t n){
        if(!attached||addr<Base+0x580||addr>End||n>End-addr)return false;
        std::copy_n(in,n,micro.data()+(addr-Base-0x580));return true;
    }
    uint32_t read(uint32_t addr){
        const uint32_t off=addr-Base;
        if(off>=0x580&&off<0x5c0){const auto i=off-0x580;return (uint32_t(micro[i])<<24)|(uint32_t(micro[i+1])<<16)|(uint32_t(micro[i+2])<<8)|micro[i+3];}
        switch(off){
        case 0x500:return data;
        case 0x508:{uint32_t value=status;if(!(value&(Reset|Present)))emptyObserved=true;status&=~BmIrq;if((value&BmIrq)&&!(value&(DataReq|C2Req|BmError))&&transferBlocks)advance();return value;}
        case 0x50c:return track;case 0x510:return bm;case 0x514:return err;case 0x518:return seq;case 0x51c:return currentSector;
        case 0x528:return hostSize;case 0x530:return secSize;case 0x540:return 0x00030000u;
        default:throw std::runtime_error("Unimplemented 64DD MMIO read "+std::to_string(off));
        }
    }
    void write(uint32_t addr,uint32_t value){
        const uint32_t off=addr-Base;
        if(off>=0x580&&off<0x5c0){const auto i=off-0x580;for(unsigned j=0;j<4;++j)micro[i+j]=uint8_t(value>>(24-8*j));return;}
        switch(off){
        case 0x500:data=value;return;
        case 0x508:if(commandTicks){fail(0x00200000);return;}command=value>>16;status=(status&~MechError)|Busy;commandTicks=64;return;
        case 0x510:
            if(value&0x01000000)status&=~MechIrq;
            if(value&0x10000000){bm=0;err=0;transferBlocks=sectorTicks=0;status&=~(BmError|BmIrq|DataReq|C2Req);return;}
            if(value&0x80000000){
                const auto block=((value>>16)&0xff)>=90?1u:0u;
                const auto i=media.find((track>>28)&1,(track>>16)&0xfff,block);
                if(!inserted||!(value&0x40000000)||i<0){bm=0x04000000;status|=BmError|BmIrq;return;}
                lba=unsigned(i);index=((value>>16)&0xff)%90;transferBlocks=(value&0x02000000)?2:1;bm=0x80000000;sectorTicks=32;
            }return;
        case 0x518:seq=value&0xf0000000;return;
        case 0x520:if(value==0xaaaa0000)reset();return;
        case 0x528:hostSize=value;return;case 0x530:secSize=value;return;
        default:throw std::runtime_error("Unimplemented 64DD MMIO write "+std::to_string(off));
        }
    }
};
}
