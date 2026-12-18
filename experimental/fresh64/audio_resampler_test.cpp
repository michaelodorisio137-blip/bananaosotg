#include "audio_resampler.hpp"
#include <cassert>
#include <iostream>
#include <vector>
using namespace michael64;
int main(){
    AudioResampler r;
    std::vector<AiPcmFrame> out;
    const auto emit=[&](AiPcmFrame f){out.push_back(f);};
    const uint32_t hz=48681812,period=1521;
    constexpr unsigned frames=100000;
    for(unsigned i=0;i<frames;++i)r.push({1234,-2345},hz,period,emit);
    assert(out.size()==1+uint64_t(frames-1)*44100*period/hz);
    for(auto f:out)assert(f.left==1234&&f.right==-2345);
    out.clear();r.reset();
    r.push({0,0},44100,2,emit);r.push({10000,-10000},44100,2,emit);
    assert(out.size()==3&&out[1].left==5000&&out[1].right==-5000&&out[2].left==10000);
    r.reset();out.clear();r.push({-32768,32767},44100,1,emit);
    r.push({32767,-32768},44100,1,emit);
    assert(out.size()==2&&out[0].left==-32768&&out[1].left==32767);
    // DAC-rate changes retain fractional oscillator phase without restarting.
    r.reset();out.clear();r.push({0,0},88200,1,emit);
    r.push({1000,-1000},88200,1,emit);
    assert(out.size()==1);
    r.push({3000,-3000},88200,2,emit);
    assert(out.size()==2&&out.back().left==2000&&out.back().right==-2000);
    std::cout<<"PASS: exact 44100 Hz stereo resampling count, interpolation, clipping and DAC rate changes\n";
}
