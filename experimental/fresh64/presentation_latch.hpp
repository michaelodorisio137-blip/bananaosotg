#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>
namespace fresh64::presentation {
// Presentation only. Callers must provide a completed expanded render, not
// a padded/cropped VI image. A 480-line source must already be fully assembled.
class Latch {
    using Bytes=std::vector<std::uint8_t>;
    Bytes frame_;
    std::uint64_t generation_=0;
public:
    static constexpr unsigned Width=640, Height=480;
    bool submit(const Bytes& rgb,unsigned w,unsigned h,bool completeScene) {
        if(!completeScene || !((w==320&&h==240)||(w==Width&&h==Height)) ||
           rgb.size()!=std::size_t(w)*h*3)return false;
        Bytes next;
        if(w==Width) next=rgb;
        else {
            next.resize(std::size_t(Width)*Height*3);
            for(unsigned y=0;y<h;++y){
                auto* row=next.data()+y*2*Width*3;
                for(unsigned x=0;x<w;++x){
                    const auto* src=rgb.data()+3*(y*w+x);
                    std::copy_n(src,3,row+6*x);std::copy_n(src,3,row+6*x+3);
                }
                std::copy_n(row,Width*3,row+Width*3);
            }
        }
        frame_.swap(next);++generation_;return true;
    }
    // No initial manufactured black frame. During reset or mode changes,
    // keep the last committed surface; guest-authored black is still valid.
    const Bytes* current()const{return generation_?&frame_:nullptr;}
    std::uint64_t generation()const{return generation_;}
};
}
