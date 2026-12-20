#pragma once
#include "rdp_resident.hpp"
#include "rdp_resident_memory.hpp"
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
        U64 used=0,revision=0;
        bool valid=false;
        unsigned changed=0;
    };
    ResidentTarget target;
    std::array<Plane,8> planes{};
    std::array<std::weak_ptr<unsigned>,5> workingTokens{};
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
    struct NativePlane {
        std::unique_ptr<ResidentMemory> owner;
        unsigned fmt=0;
        U32 base=0,zBase=~U32(0);
        U64 age=0;
        bool depthLeader=false;
        unsigned bpp()const{return fmt==2?2:4;}
        bool depth()const{return zBase!=~U32(0);}
    };
    std::array<NativePlane,3> nativePlanes{};
    U32 nativeFirst=~U32(0),nativeLast=0;
    int nativeTxn=-1;
    bool nativeBackup=false;
    struct RowRange {unsigned left=320,right=0;void add(unsigned a,unsigned b){left=std::min(left,a);right=std::max(right,b);}};
    std::array<RowRange,240> nativeColor{},nativeDepth{};
    static bool overlap(U32 a,unsigned n,U32 b,unsigned m){return U64(a)+n>b&&U64(b)+m>a;}
    void updateNativeBounds(){
        nativeFirst=~U32(0);nativeLast=0;
        for(const auto& p:nativePlanes)if(p.owner){
            nativeFirst=std::min(nativeFirst,p.base);nativeLast=std::max(nativeLast,p.base+pixels*p.bpp());
            if(p.depth()){nativeFirst=std::min(nativeFirst,p.zBase);nativeLast=std::max(nativeLast,p.zBase+pixels*2);}
        }
    }
    void selectNative(unsigned slot){
        auto& p=nativePlanes[slot];format=p.fmt;current=&planes[slot];target.selectPlane(slot,format);
    }
    auto nativeFetch(unsigned slot){
        return [this,slot](unsigned first,unsigned count){
            selectNative(slot);auto data=target.readGuest(first,count);
            metrics.downloads+=data.size()*4;metrics.nativeGuestBytes+=data.size()*4;++metrics.nativeGuestReads;
            return data;
        };
    }
    void finishNative(unsigned slot,Pipeline& r,Memory& ram){
        auto& p=nativePlanes[slot];
        if(!p.owner)return;
        p.owner->beforeRead(ram,r.hidden,p.base,pixels*p.bpp(),nativeFetch(slot));
        if(p.depth()&&p.depthLeader)p.owner->beforeRead(ram,r.hidden,p.zBase,pixels*2,nativeFetch(slot));
        p.owner.reset();p.depthLeader=false;planes[slot].valid=false;++metrics.nativeRetirements;
    }
    int workingSlot=-1;
    bool deferred=false,backedUp=false,sharedDisplay=false;
    std::array<U32,4> metadata{};
    U64 workingRevision=0;
    std::array<std::weak_ptr<unsigned>,8> readySlots{};
    static std::int64_t signedDelta(U32 v){return std::int64_t(v)-(v&0x80000000u?4294967296LL:0);}
    void selectWorking(unsigned slot){
        if(slot<3||slot>=planes.size())throw std::runtime_error("Missing deferred shadow");
        current=&planes[slot];format=current->format;target.selectPlane(slot,format);
    }
    void selectWorking(const ExpandedSurface& e){
        if(!e.workingToken)throw std::runtime_error("Missing expanded ownership token");
        selectWorking(*e.workingToken);
    }
    void touchWorking(){current->revision=++workingRevision;}
    void readWorking(ExpandedSurface& e){
        selectWorking(e);
        auto full=target.readGuest(0,pixels);
        metrics.downloads+=full.size()*4;++metrics.workingReads;
        for(unsigned i=0;i<pixels;++i){
            const auto c=rgba(full[2*i]);
            e.coverage[i]=Byte(c[3]);e.depth[i]=full[2*i+1];
            for(unsigned k=0;k<3;++k)e.rgb[3*i+k]=Byte(c[k]);
        }
        // If nothing drew after the seal, the mandatory working read also
        // contains the immutable ready RGB. Do not download it a second time.
        if(e.readyRead&&current->revision==e.readyWorkingRevision){e.readyRgb=e.rgb;e.readyRead={};++metrics.coalescedReads;}
        current->mirror=std::move(full);current->valid=true;
    }
    void clearWorking(ExpandedSurface& e,Color c,unsigned y0,unsigned y1){
        selectWorking(e);
        const bool reset=e.sealed&&e.complete()&&e.presentedSerial==e.serial;
        if(reset){target.resetShadowDepth();metrics.uploads+=16;++metrics.resets;e.covered=0;}
        c[3]=1;
        if(y0==0&&y1==240){
            target.fillPlaneFields(~U32(0),encode32(c),0,0);metrics.uploads+=32;
            e.covered=pixels;e.nonblack=(c[0]||c[1]||c[2])?pixels:0;
        }else{
            const auto status=target.fillShadowRows(y0*320,(y1-y0)*320,encode32(c));
            e.covered=std::size_t(std::int64_t(e.covered)+signedDelta(status[2]));
            e.nonblack=std::size_t(std::int64_t(e.nonblack)+signedDelta(status[3]));
            metrics.uploads+=28;metrics.downloads+=16;++metrics.gpuRowFills;
        }
        if(e.sealed){e.sealed=false;e.onlyClear=true;}
        e.fieldMask=3;e.dirty=true;
        if(c[0]||c[1]||c[2])e.onlyClear=false;
        touchWorking();++metrics.gpuClears;
    }
    std::shared_ptr<unsigned> allocateSnapshot(){
        for(unsigned i=0;i<readySlots.size();++i)if(readySlots[i].expired()){
            auto token=std::make_shared<unsigned>(i);readySlots[i]=token;return token;
        }
        throw std::runtime_error("Ready snapshot pool exhausted");
    }
    ExpandedSurface::EdgeRestore captureEdges(unsigned slot,unsigned rows){
        auto token=allocateSnapshot();selectWorking(slot);target.captureReady(*token);
        return [weak=weak_from_this(),token,rows](ExpandedSurface& e){
            auto owner=weak.lock();if(!owner)throw std::runtime_error("Expired edge snapshot");
            const auto count=rows*320;
            if(e.workingRead){
                owner->selectWorking(e);
                const auto status=owner->target.restoreShadowEdges(*token,count);
                e.nonblack=std::size_t(std::int64_t(e.nonblack)+signedDelta(status[3]));
                owner->metrics.uploads+=20;owner->metrics.downloads+=16;
                owner->touchWorking();++owner->metrics.gpuEdgeRestores;
            }else{
                const auto data=owner->target.readReady(*token);owner->metrics.downloads+=data.size()*4;
                for(unsigned i=0;i<2*count;++i){
                    const auto pos=i<count?i:pixels-2*count+i;
                    const auto c=rgba(data[pos]);for(unsigned k=0;k<3;++k)e.rgb[3*pos+k]=Byte(c[k]);
                }
            }
        };
    }
    void captureSnapshot(ExpandedSurface& e){
        e.readyRead={};e.readyDisplay={};
        auto token=allocateSnapshot();
        selectWorking(e);target.captureReady(*token);e.readyWorkingRevision=current->revision;++metrics.snapshots;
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
        U64 uploads=0,downloads=0,reused=0,patchTiles=0,deltaTiles=0,clears=0,resets=0,shadeReuse=0,denseReads=0,fieldFills=0,metadataReads=0,workingReads=0,snapshots=0,readyReads=0,backupBytes=0,directFrames=0,coalescedReads=0,gpuClears=0,gpuRowFills=0,gpuEdgeRestores=0,
            nativeGuestBytes=0,nativeGuestReads=0,nativeMetadata=0,nativeSeeds=0,nativeReuses=0,nativeRetirements=0,nativeCpuPatches=0,nativeUniformFills=0,nativeDepthCopies=0,nativeGpuFills=0,nativeGpuRects=0;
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
        unsigned slot=unsigned(planes.size());
        bool found=false;
        const unsigned limit=fmt>=4?unsigned(planes.size()):3;
        for(unsigned i=first;i<limit;++i){
            if(fmt>=4&&!workingTokens[i-3].expired())continue;
            auto& p=planes[i];
            if(p.valid&&p.format==fmt&&p.base==base&&p.zBase==zBase){slot=i;found=true;break;}
            if(slot==planes.size()||!p.valid||p.used<planes[slot].used)slot=i;
        }
        if(slot==planes.size())throw std::runtime_error("No free expanded GPU plane");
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
    template<class Action>
    bool transaction(unsigned fmt,bool software,Action&& action){
        if(!started){target.start(320,240,fmt,2,software);started=true;}
        bool result=false;
        // Keep one EGL binding across seed, shade, both resolves and their
        // status reads. Restore SDL/the caller only after the transaction.
        target.withCurrent([&]{result=action();});
        return result;
    }
    void blit(){target.blitToDisplay();}
    std::vector<Byte> verifyOutput(){return target.verifyTexture();}
    bool ownsNative()const{return nativeFirst<nativeLast;}
    std::pair<U32,U32> nativeBounds()const{return {nativeFirst,nativeLast};}
    bool nativeTouches(U32 at,unsigned bytes)const{
        if(!bytes||at>=nativeLast||U64(at)+bytes<=nativeFirst)return false;
        for(const auto& p:nativePlanes)if(p.owner&&
            (overlap(at,bytes,p.base,pixels*p.bpp())||(p.depth()&&overlap(at,bytes,p.zBase,pixels*2))))return true;
        return false;
    }
    void accessNative(Pipeline& r,Memory& ram,U32 at,unsigned bytes,bool write=false,bool replacesHidden=false){
        if(!nativeTouches(at,bytes))return;
        if(nativeTxn>=0)throw std::runtime_error("Guest access during native transaction");
        for(unsigned i=0;i<nativePlanes.size();++i)if(auto& p=nativePlanes[i];p.owner){
            if(write)p.owner->beforeWrite(ram,r.hidden,at,bytes,nativeFetch(i),replacesHidden);
            else p.owner->beforeRead(ram,r.hidden,at,bytes,nativeFetch(i));
        }
    }
    bool clearNativeRows(U32 base,unsigned first,unsigned count,U32 value){
        if(!count||first>pixels||count>pixels-first||count%32)return false;
        for(unsigned i=0;i<nativePlanes.size();++i){
            auto& p=nativePlanes[i];if(!p.owner)continue;
            const bool c=p.fmt==2&&p.base==base,z=p.depthLeader&&p.depth()&&p.zBase==base;
            if(!c&&!z)continue;
            selectNative(i);
            target.fillNativeRows(first,count,c?~U32(0):0,c?value:0,c?0xffff0000u:65535u,
                c?((value&1)?3u<<16:0):value);
            p.owner->overwriteGpu(first,count,z);
            metrics.uploads+=40;++metrics.nativeGpuFills;return true;
        }
        return false;
    }
    bool clearNativeRect(U32 base,unsigned x,unsigned y,unsigned w,unsigned h,U32 fill){
        for(unsigned i=0;i<nativePlanes.size();++i){
            auto& p=nativePlanes[i];
            if(!p.owner||p.fmt!=2||p.base!=base)continue;
            target.withCurrent([&]{
                selectNative(i);target.fillNativeRect(x,y,w,h,fill);
            });
            for(unsigned j=y;j<y+h;++j)p.owner->overwriteGpu(j*320+x,w);
            metrics.uploads+=36;++metrics.nativeGpuRects;return true;
        }
        return false;
    }
    void finishNative(Pipeline& r,Memory& ram){
        if(nativeTxn>=0)throw std::runtime_error("Uncommitted native transaction");
        for(unsigned i=0;i<nativePlanes.size();++i)finishNative(i,r,ram);
        updateNativeBounds();
    }
    // Native packed planes remain authoritative across guest lists. Only
    // CPU-newer fields are patched; a shared Z image transfers ownership
    // independently of the two resident color buffers.
    void beginNative(Pipeline& r,Memory& ram,unsigned fmt,U32 base,U32 zBase,bool software){
        if(!started){target.start(320,240,fmt,2,software);started=true;}
        if(nativeTxn>=0)throw std::runtime_error("Nested native resolve");
        const unsigned bpp=fmt==2?2:4;
        const bool depth=zBase!=~U32(0);
        unsigned slot=0;bool found=false;
        for(unsigned i=0;i<nativePlanes.size();++i){
            auto& p=nativePlanes[i];
            if(p.owner&&p.fmt==fmt&&p.base==base&&p.zBase==zBase){slot=i;found=true;break;}
            if(!p.owner||(nativePlanes[slot].owner&&p.age<nativePlanes[slot].age))slot=i;
        }
        // Retire only cross-plane aliases. Exact shared Z images move
        // directly between native SSBOs with their per-pixel authority.
        for(unsigned i=0;i<nativePlanes.size();++i){
            auto& p=nativePlanes[i];if(!p.owner||(found&&i==slot))continue;
            const bool alias=overlap(base,pixels*bpp,p.base,pixels*p.bpp())||
                (p.depth()&&overlap(base,pixels*bpp,p.zBase,pixels*2))||
                (depth&&overlap(zBase,pixels*2,p.base,pixels*p.bpp()))||
                (depth&&p.depth()&&p.zBase!=zBase&&overlap(zBase,pixels*2,p.zBase,pixels*2));
            if(alias)finishNative(i,r,ram);
        }
        int source=-1;
        if(depth)for(unsigned i=0;i<nativePlanes.size();++i){
            auto& q=nativePlanes[i];
            if(q.owner&&q.depthLeader&&q.zBase==zBase&&(!found||i!=slot)){source=int(i);break;}
        }
        if(!found&&source==int(slot)){
            // Keep the latest depth allocation alive until its device-local
            // copy. Prefer a free color slot, otherwise the oldest other one.
            unsigned victim=unsigned((slot+1)%nativePlanes.size());
            for(unsigned i=0;i<nativePlanes.size();++i)if(int(i)!=source&&
                (!nativePlanes[i].owner||(nativePlanes[victim].owner&&nativePlanes[i].age<nativePlanes[victim].age)))victim=i;
            slot=victim;
        }
        auto& p=nativePlanes[slot];
        if(!found){
            finishNative(slot,r,ram);
            p.fmt=fmt;p.base=base;p.zBase=zBase;
            selectNative(slot);
            std::vector<U32> words(2*pixels);
            for(unsigned i=0;i<pixels;++i){
                U32 c=0,z=65535;
                if(!load(ram,base+i*bpp,bpp,c)||(depth&&source<0&&!load(ram,zBase+i*2,2,z)))throw std::runtime_error("Native import exceeds RAM");
                words[2*i]=c;words[2*i+1]=z|(bpp==2?r.hidden.get(base+i*bpp)<<16:0);
            }
            bool uniform=true;
            for(unsigned i=2;i<words.size()&&uniform;i+=2)uniform=words[i]==words[0]&&words[i+1]==words[1];
            if(uniform){target.clear(words[0],words[1]&65535,words[1]>>16);metrics.uploads+=24;++metrics.clears;}
            else{target.importState(words);metrics.uploads+=(words.size()+4)*4;}
            p.owner=std::make_unique<ResidentMemory>(ResidentMemory::Layout{base,zBase,bpp,pixels,depth,320,128},ram.size());
            ++metrics.nativeSeeds;
        }else{++metrics.nativeReuses;++metrics.reused;}
        selectNative(slot);
        if(source>=0){
            auto& old=nativePlanes[unsigned(source)];
            target.copyNativeDepth(unsigned(source));metrics.uploads+=16;++metrics.nativeDepthCopies;
            p.owner->takeDepthFrom(*old.owner);old.depthLeader=false;
        }
        p.depthLeader=depth;
        {
            auto& m=*p.owner;
            if(!m.gpuReadable()||(depth&&!m.gpuReadable(true))){
                bool flatC=m.allCpuDirty(),flatZ=depth&&m.allCpuDirty(true);
                U32 firstC=0,firstZ=0,firstHidden=bpp==2?r.hidden.get(base):0;
                load(ram,base,bpp,firstC);if(depth)load(ram,zBase,2,firstZ);
                for(unsigned i=0;i<pixels&&(flatC||flatZ);++i){
                    U32 c=0,z=0;
                    if(flatC){load(ram,base+i*bpp,bpp,c);flatC=c==firstC&&(bpp!=2||r.hidden.get(base+i*bpp)==firstHidden);}
                    if(flatZ){load(ram,zBase+2*i,2,z);flatZ=z==firstZ;}
                }
                if(flatC||flatZ){
                    const U32 mask=(flatC&&bpp==2?0xffff0000u:0)|(flatZ?65535u:0);
                    target.fillPlaneFields(flatC?~U32(0):0,flatC?firstC:0,mask,
                        (flatC&&bpp==2?firstHidden<<16:0)|(flatZ?firstZ:0));
                    metrics.uploads+=32;++metrics.nativeUniformFills;
                }
                fieldPatch.clear();
                for(unsigned i=0;i<pixels;++i){
                    const auto dirty=m.cpuMask(i);
                    const bool c=(dirty&1)&&!flatC,z=(dirty&2)&&!flatZ;
                    if(!c&&!z)continue;
                    U32 cv=0,zv=0;
                    if(c)load(ram,base+i*bpp,bpp,cv);
                    if(z)load(ram,zBase+i*2,2,zv);
                    const U32 mask=(c&&bpp==2?0xffff0000u:0)|(z?65535u:0);
                    fieldPatch.insert(fieldPatch.end(),{i,c?~U32(0):0,cv,mask,zv|(c&&bpp==2?r.hidden.get(base+i*bpp)<<16:0)});
                }
                if(!fieldPatch.empty()){
                    target.patchFields(fieldPatch);metrics.uploads+=(fieldPatch.size()+5)*4;
                    metrics.nativeCpuPatches+=fieldPatch.size()/5;
                }
                m.acknowledgeCpu();
            }
        }
        p.age=++age;updateNativeBounds();
        selectNative(slot);target.backup(false,1);metrics.backupBytes+=pixels*8;
        nativeTxn=int(slot);nativeBackup=true;complete=false;life=0;
        nativeColor={};nativeDepth={};
    }
    void abortNative(){
        if(nativeTxn<0)return;
        if(nativeBackup){selectNative(unsigned(nativeTxn));target.backup(true,1);metrics.backupBytes+=pixels*8;}
        nativeTxn=-1;nativeBackup=false;
    }
    void commitNative(){
        if(nativeTxn<0)throw std::runtime_error("Missing native transaction");
        auto& p=nativePlanes[unsigned(nativeTxn)];
        for(unsigned y=0;y<240;++y){
            const auto c=nativeColor[y],z=nativeDepth[y];
            if(c.right>c.left)p.owner->rendered(y*320+c.left,c.right-c.left);
            if(p.depth()&&z.right>z.left)p.owner->rendered(y*320+z.left,z.right-z.left,true);
        }
        nativeTxn=-1;nativeBackup=false;
    }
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
            workingSlot=int(*e.workingToken);selectWorking(e);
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
        if(backedUp){selectWorking(unsigned(workingSlot));target.backup(true);metrics.backupBytes+=pixels*8;}
        else if(deferred){if(current)current->valid=false;workingSlot=-1;}
        deferred=false;backedUp=false;workingSlot=-1;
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
            auto token=std::make_shared<unsigned>(unsigned(workingSlot));
            workingTokens[unsigned(workingSlot)-3]=token;e.workingToken=token;
            auto weak=weak_from_this();
            e.workingRead=[weak](ExpandedSurface& surface){
                auto owner=weak.lock();if(!owner)throw std::runtime_error("Expired working shadow");
                owner->readWorking(surface);
            };
            e.workingClear=[weak](ExpandedSurface& surface,Color color,unsigned y0,unsigned y1){
                auto owner=weak.lock();if(!owner)throw std::runtime_error("Expired working shadow");
                owner->clearWorking(surface,color,y0,y1);
            };
            e.captureEdges=[weak,slot=unsigned(workingSlot)](unsigned rows){
                auto owner=weak.lock();if(!owner)throw std::runtime_error("Expired working shadow");
                return owner->captureEdges(slot,rows);
            };
            e.readyCapture=[weak](ExpandedSurface& surface){
                auto owner=weak.lock();if(!owner)throw std::runtime_error("Expired working shadow");
                owner->captureSnapshot(surface);
            };
        }
        if(e.sealed){e.sealed=false;e.onlyClear=true;if(reset)e.dirty=false;}
        e.covered=std::size_t(cv);e.nonblack=std::size_t(nb);e.fieldMask=3;
        if(life&1u){e.dirty=true;e.onlyClear=false;}
        touchWorking();current->valid=false;deferred=false;backedUp=false;workingSlot=-1;
        return true;
    }
    void secondPlane(unsigned fmt,U32 base,const std::vector<U32>& state){
        select(fmt,base,0,state);
    }
    template<class Correct>
    void tryLink(const std::vector<U32>& packet,unsigned g,unsigned w,
                 const std::vector<ResidentTarget::ShadedSpan>& spans,bool needColorTies,Correct&& correct){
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
                target.shadeDirect(packet,g,w,needColorTies);
                if(needColorTies){
                    std::vector<U32> ties;
                    if(!target.readColorTies(ties))return;
                    target.patchColorTies(correct(ties));
                }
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
            if(nativeTxn>=0&&format<4){
                target.resetStatus();target.composeShaded(tagged);
                const auto s=target.linkedStatus();metrics.downloads+=8;metrics.nativeMetadata+=8;
                if(s[0])return;
                for(const auto& span:tagged){
                    nativeColor[span.y].add(span.left,span.right);
                    if((span.inputs&4u)&&(span.modes&32u))nativeDepth[span.y].add(span.left,span.right);
                }
                complete=true;return;
            }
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
