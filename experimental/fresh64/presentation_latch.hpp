#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>
#include <utility>
namespace fresh64::presentation {
// Store the completed surface at its render size. Native-size uploads let
// the display renderer perform exact nearest-neighbor 2x presentation.
// Consumers needing CPU pixels can still request the full 640x480 image.
class Latch {
    using Bytes=std::vector<std::uint8_t>;
    Bytes frame_;
    mutable Bytes doubled_;
    unsigned width_=0,height_=0,fieldOffset_=0;
    std::uint64_t generation_=0;
public:
    static constexpr unsigned Width=640, Height=480;
    bool submit(const Bytes& rgb,unsigned w,unsigned h,bool completeScene) {
        if(!completeScene || !((w==320&&h==240)||(w==Width&&h==Height)) ||
           rgb.size()!=std::size_t(w)*h*3)return false;
        frame_=rgb;width_=w;height_=h;fieldOffset_=0;doubled_.clear();++generation_;
        return true;
    }
    // The authentic IPL is rendered as a centered 640x240 field. Its
    // existing 2x vertical line repetition can be done by the display
    // sampler rather than CPU-expanding and uploading the same row twice.
    bool submitField(Bytes rgb,unsigned lineOffset=0){
        if(rgb.size()!=std::size_t(Width)*240*3||lineOffset>1)return false;
        frame_=std::move(rgb);width_=Width;height_=240;fieldOffset_=lineOffset;doubled_.clear();++generation_;
        return true;
    }
    unsigned sourceWidth()const{return width_;}
    unsigned sourceHeight()const{return height_;}
    unsigned fieldOffset()const{return fieldOffset_;}
    const Bytes* source()const{return generation_?&frame_:nullptr;}
    // Rejected and partial draws leave the last committed image untouched.
    const Bytes* current()const{
        if(height_!=240)return source();
        if(doubled_.empty()){
            doubled_.resize(std::size_t(Width)*Height*3);
            for(unsigned y=0;y<240;++y){
                auto* row=doubled_.data()+(y*2+fieldOffset_)*Width*3;
                if(width_==Width)std::copy_n(frame_.data()+y*Width*3,Width*3,row);
                else for(unsigned x=0;x<320;++x){
                    const auto* src=frame_.data()+3*(y*320+x);
                    std::copy_n(src,3,row+6*x);std::copy_n(src,3,row+6*x+3);
                }
                if(2*y+fieldOffset_+1<Height)std::copy_n(row,Width*3,row+Width*3);
            }
        }
        return &doubled_;
    }
    std::uint64_t generation()const{return generation_;}
};
}
