#pragma once
// Native framebuffer ownership. A host read requests only intersecting
// pixels. An overlapping host write preserves affected partial pixels, then
// invalidates those pixels in the GPU copy until the next resolved upload.
#include "rdp_reference.hpp"

namespace fresh64::rdp {
class ResidentMemory {
public:
    struct Layout {
        U32 colorBase=0,zBase=0;
        unsigned pixelBytes=2,pixels=0;
        bool depth=false;
        unsigned readBridge=32,readAhead=0;
    };
    struct Stats {U64 pixelsRead=0,transfers=0;};
private:
    struct Plane {
        U32 base=0;
        unsigned stride=0;
        // 0: current on both sides; 1: newer on GPU; 2: newer in RDRAM.
        std::vector<Byte> state;
    };
    Plane color,z;
    Layout layout;
    Stats total;
    template<class Action>
    static void intersect(Plane& p,U32 addr,unsigned bytes,Action&& use){
        if(!p.stride||!bytes)return;
        const auto left=std::max<U64>(addr,p.base);
        const auto right=std::min<U64>(U64(addr)+bytes,U64(p.base)+U64(p.stride)*p.state.size());
        if(left<right)use(unsigned((left-p.base)/p.stride),
                         unsigned((right-p.base+p.stride-1)/p.stride));
    }
    template<class Fetch>
    void readPlane(Plane& p,bool depth,Memory& ram,HiddenRdram& hidden,U32 addr,unsigned bytes,Fetch&& fetch){
        intersect(p,addr,bytes,[&](unsigned left,unsigned right){
            // A DMA or sequence of CPU loads often revisits neighboring
            // words. Amortize the map/fence, not the guest-visible timing.
            // Never overwrite CPU-newer pixels in the extended range.
            if(layout.readAhead){
                if(std::none_of(p.state.begin()+left,p.state.begin()+right,[](Byte v){return v==1;}))return;
                const auto step=layout.readAhead;
                left=(left/step)*step;right=std::min(unsigned(p.state.size()),((right+step-1)/step)*step);
            }
            for(unsigned i=left;i<right;){
                if(p.state[i]!=1){++i;continue;}
                // Each map is a GPU/CPU synchronization. Bridge short
                // clean runs inside the caller's range, but never write a
                // clean or newer CPU word back from the mapped bytes.
                const unsigned bridge=layout.readBridge;
                unsigned end=i+1;
                for(unsigned j=end;j<right&&j-end<bridge;++j)
                    if(p.state[j]==1)end=j+1;
                const auto data=fetch(i,end-i);
                if(data.size()!=2u*(end-i))throw std::runtime_error("Truncated GPU framebuffer range");
                for(unsigned j=i;j<end;++j){
                    if(p.state[j]!=1)continue;
                    const U32 packed=data[2u*(j-i)+1];
                    const U32 word=depth?packed&65535u:data[2u*(j-i)];
                    const auto dst=std::size_t(p.base)+std::size_t(j)*p.stride;
                    if(!store(ram,dst,p.stride,word))throw std::runtime_error("GPU framebuffer exceeds RDRAM");
                    if(!depth&&p.stride==2)hidden.set(dst,(packed>>16)&3u);
                    p.state[j]=0;
                }
                total.pixelsRead+=end-i;++total.transfers;i=end;
            }
        });
    }
public:
    explicit ResidentMemory(Layout spec,std::size_t ramBytes):layout(spec){
        const auto limit=[&](U32 base,unsigned stride){return U64(base)+U64(stride)*layout.pixels;};
        const auto ce=limit(layout.colorBase,layout.pixelBytes),ze=limit(layout.zBase,2);
        if(!layout.pixels||layout.pixels>640u*480u||(layout.pixelBytes!=2&&layout.pixelBytes!=4)||
           layout.colorBase%layout.pixelBytes||ce>ramBytes||
           (layout.depth&&(layout.zBase&1||ze>ramBytes||
                           !(ce<=layout.zBase||ze<=layout.colorBase))))
            throw std::runtime_error("Unsupported native framebuffer coverage or alias");
        color={layout.colorBase,layout.pixelBytes,std::vector<Byte>(layout.pixels)};
        if(layout.depth)z={layout.zBase,2,std::vector<Byte>(layout.pixels)};
    }
    bool gpuReadable(bool depth=false)const{
        const auto& p=depth?z:color;
        return std::none_of(p.state.begin(),p.state.end(),[](Byte s){return s==2;});
    }
    void uploaded(unsigned first,unsigned count,bool depth=false){
        auto& p=depth?z:color;
        if(first>p.state.size()||count>p.state.size()-first)throw std::runtime_error("Invalid resident upload");
        for(unsigned i=first;i<first+count;++i)
            if(p.state[i]==1)throw std::runtime_error("Upload would destroy newer GPU pixels");
        std::fill_n(p.state.begin()+first,count,0);
    }
    void rendered(unsigned first,unsigned count,bool depth=false){
        auto& p=depth?z:color;
        if(first>p.state.size()||count>p.state.size()-first)throw std::runtime_error("Invalid resident write");
        for(unsigned i=first;i<first+count;++i)
            if(p.state[i]==2)throw std::runtime_error("Upload CPU pixels before GPU rendering");
        std::fill_n(p.state.begin()+first,count,1);
    }
    template<class Fetch>
    void beforeRead(Memory& ram,HiddenRdram& hidden,U32 addr,unsigned bytes,Fetch&& fetch){
        readPlane(color,false,ram,hidden,addr,bytes,fetch);
        readPlane(z,true,ram,hidden,addr,bytes,fetch);
    }
    template<class Fetch>
    void beforeWrite(Memory& ram,HiddenRdram& hidden,U32 addr,unsigned bytes,Fetch&& fetch,
                     bool overwritesHidden=false){
        for(auto* p:{&color,&z}){
            intersect(*p,addr,bytes,[&](unsigned left,unsigned right){
                // A complete overwrite needs no readback. For partial
                // first/last pixels preserve bytes that are not overwritten.
                const auto dst=U64(p->base)+U64(left)*p->stride;
                const auto end=U64(p->base)+U64(right)*p->stride;
                if(p==&color&&p->stride==2&&!overwritesHidden){
                    // Ordinary CPU/DMA writes do not replace the separate
                    // coverage bits. Preserve them even on a full word.
                    readPlane(*p,false,ram,hidden,U32(dst),unsigned(end-dst),fetch);
                }else{
                    if(dst<addr)readPlane(*p,p==&z,ram,hidden,U32(dst),p->stride,fetch);
                    if(end>U64(addr)+bytes)readPlane(*p,p==&z,ram,hidden,U32(end-p->stride),p->stride,fetch);
                }
                std::fill(p->state.begin()+left,p->state.begin()+right,2);
            });
        }
    }
    void overwriteGpu(unsigned first,unsigned count,bool depth=false){
        auto& p=depth?z:color;
        if(first>p.state.size()||count>p.state.size()-first)throw std::runtime_error("Invalid complete GPU overwrite");
        std::fill_n(p.state.begin()+first,count,1);
    }
    void takeDepthFrom(ResidentMemory& source){
        if(!layout.depth||!source.layout.depth||layout.zBase!=source.layout.zBase||layout.pixels!=source.layout.pixels)
            throw std::runtime_error("Incompatible resident depth handoff");
        z.state.swap(source.z.state);
        std::fill(source.z.state.begin(),source.z.state.end(),2);
    }
    unsigned cpuMask(unsigned i)const{
        return (color.state[i]==2?1u:0u)|(layout.depth&&z.state[i]==2?2u:0u);
    }
    bool allCpuDirty(bool depth=false)const{
        const auto& p=depth?z:color;
        return !p.state.empty()&&std::all_of(p.state.begin(),p.state.end(),[](Byte v){return v==2;});
    }
    void acknowledgeCpu(){
        for(auto* p:{&color,&z})for(auto& v:p->state)if(v==2)v=0;
    }
    Stats stats()const{return total;}
};
}
