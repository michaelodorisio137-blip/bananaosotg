#pragma once
// Diagnostic bridge for verifying actual RDP batches against the published
// backend. Compile out of firmware because it deliberately runs both.
#include "rdp_resident.hpp"
namespace fresh64::rdp {
class ResidentReplayProbe {
    ComputeDevice display;
    ResidentTarget target;
    unsigned width,height,format,n,bpp;
    U32 base,zBase;
    bool hasDepth;
    std::vector<ResidentTarget::Fragment> fragment;
    std::vector<U32> initial;
    bool linked=false;
    std::size_t correctedColors=0;
    std::vector<U32> snapshot(const Pipeline& pipeline,const Memory& ram)const{
        std::vector<U32> words(2*n);
        for(unsigned i=0;i<n;++i){
            U32 raw=0,z=65535;
            if(!load(ram,base+i*bpp,bpp,raw)||(hasDepth&&!load(ram,zBase+i*2,2,z)))
                throw std::runtime_error("Probe target outside native RAM");
            words[2*i]=raw;
            words[2*i+1]=z|((format==2?pipeline.hidden.get(base+i*bpp):0u)<<16);
        }
        return words;
    }
public:
    ResidentReplayProbe(Pipeline& r,const Memory& ram,unsigned h):
        width(r.color.width),height(h),format(r.color.size),n(width*h),
        bpp(format==2?2:4),base(r.color.base),zBase(r.zBase),hasDepth(r.zSet){
        display.start(residentShader,true);
        display.createResidentOutput(width,height);
        display.withCurrent([&]{target.start(width,height,format,1,true,true);});
        initial=snapshot(r,ram);target.importState(initial);
    }
    template<class Correct>
    void tryLink(const std::vector<U32>& packet,unsigned groups,unsigned words,
                 const std::vector<ResidentTarget::ShadedSpan>& spans,bool needColorTies,Correct&& correct){
        if(spans.empty())return;
        target.shadeDirect(packet,groups,words,needColorTies);
        std::vector<U32> ties;
        if(needColorTies&&!target.readColorTies(ties)){
            std::cerr<<"Linked GPU color precision queue exceeded capacity\n";return;
        }
        auto patches=correct(ties);
        correctedColors=patches.size();
        target.patchColorTies(patches);
        target.composeShaded(spans);
        const auto status=target.verifyLinkedStatus(); // diagnostic word, not a fragment copy
        linked=status==0;
        if(!linked){
            std::cerr<<"Linked GPU precision fallback: "<<status<<'\n';
            target.importState(initial);
        }
    }
    void add(const Pipeline& r,int x,int y,Color rgba8,bool zTest,U32 z,unsigned cv){
        if(x<0||y<0||x>=int(width)||y>=int(height)||!r.scissor.has(x,y)||
           ((r.scissorField&2)&&unsigned(y&1)!=(r.scissorField&1)))return;
        fragment.push_back({unsigned(y)*width+unsigned(x),encode32(rgba8),z,cv,
                             U32(r.modes),r.cycle()|(zTest&&hasDepth?4u:0u)|((r.blend&255u)<<8)});
    }
    void verify(const Pipeline& r,const Memory& ram){
        if(fragment.empty())throw std::runtime_error("No native pixels captured");
        if(!linked)target.apply(fragment);
        target.renderScanout();
        const auto rgb=display.verifyResidentBlit([&]{target.blitToDisplay(false);});
        if(target.guestReadbackBytes()!=0)throw std::runtime_error("GPU-only presentation read guest framebuffer");
        const auto expect=snapshot(r,ram);
        for(unsigned i=0;i<n;++i){
            const auto c=format==2?rgba16(expect[2*i]):rgba(expect[2*i]);
            for(unsigned j=0;j<3;++j)if(c[j]!=rgb[4*i+j])
                throw std::runtime_error("Resident scanout differs from real RDP output");
        }
        if(target.readGuest(0,n)!=expect)throw std::runtime_error("Resident color, depth or coverage differs from RDP");
        std::cerr<<"PASS: "<<(linked?"linked GPU shade and resident resolve of ":"resident resolve of ")<<fragment.size()<<" real fragments, "<<width<<"x"<<height
                 <<", target 0x"<<std::hex<<base<<std::dec<<", "<<correctedColors<<" sparse color corrections ("<<target.precisionReadbackBytes()
                 <<" metadata bytes), zero framebuffer readback for display\n";
    }
};
}
