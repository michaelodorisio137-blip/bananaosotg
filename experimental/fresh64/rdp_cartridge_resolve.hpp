#pragma once
#include "rdp_resident.hpp"

namespace fresh64::rdp {
// First cartridge integration: one GPU shade list, two independent resolves.
// Until the expanded VI owner is ready, commit compact planes to the existing
// latch and guest RDRAM. No per-fragment readback or CPU resolve is needed.
class CartridgeResolve {
    ResidentTarget target;
    bool started=false,shaded=false,complete=false;
    unsigned format=0;
    std::vector<U32> key;
    unsigned groups=0,words=0;
public:
    void seed(unsigned fmt,const std::vector<U32>& state,bool software){
        if(!started){target.start(320,240,fmt,2,software);started=true;}
        shaded=false;complete=false;format=fmt;
        target.importPlane(fmt,state);
    }
    void secondPlane(unsigned fmt,const std::vector<U32>& state){
        complete=false;format=fmt;target.importPlane(fmt,state);
    }
    template<class Correct>
    void tryLink(const std::vector<U32>& packet,unsigned g,unsigned w,
                 const std::vector<ResidentTarget::ShadedSpan>& spans,bool,Correct&& correct){
        if(spans.empty())return;
        target.withCurrent([&]{
            if(!shaded){
                // Track all color ties on the first pass, including spans
                // clipped out of the native scissor but visible in shadow.
                target.shadeDirect(packet,g,w,true);
                std::vector<U32> ties;
                if(!target.readColorTies(ties))return;
                target.patchColorTies(correct(ties));
                key=packet;groups=g;words=w;shaded=true;
            }else if(groups!=g||words!=w||key!=packet)return;
            auto tagged=spans;
            if(format>=4)for(auto& span:tagged)span.inputs|=0x10000u;
            target.composeShaded(tagged);
            complete=target.verifyLinkedStatus()==0;
        });
    }
    bool ready()const{return complete;}
    std::vector<U32> snapshot(){return target.readGuest(0,320*240);}
    U32 shadowChanges(){return target.linkedStatus()[1];}
};
}
