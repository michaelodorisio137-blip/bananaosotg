#pragma once
#include "native_ai.hpp"
#include <cstdint>
#include <algorithm>

namespace michael64 {
// AI supplies signed stereo samples on the console DAC clock. Interpolate
// directly at 44.1 kHz using oscillator ticks, without rounding the input rate
// to an integer or accumulating a floating-point phase error.
class AudioResampler {
    static constexpr uint64_t outputHz=44100;
    uint64_t until_=0;
    uint32_t clock_=0;
    bool started_=false;
    AiPcmFrame previous_{};
    static int16_t interpolate(int16_t a,int16_t b,uint64_t phase,uint64_t interval){
        const int64_t weighted=int64_t(a)*int64_t(interval-phase)+int64_t(b)*int64_t(phase);
        return int16_t(std::clamp<int64_t>((weighted+(weighted>=0?int64_t(interval/2):-int64_t(interval/2)))/int64_t(interval),-32768,32767));
    }
public:
    void reset(){started_=false;until_=clock_=0;}
    template<class Emit> void push(AiPcmFrame frame,uint32_t clockHz,uint32_t period,Emit&& emit){
        if(!clockHz||!period||period>16384)return;
        if(!started_||clock_!=clockHz){
            previous_=frame;clock_=clockHz;until_=clockHz;started_=true;
            emit(frame);return;
        }
        const uint64_t elapsed=outputHz*period;
        while(until_<=elapsed){
            emit(AiPcmFrame{interpolate(previous_.left,frame.left,until_,elapsed),
                            interpolate(previous_.right,frame.right,until_,elapsed)});
            until_+=clockHz;
        }
        until_-=elapsed;previous_=frame;
    }
};
}
