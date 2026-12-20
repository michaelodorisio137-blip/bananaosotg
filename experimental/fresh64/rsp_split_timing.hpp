// Diagnostic-only RSP sampling. One randomized instruction per 128 eligible
// instructions avoids a fixed phase in recurring microcode loops.
#pragma once
#include <algorithm>
#include <chrono>
#include <cstdint>

struct RspSplitTiming {
    using Clock=std::chrono::steady_clock;
    static constexpr unsigned stride=128;
    bool enabled=false;
    std::uint64_t eligible=0,samples=0;
    double sampledMs=0,idleMs=0,clockMs=0;

    void enable(){
        // Approximate the two-clock probe's fixed cost without charging
        // timer calls to the signal processor. Use the minimum batch mean
        // so a host scheduling interruption cannot inflate calibration.
        clockMs=1;
        for(unsigned pass=0;pass<8;++pass){
            double batch=0;
            for(unsigned i=0;i<1024;++i)batch+=elapsed(Clock::now());
            clockMs=std::min(clockMs,batch/1024);
        }
        enabled=true;
    }

    bool select(){
        if(phase==0){
            random^=random<<13;random^=random>>17;random^=random<<5;
            slot=random&(stride-1);
        }
        const bool selected=phase==slot;
        phase=(phase+1)&(stride-1);
        ++eligible;
        return selected;
    }
    static double elapsed(Clock::time_point start){
        return std::chrono::duration<double,std::milli>(Clock::now()-start).count();
    }
    double estimatedMs()const{
        return idleMs+(samples?std::max(0.0,sampledMs-clockMs*double(samples))*double(eligible)/double(samples):0);
    }
    bool estimateAvailable()const{return eligible==0||samples>=16;}
    void resetInterval(){eligible=samples=0;sampledMs=idleMs=0;}
private:
    unsigned phase=0,slot=0;
    std::uint32_t random=0x86d47f03u;
};
