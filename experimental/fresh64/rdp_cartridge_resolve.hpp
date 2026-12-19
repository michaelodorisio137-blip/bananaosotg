#pragma once
#include "rdp_resident.hpp"
#include <memory>

namespace fresh64::rdp {
// Both plane types retain their own GPU SSBOs. CPU mirrors are authoritative
// at guest/VI boundaries; compare the next seed against the exact last
// synchronized GPU state, never a hash or an assumed untouched framebuffer.
class CartridgeResolve : public std::enable_shared_from_this<CartridgeResolve> {
    static constexpr unsigned pixels=320*240,tileWords=64,tiles=pixels/32;
    struct Plane {
        unsigned format=0;
        U32 base=0,zBase=0;
        std::vector<U32> mirror;
        U64 used=0;
        bool valid=false;
        unsigned changed=0;
    };
    ResidentTarget target;
    std::array<Plane,6> planes{};
    Plane* current=nullptr;
    bool started=false,shaded=false,complete=false,persistent;
    unsigned format=0;
    std::vector<U32> key,patch,delta,status;
    unsigned groups=0,words=0;
    std::vector<U32> fieldPatch;
    struct ShadeCache {std::vector<U32> packet;unsigned groups=0,words=0;U64 used=0;bool valid=false;};
    std::array<ShadeCache,4> shadeCache{};
    U64 shadeAge=0;
    int activeShade=-1;
    bool batchShadeHit=false;
    U64 age=0;
    U32 life=0;
    int workingSlot=-1;
    bool deferred=false,backedUp=false,sharedDisplay=false;
    std::array<U32,4> metadata{};
    U64 workingRevision=0,snapshotRevision=0;
    std::array<std::weak_ptr<unsigned>,8> readySlots{};
    static std::int64_t signedDelta(U32 v){return std::int64_t(v)-(v&0x80000000u?4294967296LL:0);}
    void selectWorking(){
        if(workingSlot<3||workingSlot>=6)throw std::runtime_error("Missing deferred shadow");
        current=&planes[unsigned(workingSlot)];format=current->format;
        target.selectPlane(unsigned(workingSlot),format);
    }
    void readWorking(ExpandedSurface& e){
        selectWorking();
        auto full=target.readGuest(0,pixels);
        metrics.downloads+=full.size()*4;++metrics.workingReads;
        for(unsigned i=0;i<pixels;++i){
            const auto c=rgba(full[2*i]);
            e.coverage[i]=Byte(c[3]);e.depth[i]=full[2*i+1];
            for(unsigned k=0;k<3;++k)e.rgb[3*i+k]=Byte(c[k]);
        }
        // If nothing drew after the seal, the mandatory working read also
        // contains the immutable ready RGB. Do not download it a second time.
        if(e.readyRead&&workingRevision==snapshotRevision){e.readyRgb=e.rgb;e.readyRead={};++metrics.coalescedReads;}
        current->mirror=std::move(full);current->valid=true;workingSlot=-1;
    }
    void clearWorking(ExpandedSurface& e,Color c){
        selectWorking();
        // A whole progressive raw fill sets all RGB/coverage but must
        // preserve Z unless the previous complete VI was consumed.
        const bool reset=e.sealed&&e.complete()&&e.presentedSerial==e.serial;
        if(reset){target.resetShadowDepth();metrics.uploads+=16;++metrics.resets;}
        c[3]=1;target.fillPlaneFields(~U32(0),encode32(c),0,0);metrics.uploads+=32;
        if(e.sealed){e.sealed=false;e.onlyClear=true;}
        e.covered=pixels;e.nonblack=(c[0]||c[1]||c[2])?pixels:0;
        e.fieldMask=3;e.dirty=true;
        if(e.nonblack)e.onlyClear=false;
        ++workingRevision;++metrics.gpuClears;
    }
    void captureSnapshot(ExpandedSurface& e){
        // The four VI layout/cache entries can each retain a sealed
        // snapshot even as the single working owner moves between them.
        e.readyRead={};e.readyDisplay={};
        std::shared_ptr<unsigned> token;
        for(unsigned i=0;i<readySlots.size();++i)if(readySlots[i].expired()){
            token=std::make_shared<unsigned>(i);readySlots[i]=token;break;
        }
        if(!token)throw std::runtime_error("Ready snapshot pool exhausted");
        selectWorking();target.captureReady(*token);snapshotRevision=workingRevision;++metrics.snapshots;
        e.readyRgb.clear();
        if(sharedDisplay)e.readyDisplay=[weak=weak_from_this(),token]{
            auto owner=weak.lock();if(!owner)throw std::runtime_error("Expired ready shadow");
            owner->target.renderReady(*token);++owner->metrics.directFrames;
        };
        else e.readyDisplay={};
        e.readyRead=[weak=weak_from_this(),token](ExpandedSurface& surface){
            auto owner=weak.lock();if(!owner)throw std::runtime_error("Expired ready shadow");
            const auto full=owner->target.readReady(*token);
            owner->metrics.downloads+=full.size()*4;++owner->metrics.readyReads;
            surface.readyRgb.resize(pixels*3);
            for(unsigned i=0;i<pixels;++i){
                const auto c=rgba(full[i]);
                for(unsigned k=0;k<3;++k)surface.readyRgb[3*i+k]=Byte(c[k]);
            }
        };
    }
public:
    struct Metrics {
        U64 uploads=0,downloads=0,reused=0,patchTiles=0,deltaTiles=0,clears=0,resets=0,shadeReuse=0,denseReads=0,fieldFills=0,metadataReads=0,workingReads=0,snapshots=0,readyReads=0,backupBytes=0,directFrames=0,coalescedReads=0,gpuClears=0;
    } metrics;
    explicit CartridgeResolve(bool keep=true):persistent(keep){}
private:
    void select(unsigned fmt,U32 base,U32 zBase,const std::vector<U32>& state){
        if(state.size()!=2*pixels)throw std::runtime_error("Invalid cartridge plane");
        complete=false;life=0;format=fmt;
        if(!persistent){
            target.importPlane(fmt,state);metrics.uploads+=state.size()*4;
            return;
        }
        const unsigned first=fmt>=4?3:0;
        unsigned slot=first;
        bool found=false;
        for(unsigned i=first;i<first+3;++i){
            auto& p=planes[i];
            if(p.valid&&p.format==fmt&&p.base==base&&p.zBase==zBase){slot=i;found=true;break;}
            if(!p.valid||p.used<planes[slot].used)slot=i;
        }
        auto& p=planes[slot];
        current=&p;target.selectPlane(slot,fmt);
        p.used=++age;p.format=fmt;p.base=base;p.zBase=zBase;
        const bool valid=found&&p.valid&&p.mirror.size()==state.size();
        if(!valid)p.changed=0;
        p.valid=false;
        if(valid&&p.mirror==state){
            ++metrics.reused;
        }else{
            // Uniform clears are common for color and Z. A consumed expanded
            // frame can also reset coverage and depth while retaining RGB.
            bool uniform=true,reset=valid&&fmt>=4;
            for(unsigned i=0;i<state.size()&&(uniform||reset);i+=2){
                uniform=uniform&&state[i]==state[0]&&state[i+1]==state[1];
                reset=reset&&state[i]==(p.mirror[i]&0xffffff00u)&&state[i+1]==0xffffffffu;
            }
            if(uniform){
                if(fmt>=4)target.clear(state[0],state[1]);
                else target.clear(state[0],state[1]&65535u,state[1]>>16);
                metrics.uploads+=24;++metrics.clears;
            }else if(reset){
                target.resetShadowDepth();metrics.uploads+=16;++metrics.resets;
            }else{
                patch.clear();
                if(valid)for(unsigned t=0;t<tiles;++t){
                    const auto at=t*tileWords;
                    if(std::equal(state.begin()+at,state.begin()+at+tileWords,p.mirror.begin()+at))continue;
                    patch.push_back(t);
                    patch.insert(patch.end(),state.begin()+at,state.begin()+at+tileWords);
                }
                // A native depth clear often changes just Z, while hidden
                // coverage and RGB still vary. Detect independently uniform
                // fields and let GLES fill them in place, then patch only
                // residual tiles. Compare packet cost before using it.
                bool fieldFill=false;
                if(valid&&patch.size()>=8*65){
                    U32 varying0=0,varying1=0;
                    for(unsigned i=0;i<state.size();i+=2){
                        varying0|=state[i]^state[0];varying1|=state[i+1]^state[1];
                    }
                    U32 mask0=0,mask1=0;
                    if(fmt>=4){
                        if(!(varying0&0xffffff00u))mask0|=0xffffff00u;
                        if(!(varying0&255u))mask0|=255u;
                        if(!varying1)mask1=~U32(0);
                    }else{
                        if(!varying0)mask0=~U32(0);
                        if(!(varying1&65535u))mask1|=65535u;
                        if(!(varying1&0xffff0000u))mask1|=0xffff0000u;
                    }
                    if(mask0||mask1){
                        const auto value0=state[0]&mask0,value1=state[1]&mask1;
                        fieldPatch.clear();
                        for(unsigned t=0;t<tiles;++t){
                            const auto at=t*tileWords;bool differs=false;
                            for(unsigned j=at;j<at+tileWords&&!differs;j+=2)
                                differs=((p.mirror[j]&~mask0)|value0)!=state[j]||
                                        ((p.mirror[j+1]&~mask1)|value1)!=state[j+1];
                            if(differs){
                                fieldPatch.push_back(t);
                                fieldPatch.insert(fieldPatch.end(),state.begin()+at,state.begin()+at+tileWords);
                            }
                        }
                        if(fieldPatch.size()+8<std::min(patch.size(),state.size())){
                            target.fillPlaneFields(mask0,value0,mask1,value1);
                            metrics.uploads+=32;++metrics.fieldFills;
                            patch.swap(fieldPatch);fieldFill=true;
                        }
                    }
                }
                if(fieldFill||(valid&&patch.size()+4<state.size())){
                    if(!patch.empty()){
                        target.patchTiles(patch);metrics.uploads+=(patch.size()+4)*4;
                        metrics.patchTiles+=patch.size()/65;
                    }
                }else{
                    target.importState(state);metrics.uploads+=(state.size()+4)*4;
                }
            }
            p.mirror=state;
        }
        p.valid=true;
    }
public:
    void startDisplay(bool software){
        if(started)throw std::runtime_error("Cartridge context already started");
        target.start(320,240,2,2,software,true);started=true;sharedDisplay=true;
    }
    void blit(){target.blitToDisplay();}
    std::vector<Byte> verifyOutput(){return target.verifyTexture();}
    void seed(unsigned fmt,U32 base,U32 zBase,const std::vector<U32>& state,bool software){
        if(!started){target.start(320,240,fmt,2,software);started=true;}
        if(!persistent)shaded=false;
        select(fmt,base,zBase,state);
    }
    // Keep the expanded plane authoritative across draw batches. Only its
    // lifecycle counters cross the GPU boundary; native guest writes still
    // use exact delta records. A GPU-local backup handles precision failure.
    void beginDeferred(ExpandedSurface& e,unsigned fmt,bool reset,const std::vector<U32>& state){
        deferred=true;backedUp=false;complete=false;life=0;
        if(e.workingRead){
            selectWorking();
            if(format!=fmt||current->base!=e.base)throw std::runtime_error("Deferred layout changed");
            target.backup();backedUp=true;metrics.backupBytes+=pixels*8;
            if(reset){target.resetShadowDepth();metrics.uploads+=16;++metrics.resets;}
            ++metrics.reused;
        }else{
            select(fmt,e.base,0,state);
            workingSlot=int(current-planes.data());
        }
    }
    void abortDeferred(){
        if(backedUp){selectWorking();target.backup(true);metrics.backupBytes+=pixels*8;}
        else if(deferred){if(current)current->valid=false;workingSlot=-1;}
        deferred=false;backedUp=false;
    }
    bool commitDeferred(ExpandedSurface& e,bool reset){
        if(!deferred||!complete)return false;
        const bool previous=bool(e.workingRead);
        if(!(life&2u)){
            abortDeferred();
            return true;
        }
        std::size_t oldNonblack=e.nonblack;
        if(!previous){
            oldNonblack=0;
            for(unsigned i=0;i<pixels;++i)if(e.rgb[3*i]||e.rgb[3*i+1]||e.rgb[3*i+2])++oldNonblack;
        }
        const auto cv=std::int64_t(reset?0:e.covered)+signedDelta(metadata[2]);
        const auto nb=std::int64_t(oldNonblack)+signedDelta(metadata[3]);
        if(cv<0||cv>pixels||nb<0||nb>pixels)return false;
        // Install callbacks before committing lifecycle state.
        if(!previous){
            auto weak=weak_from_this();
            e.workingRead=[weak](ExpandedSurface& surface){
                auto owner=weak.lock();if(!owner)throw std::runtime_error("Expired working shadow");
                owner->readWorking(surface);
            };
            e.workingClear=[weak](ExpandedSurface& surface,Color color){
                auto owner=weak.lock();if(!owner)throw std::runtime_error("Expired working shadow");
                owner->clearWorking(surface,color);
            };
            e.readyCapture=[weak](ExpandedSurface& surface){
                auto owner=weak.lock();if(!owner)throw std::runtime_error("Expired working shadow");
                owner->captureSnapshot(surface);
            };
        }
        if(e.sealed){e.sealed=false;e.onlyClear=true;if(reset)e.dirty=false;}
        e.covered=std::size_t(cv);e.nonblack=std::size_t(nb);e.fieldMask=3;
        if(life&1u){e.dirty=true;e.onlyClear=false;}
        ++workingRevision;current->valid=false;deferred=false;backedUp=false;
        return true;
    }
    void secondPlane(unsigned fmt,U32 base,const std::vector<U32>& state){
        select(fmt,base,0,state);
    }
    template<class Correct>
    void tryLink(const std::vector<U32>& packet,unsigned g,unsigned w,
                 const std::vector<ResidentTarget::ShadedSpan>& spans,bool,Correct&& correct){
        if(spans.empty())return;
        target.withCurrent([&]{
            bool cache=shaded&&groups==g&&words==w&&key==packet;
            // Preserve corrected shader output for up to four exact packets,
            // bounded to at most 4 MiB per cached output. Large lists use an
            // uncached scratch buffer and cannot evict smaller hot lists.
            const bool cacheable=persistent&&packet.size()+w<=1024u*1024u&&packet.size()<=256u*1024u;
            if(!cache&&cacheable){
                for(unsigned i=0;i<shadeCache.size();++i){
                    auto& item=shadeCache[i];
                    if(item.valid&&item.groups==g&&item.words==w&&item.packet==packet){
                        target.selectShade(i+1,w);activeShade=int(i);
                        key=packet;groups=g;words=w;shaded=cache=true;break;
                    }
                }
            }
            if(!cache){
                shaded=false;activeShade=-1;
                if(cacheable){
                    unsigned victim=0;
                    for(unsigned i=0;i<shadeCache.size();++i){
                        if(!shadeCache[i].valid){victim=i;break;}
                        if(shadeCache[i].used<shadeCache[victim].used)victim=i;
                    }
                    activeShade=int(victim);shadeCache[victim].valid=false;
                }
                target.selectShade(unsigned(activeShade+1),0);
                target.shadeDirect(packet,g,w,true);
                std::vector<U32> ties;
                if(!target.readColorTies(ties))return;
                target.patchColorTies(correct(ties));
                key=packet;groups=g;words=w;shaded=true;
                if(activeShade>=0){
                    auto& item=shadeCache[unsigned(activeShade)];
                    item.packet=packet;item.groups=g;item.words=w;item.valid=true;
                }
            }else if(persistent&&format<4)++metrics.shadeReuse;
            if(activeShade>=0)shadeCache[unsigned(activeShade)].used=++shadeAge;
            if(format<4)batchShadeHit=cache;
            auto tagged=spans;
            if(format>=4)for(auto& span:tagged)span.inputs|=0x10000u;
            // Before dispatch the selected mirror is known exact; after
            // dispatch it is invalid until every changed tile is reconciled.
            if(persistent)current->valid=false;
            // Dense moving scenes can change most tiles. Avoid the GPU
            // compaction barriers when the previous use of this exact plane
            // was dense and the shader packet changed. An identical shade
            // can instead make a nearly empty delta, so always compact it.
            if(deferred){
                target.composeShaded(tagged,false,true);
                metadata=target.deferredStatus();metrics.downloads+=16;++metrics.metadataReads;
                complete=metadata[0]==0;life=metadata[1];
                return;
            }
            const bool dense=persistent&&!batchShadeHit&&current->changed*4>tiles*3;
            if(dense)target.resetStatus();
            target.composeShaded(tagged,persistent&&!dense);
            if(!persistent){
                const auto s=target.linkedStatus();complete=s[0]==0;life=s[1];
                return;
            }
            if(dense){
                const auto s=target.linkedStatus();metrics.downloads+=8;
                if(s[0])return;
                const auto full=target.readGuest(0,pixels);
                metrics.downloads+=full.size()*4;++metrics.denseReads;
                delta.clear();
                for(unsigned t=0;t<tiles;++t){
                    const auto at=t*tileWords;
                    if(std::equal(full.begin()+at,full.begin()+at+tileWords,current->mirror.begin()+at))continue;
                    delta.push_back(t);
                    delta.insert(delta.end(),full.begin()+at,full.begin()+at+tileWords);
                }
                status={unsigned(delta.size()/65),0,s[1]};
            }else{
                const bool ok=target.readDelta(delta,status);
                metrics.downloads+=12;
                if(!ok)return;
                metrics.downloads+=delta.size()*4;
            }
            std::array<bool,tiles> seen{};
            for(unsigned i=0;i<delta.size();i+=65){
                const auto tile=delta[i];
                if(tile>=tiles||seen[tile])throw std::runtime_error("Invalid GPU delta tile");
                seen[tile]=true;
                std::copy_n(delta.begin()+i+1,tileWords,current->mirror.begin()+tile*tileWords);
            }
            current->changed=unsigned(delta.size()/65);metrics.deltaTiles+=current->changed;life=status[2];
            current->valid=true;complete=true;
        });
    }
    bool ready()const{return complete;}
    // The CPU receives only tiles modified relative to its exact seed.
    // An empty list is a successful resolve with no framebuffer changes.
    std::vector<U32> changedTiles(){
        if(!complete)throw std::runtime_error("Unresolved cartridge plane");
        if(persistent)return delta;
        metrics.downloads+=pixels*8;
        const auto full=target.readGuest(0,pixels);
        std::vector<U32> all;all.reserve(tiles*65);
        for(unsigned t=0;t<tiles;++t){
            all.push_back(t);
            all.insert(all.end(),full.begin()+t*tileWords,full.begin()+(t+1)*tileWords);
        }
        return all;
    }
    U32 shadowChanges()const{return life;}
};
}
