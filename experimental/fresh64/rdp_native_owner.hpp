#pragma once
#include "rdp_resident.hpp"
#include "rdp_resident_memory.hpp"
#include <memory>

namespace fresh64::rdp {
// Native 320x240 RGBA5551 framebuffer fast path. Independent SDL-shared
// targets retain both native double-buffer surfaces through VI scanout.
class NativeOwner {
    static constexpr unsigned width=320,height=240,pixels=width*height,bytes=pixels*2;
    struct Slot {
        ResidentTarget target;
        std::unique_ptr<ResidentMemory> authority;
        U32 base=0,zBase=0;
        bool depth=false,accepted=false;
        // This packet is an exact description of the pure GPU shade
        // results in this target (including an immutable texture snapshot).
        // Never cache the destination's color/depth or the resolve result.
        std::vector<U32> shadeKey;
        unsigned shadeGroups=0,shadeWords=0;
        bool shadeTrackedTies=false;
        auto fetch(){
            return [this](unsigned first,unsigned count){return target.readGuest(first,count);};
        }
        void read(Pipeline& r,Memory& ram,U32 at,unsigned n){
            if(accepted)authority->beforeRead(ram,r.hidden,at,n,fetch());
        }
        void write(Pipeline& r,Memory& ram,U32 at,unsigned n,bool replacesHidden){
            if(accepted)authority->beforeWrite(ram,r.hidden,at,n,fetch(),replacesHidden);
        }
        U64 finish(Pipeline& r,Memory& ram){
            U64 copied=0;
            if(accepted){
                read(r,ram,base,bytes);
                if(depth)read(r,ram,zBase,bytes);
                copied=authority->stats().pixelsRead*8;
            }
            authority.reset();accepted=false;return copied;
        }
    };
    std::array<std::unique_ptr<Slot>,3> slots;
    Slot* selected=nullptr;
    Slot* displayed=nullptr;
    unsigned victim=0;
    bool software=false;
    struct Uniform {U32 addr=0;unsigned value=0;bool valid=false;};
    std::array<Uniform,5> uniforms;
    unsigned uniformVictim=0;
    // Fast rejection on the CPU and RSP memory hot paths. Between retire
    // calls the bounds are conservative, so stale slots cannot hide a hit.
    struct Bounds {
        U32 first=~U32(0);U64 last=0;
        void include(U32 at){first=std::min(first,at);last=std::max(last,U64(at)+bytes);}
        bool intersects(U32 at,unsigned n)const{return n&&at<last&&first<U64(at)+n;}
    };
    Bounds mapped,clears;
    U64 acceptedFrames=0,directFrames=0,hostBytes=0,metadata=0,seedClears=0,seedUploads=0,shadeHits=0;
    void invalidateUniform(U32 at,unsigned n){
        for(auto& u:uniforms)if(u.valid&&at<U64(u.addr)+bytes&&u.addr<U64(at)+n)u.valid=false;
    }
    const Uniform* uniform(U32 at)const{
        for(const auto& u:uniforms)if(u.valid&&u.addr==at)return &u;
        return nullptr;
    }
    std::unique_ptr<Slot> makeSlot(){
        auto slot=std::make_unique<Slot>();
        slot->target.start(width,height,2,1,software,true,true);return slot;
    }
    static bool overlaps(U32 a,U32 b){return a<U64(b)+bytes&&b<U64(a)+bytes;}
public:
    void start(bool softwareOk){software=softwareOk;slots[0]=makeSlot();}
    bool owns()const{
        return std::any_of(slots.begin(),slots.end(),[](const auto& s){return s&&s->accepted;});
    }
    bool drew()const{return selected&&selected->accepted;}
    std::pair<U32,U32> cpuProtected()const{
        return {std::min(mapped.first,clears.first),U32(std::max(mapped.last,clears.last))};
    }
    bool touches(U32 at,unsigned size)const{
        if(!mapped.intersects(at,size))return false;
        const auto hit=[&](U32 base){return at<U64(base)+bytes&&base<U64(at)+size;};
        for(const auto& s:slots)if(s&&s->accepted&&(hit(s->base)||(s->depth&&hit(s->zBase))))return true;
        return false;
    }
    bool fits(const Pipeline& r,const Memory& ram)const{
        if(r.expandedActive||r.color.width!=width||r.color.format||r.color.size!=2||
           (r.color.base&1u)||U64(r.color.base)+bytes>ram.size()||
           (r.zSet&&((r.zBase&1u)||U64(r.zBase)+bytes>ram.size()||overlaps(r.color.base,r.zBase))))return false;
        for(const auto& s:slots)if(s&&s->accepted){
            // Partially overlapping images and cross-plane aliases stay on
            // the reference path. Shared *identical* Z targets synchronize.
            if((s->base!=r.color.base&&overlaps(s->base,r.color.base))||
               (s->depth&&overlaps(r.color.base,s->zBase))||
               (r.zSet&&(overlaps(r.zBase,s->base)||
                         (s->depth&&s->zBase!=r.zBase&&overlaps(r.zBase,s->zBase)))))return false;
        }
        return true;
    }
    void read(Pipeline& r,Memory& ram,U32 at,unsigned n){
        if(!mapped.intersects(at,n))return;
        for(auto& s:slots)if(s)s->read(r,ram,at,n);
    }
    void write(Pipeline& r,Memory& ram,U32 at,unsigned n,bool replacesHidden=false){
        if(clears.intersects(at,n))invalidateUniform(at,n);
        if(!mapped.intersects(at,n))return;
        for(auto& s:slots)if(s)s->write(r,ram,at,n,replacesHidden);
    }
    void noteClear(Pipeline& r,Memory& ram,U32 at,U32 fill){
        write(r,ram,at,bytes,true);
        if((fill>>16)!=(fill&65535u))return;
        auto* slot=&uniforms[uniformVictim++%uniforms.size()];
        for(auto& u:uniforms)if(!u.valid){slot=&u;break;}
        *slot={at,fill&65535u,true};clears.include(at);
    }
    void finish(Pipeline& r,Memory& ram){
        for(auto& s:slots)if(s)hostBytes+=s->finish(r,ram);
        selected=displayed=nullptr;uniforms={};mapped={};clears={};
    }
    void seed(Pipeline& r,Memory& ram){
        selected=nullptr;
        const auto base=r.color.base;
        const auto zBase=r.zBase;
        const auto depth=r.zSet;
        // Only synchronize physical reads needed by this batch's import.
        // The other color target remains GPU-owned for VI.
        read(r,ram,base,bytes);
        if(depth)read(r,ram,zBase,bytes);
        for(auto& s:slots)if(s&&s->accepted&&s->base==base){selected=s.get();break;}
        if(!selected){
            for(auto& s:slots)if(s&&!s->accepted){selected=s.get();break;}
        }
        if(!selected){
            for(auto& s:slots)if(!s){s=makeSlot();selected=s.get();break;}
        }
        if(!selected)selected=slots[victim++%slots.size()].get();
        hostBytes+=selected->finish(r,ram);
        selected->base=base;selected->depth=depth;selected->zBase=zBase;
        selected->authority=std::make_unique<ResidentMemory>(ResidentMemory::Layout{base,zBase,2,pixels,depth},ram.size());
        // Other resident copies of the same Z plane were synchronized above.
        // Their colors can still scan out, but they no longer own new Z.
        if(depth)for(auto& s:slots)if(s&&s.get()!=selected&&s->accepted&&s->depth&&s->zBase==zBase)
            s->write(r,ram,zBase,bytes,true);
        const auto* flatColor=uniform(base);
        const auto* flatDepth=depth?uniform(zBase):nullptr;
        if(flatColor&&(!depth||flatDepth)){
            selected->target.clear(flatColor->value,depth?flatDepth->value:65535u,(flatColor->value&1u)?3u:0u);
            ++seedClears;return;
        }
        std::vector<U32> words(2*pixels);
        for(unsigned i=0;i<pixels;++i){
            U32 c=0,z=65535;
            if(!load(ram,base+2*i,2,c)||(depth&&!load(ram,zBase+2*i,2,z)))
                throw std::runtime_error("Native GPU seed outside RDRAM");
            words[2*i]=c;words[2*i+1]=z|(r.hidden.get(base+2*i)<<16);
        }
        selected->target.importState(words);++seedUploads;
    }
    template<class Correct>
    void tryLink(const std::vector<U32>& packet,unsigned groups,unsigned words,
                 const std::vector<ResidentTarget::ShadedSpan>& spans,bool needColorTies,Correct&& correct){
        if(!selected||!selected->authority||spans.empty())return;
        auto& target=selected->target;
        const auto prior=target.precisionReadbackBytes();
        const bool reused=selected->shadeGroups==groups&&selected->shadeWords==words&&
            selected->shadeTrackedTies==needColorTies&&selected->shadeKey==packet;
        bool complete=false,uncorrected=false;
        target.withCurrent([&]{
            if(!reused){
                selected->shadeKey.clear();
                target.shadeDirect(packet,groups,words,needColorTies);
                std::vector<U32> ties;
                if(needColorTies&&!target.readColorTies(ties))return;
                uncorrected=ties.empty();
                target.patchColorTies(correct(ties));
            }
            target.composeShaded(spans);
            complete=target.verifyLinkedStatus()==0;
        });
        if(complete&&uncorrected&&packet.size()<=256u*1024u){
            selected->shadeKey=packet;
            selected->shadeGroups=groups;selected->shadeWords=words;
            selected->shadeTrackedTies=needColorTies;
        }
        if(complete&&reused)++shadeHits;
        if(!complete)return; // Never publish an uncorrected draw.
        metadata+=target.precisionReadbackBytes()-prior;
        for(const auto& span:spans){
            const auto at=span.y*width+span.left,count=span.right-span.left;
            selected->authority->rendered(at,count);
            if(selected->depth&&(span.inputs&4u)&&(span.modes&32u))
                selected->authority->rendered(at,count,true);
        }
        invalidateUniform(selected->base,bytes);
        if(selected->depth)invalidateUniform(selected->zBase,bytes);
        mapped.include(selected->base);
        if(selected->depth)mapped.include(selected->zBase);
        selected->accepted=true;++acceptedFrames;
    }
    bool present(const fresh64::vi::Geometry& v){
        // Prefer an exact match, then the VI's legitimate line-origin alias.
        for(unsigned pass=0;pass<2;++pass)for(auto& s:slots)
            if(s&&s->accepted&&s->authority->gpuReadable()&&((v.origin==s->base)==(pass==0))&&
               s->target.renderNativeVi(v,s->base)){displayed=s.get();++directFrames;return true;}
        return false;
    }
    void blit(){if(displayed)displayed->target.blitToDisplay();}
#ifdef FRESH64_RESIDENT_PROBE
    std::vector<Byte> verifyOutput(){return displayed->target.verifyTexture();}
#endif
    void report()const{
        U64 sync=hostBytes,reused=0;
        for(const auto& s:slots)if(s)reused+=s->target.reusedViFrames();
        for(const auto& s:slots)if(s&&s->authority)sync+=s->authority->stats().pixelsRead*8;
        std::cerr<<"native_resident_batches="<<acceptedFrames<<" direct_vi_frames="<<directFrames
                 <<" reused_vi_frames="<<reused<<" gpu_shade_hits="<<shadeHits<<" guest_sync_bytes="<<sync<<" precision_metadata_bytes="<<metadata<<" seed_clears="<<seedClears<<" seed_uploads="<<seedUploads<<'\n';
    }
};
}
