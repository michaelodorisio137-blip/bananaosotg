#pragma once
#include <chrono>
#include <condition_variable>
#include <exception>
#include <memory>
#include <mutex>
#include <thread>
#include "rdp_reference.hpp"
#include "gles_compute.hpp"
#include "rdp_shader.hpp"
#include "rdp_native_owner.hpp"
#include "rdp_cartridge_resolve.hpp"
#ifdef FRESH64_RESIDENT_PROBE
#include "rdp_resident_probe.hpp"
#endif

namespace fresh64::rdp {
class ComputeRdp final : private SpanSink {
public:
    struct Metrics {
        U64 upload=0,readback=0,hits=0,avoided=0,background=0;
        double waitMs=0,overlapMs=0;
        double dispatchMs=0,resolveMs=0;
    };
private:
    using Clock=std::chrono::steady_clock;
    using Millis=std::chrono::duration<double,std::milli>;
    Metrics totals,published;
    std::unique_ptr<NativeOwner> nativeOwner;
    bool cartridgeEnabled=false,softwareAllowed=false,cartridgePersistent=true,cartridgeDeferred=false,cartridgeNative=false;
    bool nativeAdaptive=false;
    // The original empty-drive intro favors overlapping CPU/RSP work and
    // the threaded legacy shader. Lazy native feedback disables the worker
    // and can stall the intro; restore the selected cartridge path at insert.
    bool introProfile=false,introThreaded=false,introSavedCart=false,introSavedNative=false;
    U64 nativeWindowBatches=0,nativeWindowBytes=0,nativeWindowMaps=0,nativeAdaptiveRetreats=0;
    unsigned cartridgeMinFragments=250000;
    U64 cartridgeBatches=0,cartridgeFallbacks=0,solidGpuRects=0;
#ifdef FRESH64_RESIDENT_PROBE
    unsigned pendingResidentProbes=0,verifiedResidentBatches=0;
#endif
    U64 publishedBatches=0;
    // Only the host thread changes queued. The worker owns its pipeline,
    // scratch RDRAM, GL context and the current immutable draw list until
    // the host observes completion under the lock. No guest pointers escape.
    struct Worker {
        Pipeline pipeline;
        Memory scratch;
        std::mutex mutex;
        std::condition_variable changed;
        bool requested=false,done=false,stop=false;
        std::exception_ptr error;
        U64 serial=0;
        std::thread thread;
    };
    std::unique_ptr<Worker> worker;
    bool queued=false;
    U32 frameBase=0,frameAlias=0;
    bool hasFrame=false;
    bool reuse=false;
    ComputeDevice device;
    std::shared_ptr<CartridgeResolve> cartridgeResolve;
    bool enabled=false,forced=false;
    std::string failure="Software selected";
    struct Draw {
        U64 modes,combine;
        U32 prim,env,lod,depth,blend;
        Pipeline::Filter filter;
        bool combineSet;
        Bounds scissor;
        unsigned field;
        unsigned op,tile,tmem,start,end;
        Tile tiles[2];
        std::array<U64,22> command{};
        Draw(const Pipeline& r,unsigned code,unsigned t,unsigned snapshot,unsigned first):
            modes(r.modes),combine(r.combine),prim(r.primitive),env(r.environment),lod(r.primitiveLod),
            depth(r.primitiveDepth),blend(r.blend),filter(r.filter),combineSet(r.combineSet),
            scissor(r.scissor),field(r.scissorField),
            op(code),tile(t),tmem(snapshot),start(first),end(first),tiles{r.tiles[t],r.tiles[(t+1)&7]}{}
        bool usesDepth()const{return ((op<16&&(op&1))||(modes&4))&&(modes&48);}
        void restore(Pipeline& r)const{
            r.modes=modes;r.combine=combine;r.primitive=prim;r.environment=env;r.primitiveLod=lod;
            r.primitiveDepth=depth;r.blend=blend;r.filter=filter;r.combineSet=combineSet;
            r.scissor=scissor;r.scissorField=field;
            r.tiles[tile]=tiles[0];r.tiles[(tile+1)&7]=tiles[1];
        }
    };
    struct Row {
        int x,y;
        unsigned count,start;
        bool projected;
        std::uint16_t firstFull,afterFull;
        unsigned edges;
        double anchor,dy;
    };
    std::vector<Draw> draws;
    std::vector<Row> rows;
    std::vector<U32> packet{0},blocks,output;
    // Cache the pure shader result, never the framebuffer. The CPU still
    // applies the current Z, blend, clipping, tie and hidden-bit rules.
    struct Shaded {std::vector<U32> inputs,results;};
    std::array<Shaded,4> recent;
    unsigned victim=0;
    const ExpandedSurface* surface=nullptr;
    U64 snapshotSerial=0;
    unsigned snapshot=0,commandBase=0,fragments=0,resultWords=0;
    // Keep terminal edge fills in order after the draws that supply their
    // saved pixels. The tail is bounded and never crosses another draw.
    std::array<U64,16> tail{};
    unsigned tailSize=0;
    U64 tailModes=0;
    void applyTail(Pipeline& r,Memory& ram){
        for(unsigned i=0;i<tailSize;++i)r.execute(ram,unsigned(tail[i]>>56)&63,&tail[i]);
    }
    U64 triangles=0,rectangles=0,pixels=0,dispatches=0,replayed=0,ties=0,zTies=0;
    struct Range {
        unsigned begin=0,end=0;
        bool touches(unsigned a,unsigned bytes)const{return a<end&&begin<a+bytes;}
    } color,z;
    static U32 fp(double d){
        float f=float(d);U32 u;std::memcpy(&u,&f,4);return u;
    }
    // Eight staggered tests reduce to four packed half-open intervals.
    // Convert at double precision, so steep edges retain the CPU sample rule.
    void row(int x,int y,int end,bool projected,double dx,double dy,double step,double anchor,
             const double* left,const double* right) override {
        const auto n=unsigned(end-x),addr=unsigned(packet.size());
        // At most 65535 groups of 32 lanes and two result words per
        // lane. A 22-bit offset leaves ten bits for the span length - 1.
        rows.push_back({x,y,n,resultWords,projected,0,std::uint16_t(n),addr+4,anchor,dy});
        if(projected)packet[commandBase+35]=fp(step);
        packet.insert(packet.end(),{commandBase|(unsigned(projected)<<31),
                                    ((n-1)<<22)|resultWords,fp(dx),fp(dy)});
        if(left){
            auto edge=[&](double u){
                const double v=((projected?surface->screenX(u):u)-x)*8;
                auto sample=unsigned(std::clamp(std::ceil(v),0.0,65535.0));
                if(projected){
                    // An edge exactly on a projected sample can round in
                    // opposite directions under the inverse transform.
                    if(sample&&surface->sourceX(x+(sample-1)*0.125)>=u)--sample;
                    else if(sample<65535&&surface->sourceX(x+sample*0.125)<u)++sample;
                }
                return sample;
            };
            unsigned lo=0,hi=n*8;
            for(unsigned i=0;i<4;++i){
                const auto l=edge(left[i]),h=edge(right[i]);
                packet.push_back(l|(h<<16));
                lo=std::max(lo,l);hi=std::min(hi,h);
            }
            // Only pixels outside this interval need a coverage count.
            rows.back().firstFull=std::uint16_t((lo+7)/8);
            rows.back().afterFull=std::uint16_t(hi/8);
        }
        // Each dispatch entry is a packet address and a 32-pixel block index.
        for(unsigned i=0;i<n;i+=32)blocks.push_back(addr|((i/32)<<24));
        fragments+=n;
        resultWords+=n*(draws.back().usesDepth()?2:1);
    }
    static bool supported(const Pipeline& r,const Tile& t){
        return t.format==0||(t.format==3&&t.size<=2)||
               (t.size<=1&&(t.format==2||t.format==4||((r.modes>>47)&1)));
    }
    static void encodeTile(U32* dst,const Tile& t){
        const unsigned bits=std::min(16u,4u<<t.size);
        const unsigned width=unsigned(std::max(0,int(t.sh/4)-int(t.sl/4)))+1;
        dst[0]=(t.tmem<<22)|(t.palette<<8)|(t.format<<2)|t.size;
        dst[1]=t.line?t.line*64:((width*bits+63)&~63u);
        dst[2]=t.sl|(t.sh<<16);dst[3]=t.tl|(t.th<<16);
        dst[4]=t.shiftS|(t.maskS<<4)|(t.cmS<<8);dst[5]=t.shiftT|(t.maskT<<4)|(t.cmT<<8);
    }
    unsigned snapshotTexture(const Pipeline& r){
        if(snapshot&&snapshotSerial==r.textureLoads)return snapshot;
        // A texture load often modifies TMEM but leaves the palette alone.
        // Reuse a palette only after an exact match within this packet.
        const auto previous=snapshot?packet[snapshot+1024]:0u;
        const bool unchanged=previous&&std::equal(r.tlut.begin(),r.tlut.end(),packet.begin()+previous);
        snapshotSerial=r.textureLoads;snapshot=unsigned(packet.size());
        packet.resize(snapshot+(unchanged?1025:1281));
        for(unsigned i=0;i<1024;++i){
            const auto* src=&r.tmem[4*i];
            packet[snapshot+i]=(U32(src[0])<<24)|(U32(src[1])<<16)|(U32(src[2])<<8)|src[3];
        }
        packet[snapshot+1024]=unchanged?previous:snapshot+1025;
        if(!unchanged)std::copy(r.tlut.begin(),r.tlut.end(),packet.begin()+snapshot+1025);
        return snapshot;
    }
    void encode(const Pipeline& r,const Draw& d,unsigned inputs){
        commandBase=unsigned(packet.size());packet.resize(commandBase+48);
        U32* p=packet.data()+commandBase;
        const auto op=d.op;
        const bool rect=op>=0x24;
        const auto filter=r.filter;
        const unsigned mode=r.cycle()==2||filter==Pipeline::Filter::Point||
            (filter==Pipeline::Filter::Guest&&!(d.modes&(U64(1)<<45)))?0:filter==Pipeline::Filter::Bilinear?2:1;
        p[0]=inputs|(rect?1024u:(op&4)|((op&1)<<3))|unsigned((d.modes>>51)&1)*16u|
             (d.combineSet?32u:0u)|(mode<<6)|(r.cycle()<<8)|unsigned((d.modes>>47)&1)*4096u|
             unsigned((d.modes>>46)&1)*8192u;
        p[1]=d.prim;p[2]=d.env;p[3]=U32(d.combine>>32);p[4]=U32(d.combine);
        p[5]=d.lod;p[6]=d.depth;p[7]=d.tmem;
        if(!d.usesDepth())p[0]|=16384u;
        if(rect){
            const auto st=d.command[1];
            p[20]=fp(sign(unsigned(st>>48),16)/32.0);p[21]=fp(sign(unsigned(st>>32),16)/32.0);
            p[op==0x25?28:24]=fp(sign(unsigned(st>>16),16)/(r.cycle()==2?4096.0:1024.0));
            p[op==0x25?25:29]=fp(sign(unsigned(st),16)/1024.0);
        }else{
            const auto* src=d.command.data()+4;
            const auto plane=[&](U32* dst){
                for(unsigned k=0;k<4;++k){
                    const auto c=[&](unsigned i){return fp(fixed((U32(src[i]>>(48-16*k))<<16)|
                                                        (U32(src[i+2]>>(48-16*k))&65535)));};
                    dst[k]=c(0);dst[k+4]=c(1);dst[k+8]=c(4);
                }
                src+=8;
            };
            if(op&4)plane(p+8);
            if(op&2)plane(p+20);
            if(op&1){
                const double z0=fixed(U32(src[0]>>32));
                if(!U32(src[0])&&!U32(src[1]>>32)){
                    // A flat depth plane needs no per-pixel interpolation
                    // or precision correction on the GPU.
                    p[0]&=~8u;p[6]=U32(std::clamp(z0*8.0,0.0,262143.0));
                }else{
                    p[32]=fp(z0);p[33]=fp(fixed(U32(src[0])));p[34]=fp(fixed(U32(src[1]>>32)));
                }
            }
        }
        for(unsigned i=0;i<2;++i)if(inputs&(1u<<i))encodeTile(p+36+i*6,d.tiles[i]);
    }
    void restoreTexture(Pipeline& r,unsigned offset){
        for(unsigned i=0;i<4096;++i)r.tmem[i]=Byte(packet[offset+i/4]>>(24-8*(i&3)));
        std::copy_n(packet.begin()+packet[offset+1024],256,r.tlut.begin());
    }
    void replay(Pipeline& r,Memory& ram){
        const Draw saved(r,0,0,0,0);const auto tiles=r.tiles;const auto mem=r.tmem;const auto lut=r.tlut;
        unsigned previous=0;
        auto tri=r.triangles,rect=r.rectangles;
        for(const auto& d:draws){
            d.restore(r);
            if(d.tmem&&d.tmem!=previous){
                previous=d.tmem;
                restoreTexture(r,previous);
            }
            r.execute(ram,d.op,d.command.data());
        }
        saved.restore(r);r.tiles=tiles;r.tmem=mem;r.tlut=lut;
        r.triangles=tri;r.rectangles=rect;replayed+=draws.size();
    }
    // Re-evaluate only values that could straddle an integer truncation in
    // highp. Resolve texture data from the matching load, never the last draw.
    static Color preciseColor(const Pipeline& r,const Draw& d,double dx,double dy){
        const auto* p=d.command.data();
        Color shade=rgba(d.prim);
        double s=0,t=0;
        if(d.op>=0x24){
            if(d.op==0x25)std::swap(dx,dy);
            s=sign(unsigned(p[1]>>48),16)/32.0+dx*sign(unsigned(p[1]>>16),16)/(r.cycle()==2?4096.0:1024.0);
            t=sign(unsigned(p[1]>>32),16)/32.0+dy*sign(unsigned(p[1]),16)/1024.0;
        }else{
            p+=4;
            if(d.op&4){
                const auto v=Pipeline::vectorCoeff(p,dx,dy);
                for(unsigned k=0;k<4;++k)shade[k]=clamp8(v[k]);
                p+=8;
            }
            if(d.op&2){
                const auto v=Pipeline::vectorCoeff(p,dx,dy);
                if((d.modes&(U64(1)<<51))&&std::abs(v[2])>0.00001){s=v[0]/v[2]*1024;t=v[1]/v[2]*1024;}
                else{s=v[0]/32;t=v[1]/32;}
            }
        }
        return r.fragment(shade,r.textureInputs(d.op!=0x36&&(d.op>=0x24||(d.op&2))),d.tile,s,t);
    }
    // Reuse the exact integer edges submitted to GLES. No second texture
    // lookup or color interpolation for a partially covered no-Z pixel.
    unsigned coverage(const Row& line,unsigned i)const{
        if(i>=line.firstFull&&i<line.afterFull)return 8;
        unsigned count=0;
        for(unsigned k=0;k<4;++k){
            const unsigned edge=packet[line.edges+k],l=edge&65535,h=edge>>16;
            const auto pos=i*8+1+(k&1)*2;
            count+=(pos>=l&&pos<h)+(pos+4>=l&&pos+4<h);
        }
        return count;
    }
    template<class Target>
    void linkResidentDraw(Target& probe,Pipeline& r,bool shadow=false){
        if(packet.empty()||packet[0]>=packet.size())return;
        auto linkedPacket=packet;
        linkedPacket.resize(packet[0]);
        std::vector<U32> exactByRow(linkedPacket.size());
        std::vector<ResidentTarget::ShadedSpan> spans;
        struct LinkedRow {U32 offset;unsigned row;const Draw* draw;};
        std::vector<LinkedRow> links;
        unsigned words=0;
        bool needColorTies=false;
        for(const auto& d:draws){
            Pipeline::Plane plane;
            if(d.op<16&&(d.op&4))plane.decode(d.command.data()+4);
            for(unsigned j=d.start;j<d.end;++j){
                const auto& line=rows[j];
                const auto addr=line.edges-4;
                if(words+2u*line.count>(1u<<22))return;
                linkedPacket[addr+1]=(linkedPacket[addr+1]&0xffc00000u)|words;
                if(!line.projected&&d.op<16&&(d.op&4)){
                    const double dx=line.x+0.5-line.anchor;
                    std::array<U32,16> coefficients{};
                    bool exact=true;
                    for(unsigned k=0;k<4;++k){
                        const double a=plane.origin[k],b=plane.ddx[k],c=plane.dde[k];
                        const double bound=std::ldexp(std::abs(a)+std::abs(b)*(std::abs(dx)+line.count)+
                                                      std::abs(c*line.dy),34);
                        const double start=std::ldexp(a+b*dx+c*line.dy,34),step=std::ldexp(b,34);
                        if(!(bound<0x1p52)||start!=std::trunc(start)||step!=std::trunc(step)){
                            exact=false;break;
                        }
                        const U64 x=U64(std::int64_t(start)),y=U64(std::int64_t(step));
                        coefficients[4*k]=U32(x);coefficients[4*k+1]=U32(x>>32);
                        coefficients[4*k+2]=U32(y);coefficients[4*k+3]=U32(y>>32);
                    }
                    if(exact){
                        exactByRow[addr]=unsigned(linkedPacket.size());
                        linkedPacket.insert(linkedPacket.end(),coefficients.begin(),coefficients.end());
                    }
                }
                const auto flags=linkedPacket[linkedPacket[addr]&0x7fffffffu];
                // All shaded rows matter, including those clipped by the
                // native target but consumed later by the expanded plane.
                needColorTies=needColorTies||(flags&3u)||((flags&4u)&&!exactByRow[addr]);
                const unsigned rowOffset=words;
                links.push_back({rowOffset,j,&d});
                words+=2u*line.count;
                const auto& expanded=r.expanded;
                int left=0,right=0,xoff=0,yoff=0;
                if(shadow){
                    if(line.projected!=expanded.projected)continue;
                    if(!line.projected){
                        if(d.field&2&&unsigned(line.y&1)!=(d.field&1))continue;
                        xoff=expanded.offsetX;yoff=expanded.offsetY;
                    }
                    if(line.y+yoff<0||line.y+yoff>=int(expanded.height))continue;
                    left=std::max(-xoff,line.x);
                    right=std::min(int(expanded.width)-xoff,line.x+int(line.count));
                }else{
                    if(line.projected||line.y<d.scissor.top||line.y>=d.scissor.bottom||
                       line.y<0||line.y>=240||(d.field&2&&unsigned(line.y&1)!=(d.field&1)))continue;
                    left=std::max({0,line.x,d.scissor.left});
                    right=std::min({int(r.color.width),line.x+int(line.count),d.scissor.right});
                }
                if(right<=left)continue;
                const unsigned cycle=unsigned(d.modes>>52)&3u;
                ResidentTarget::ShadedSpan span{unsigned(line.y+yoff),unsigned(left+xoff),unsigned(right+xoff),
                    rowOffset+2u*unsigned(left-line.x),U32(d.modes),
                    cycle|(d.usesDepth()&&(shadow||r.zSet)?4u:0u)|((d.blend&255u)<<8)};
                if((span.inputs&4u)&&d.op<16&&(d.op&1)&&!line.projected){
                    const auto* z=d.command.data()+commandWords(d.op)-2;
                    const double dx=left+0.5-line.anchor;
                    const double a=fixed(U32(z[0]>>32)),b=fixed(U32(z[0])),c=fixed(U32(z[1]>>32));
                    // Native triangle centers and slopes are dyadic. If all
                    // terms fit the exact Double integer range after scaling,
                    // GPU signed Q31 evaluation matches reference rounding.
                    const double bound=std::ldexp(std::abs(a)+std::abs(b)*(std::abs(dx)+right-left)+
                                                std::abs(c*line.dy),34);
                    const double base=std::ldexp(a+b*dx+c*line.dy,34),step=std::ldexp(b,34);
                    if(bound<0x1p52&&base==std::trunc(base)&&step==std::trunc(step)){
                        span.inputs|=8u;span.depthOrigin=std::int64_t(base);span.depthStep=std::int64_t(step);
                    }
                }
                spans.push_back(span);
            }
        }
        linkedPacket[0]=unsigned(linkedPacket.size());
        for(auto block:blocks){
            linkedPacket.push_back(block);
            linkedPacket.push_back(exactByRow[block&0xffffffu]);
        }
        probe.tryLink(linkedPacket,unsigned(blocks.size()),words,spans,needColorTies,[&](std::vector<U32>& ties){
            std::vector<std::pair<U32,U32>> patches;
            if(ties.empty())return patches;
            std::sort(ties.begin(),ties.end());
            const Draw saved(r,0,0,0,0);const auto tiles=r.tiles;
            const auto mem=r.tmem;const auto lut=r.tlut;
            auto row=links.begin();const Draw* current=nullptr;unsigned snapshotOffset=0;
            for(auto slot:ties){
                if((slot&1u)||slot>=words||row==links.end())throw std::runtime_error("GPU correction slot outside shaded list");
                while(row+1!=links.end()&&(row+1)->offset<=slot)++row;
                const auto& line=rows[row->row];
                if(line.projected&&!shadow)continue;
                const auto& d=*row->draw;
                if(current!=&d){
                    d.restore(r);current=&d;
                    if(d.tmem&&d.tmem!=snapshotOffset){restoreTexture(r,d.tmem);snapshotOffset=d.tmem;}
                }
                const int x=line.x+int((slot-row->offset)/2);
                const auto sx=line.projected?surface->sourceX(x+0.5):x+0.5;
                const double dx=sx-(d.op>=0x24?0.5:0)-line.anchor;
                patches.emplace_back(slot,encode32(preciseColor(r,d,dx,line.dy)));
            }
            saved.restore(r);r.tiles=tiles;r.tmem=mem;r.tlut=lut;
            return patches;
        });
    }
    void resolve(Pipeline& r,Memory& ram){
        const Draw saved(r,0,0,0,0);const auto tiles=r.tiles;
        const auto mem=r.tmem;const auto lut=r.tlut;
        unsigned restored=0;
#ifdef FRESH64_RESIDENT_PROBE
        std::unique_ptr<ResidentReplayProbe> probe;
        std::unique_ptr<ExpandedReplayProbe> shadowProbe;
        if(pendingResidentProbes&&fragments>=1024&&r.color.format==0&&r.color.width==320&&
           (r.color.size==2||r.color.size==3)){
            constexpr unsigned pixels=320u*240u;
            const unsigned cl=r.color.base,cr=cl+pixels*(r.color.size==2?2:4);
            const unsigned zl=r.zBase,zr=zl+2*pixels;
            if(cr<=ram.size()&&(!r.zSet||(zr<=ram.size()&&(cr<=zl||zr<=cl)))&&
               std::all_of(rows.begin(),rows.end(),[](const auto& row){return row.projected||row.y<240;}))
                device.withCurrent([&]{probe=std::make_unique<ResidentReplayProbe>(r,ram,240);});
            if(probe){
                linkResidentDraw(*probe,r);
                if(r.expandedActive&&r.expanded.matches(r.color)&&!r.expanded.projected){
                    r.expanded.ensureWorking();
                    device.withCurrent([&]{shadowProbe=std::make_unique<ExpandedReplayProbe>(r.expanded);});
                    linkResidentDraw(*shadowProbe,r,true);
                }
            }
        }
#endif
        for(const auto& d:draws){
            d.restore(r);
            const bool zTest=d.usesDepth();
            if(d.op<16)++triangles;else ++rectangles;
            for(unsigned j=d.start;j<d.end;++j){
                const auto& line=rows[j];
                const auto* src=output.data()+line.start;
                for(unsigned i=0;i<line.count;++i,src+=zTest?2:1){
                    // Zero coverage and precision corrections use a reserved
                    // prefix. Real colors with that prefix take the same
                    // precision path, so every possible RGBA remains valid.
                    const U32 aux=zTest?src[1]:(src[0]>>4)==0x0d17eba?
                        ((src[0]&15)<<24)|0x100000u:coverage(line,i)<<24;
                    const unsigned cv=aux>>24;
                    if(!cv)continue;
                    auto c=rgba(src[0]);auto depth=aux&0xfffff;
                    if(aux&0x300000){
                        double x=line.x+int(i)+0.5;
                        if(line.projected)x=surface->sourceX(x);
                        const auto dx=x-(d.op>=0x24?0.5:0)-line.anchor;
                        if(aux&0x100000){
                            if(d.tmem&&d.tmem!=restored){restored=d.tmem;restoreTexture(r,restored);}
                            c=preciseColor(r,d,dx,line.dy);++ties;
                        }
                        if(aux&0x200000){
                            const U64* z=d.command.data()+commandWords(d.op)-2;
                            const double value=fixed(U32(z[0]>>32))+fixed(U32(z[0]))*dx+fixed(U32(z[1]>>32))*line.dy;
                            depth=U32(std::clamp(value*8.0,0.0,262143.0));++zTies;
                        }
                    }
                    if(line.projected)r.projectedPixel(line.x+int(i),line.y,c,zTest,depth,false,cv);
                    else {
#ifdef FRESH64_RESIDENT_PROBE
                        if(probe)probe->add(r,line.x+int(i),line.y,c,zTest,depth,cv);
#endif
                        r.pixel(ram,line.x+int(i),line.y,c,zTest,depth,false,cv);
                    }
                }
            }
        }
        saved.restore(r);r.tiles=tiles;if(restored){r.tmem=mem;r.tlut=lut;}
#ifdef FRESH64_RESIDENT_PROBE
        if(probe){probe->verify(r,ram);--pendingResidentProbes;++verifiedResidentBatches;}
        if(shadowProbe)shadowProbe->verify(r.expanded);
#endif
    }
    // Keep a batch across redundant attachment reassertions and ordinary
    // scissor changes. Each draw captures its own clip; the terminal edge-mask
    // transition still needs completed pixels before Pipeline::execute.
    static bool changesTarget(const Pipeline& r,unsigned op,U64 cmd){
        const U32 a=U32(cmd>>32),b=U32(cmd);
        if(op==0x3e)return !r.zSet||r.zBase!=(b&0xffffffu);
        if(op==0x3f)return r.color.base!=(b&0xffffffu)||r.color.width!=(a&1023u)+1||
            r.color.size!=((a>>19)&3u)||r.color.format!=((a>>21)&7u);
        if(op==0x2d)return r.scissor.left==0&&r.scissor.right==320&&r.scissor.top>0&&
            r.scissor.top<=16&&r.scissor.bottom==240-r.scissor.top&&!(a&0xffffffu)&&
            b==((320u*4<<12)|240u*4);
        return false;
    }
    static std::pair<U32,unsigned> textureRange(const Image& t,unsigned op,U64 cmd){
        const U32 a=U32(cmd>>32),b=U32(cmd);
        const unsigned sl=(a>>12)&4095,tl=a&4095,sh=(b>>12)&4095,th=b&4095;
        // Match Pipeline::loadTexture, including fractional origins and
        // lengths. The old maximum LOADBLOCK/LOADTLUT envelopes pulled
        // unrelated resident framebuffer bytes into CPU ownership.
        if(sh<sl||(op==0x34&&th<tl))return {0,0};
        const unsigned first=op==0x33?tl*t.width+sl:(tl/4)*t.width+sl/4;
        const unsigned len=op==0x33?sh-sl+1:op==0x30?std::min(256u,(sh-sl)/4+1):
            ((th-tl)/4)*t.width+(sh-sl)/4+1;
        const U64 n=4u<<t.size,lo=U64(first)*n/8,hi=(U64(first+len)*n+7)/8;
        return {U32(t.base+lo),unsigned(hi-lo)};
    }
    bool textureHazard(const Image& t,unsigned op,U64 cmd)const{
        const auto [at,bytes]=textureRange(t,op,cmd);
        return bytes&&touches(at,bytes);
    }
public:
#ifdef FRESH64_RESIDENT_PROBE
    void probeResident(unsigned count){pendingResidentProbes=count;}
    unsigned residentProbeCount()const{return verifiedResidentBatches;}
#endif
    bool start(const char* requested=nullptr){
        const char* env=requested?requested:std::getenv("MICHAEL64_RENDERER");
        const std::string mode=env?env:"auto";
        if(mode=="software")return false;
        if(mode!="gles"&&mode!="auto"&&mode!="hardware")
            throw std::runtime_error("MICHAEL64_RENDERER must be auto, hardware, gles or software");
        // Hardware submits even small supported batches, without ever
        // opting into a CPU OpenGL implementation like the host tests do.
        forced=mode=="gles"||mode=="hardware";
        softwareAllowed=mode=="gles";
        const auto* cart=std::getenv("MICHAEL64_CART_RESIDENT");
        cartridgeEnabled=cart&&std::strcmp(cart,"1")==0;
        if(const auto* persistent=std::getenv("MICHAEL64_CART_PERSISTENT"))
            cartridgePersistent=std::strcmp(persistent,"0")!=0;
        if(const auto* defer=std::getenv("MICHAEL64_CART_DEFERRED"))
            cartridgeDeferred=cartridgePersistent&&std::strcmp(defer,"1")==0;
        if(const auto* native=std::getenv("MICHAEL64_CART_NATIVE")){
            nativeAdaptive=std::strcmp(native,"auto")==0;
            cartridgeNative=cartridgeEnabled&&cartridgeDeferred&&(nativeAdaptive||std::strcmp(native,"1")==0);
        }
        if(const auto* min=std::getenv("MICHAEL64_CART_MIN_FRAGMENTS")){
            char* end=nullptr;const auto n=std::strtoul(min,&end,10);
            if(end!=min&&!*end&&n>=64&&n<=2000000)cartridgeMinFragments=unsigned(n);
        }
        try{device.start(rdpComputeShader,mode=="gles");enabled=true;failure.clear();}
        catch(const std::exception& e){
            failure=e.what();
            std::cerr<<"RDP falling back to software: "<<e.what()<<'\n';
        }
        return enabled;
    }
    void beginDdIntro(){
        const auto* profile=std::getenv("MICHAEL64_DD_THREADED");
        if(introProfile||!enabled)return;
        introSavedCart=cartridgeEnabled;introSavedNative=cartridgeNative;
        introProfile=true;
        // Keep the GPU-resident default until an actual handheld timing
        // comparison justifies switching. A/B test the threaded path
        // without changing cartridge policy after the Start handoff.
        introThreaded=profile&&std::strcmp(profile,"1")==0;
        if(introThreaded){cartridgeEnabled=false;cartridgeNative=false;enableWorker();}
    }
    void endDdIntro(){
        if(!introProfile)return;
        if(pending())throw std::runtime_error("64DD renderer transition before retiring work");
        // An adaptive feedback retreat during the IPL must not disable
        // native ownership for the next title. A genuine shader failure
        // still disables the cartridge path rather than retrying it.
        if(introThreaded)cartridgeEnabled=introSavedCart;
        cartridgeNative=cartridgeEnabled&&introSavedNative;
        introProfile=false;introThreaded=false;
        nativeWindowBatches=cartridgeBatches;
        nativeWindowBytes=cartridgeResolve?cartridgeResolve->metrics.nativeGuestBytes:0;
        nativeWindowMaps=cartridgeResolve?cartridgeResolve->metrics.nativeGuestReads:0;
    }
    bool ddIntroProfile()const{return introProfile;}
    bool enableNativeOwner(bool softwareOk){
        if(!enabled||nativeOwner)return false;
        try{
            auto owner=std::make_unique<NativeOwner>();
            owner->start(softwareOk);nativeOwner=std::move(owner);return true;
        }catch(const std::exception& e){
            std::cerr<<"Native resident renderer not available: "<<e.what()<<'\n';return false;
        }
    }
    bool enableCartridgeDisplay(){
        if(!enabled||!cartridgeEnabled||!cartridgeDeferred||cartridgeResolve)return false;
        const auto* direct=std::getenv("MICHAEL64_CART_DIRECT");
        if(!direct||std::strcmp(direct,"1")!=0)return false;
        try{
            auto owner=std::make_shared<CartridgeResolve>(true);
            owner->startDisplay(softwareAllowed);cartridgeResolve=std::move(owner);return true;
        }catch(const std::exception& e){
            std::cerr<<"Shared cartridge display not available: "<<e.what()<<'\n';return false;
        }
    }
    bool presentCartridge(ExpandedSurface& e){
        if(!e.readyDisplay)return false;
        try{e.readyDisplay();return true;}
        catch(const std::exception& error){
            std::cerr<<"Direct cartridge presentation failed: "<<error.what()<<'\n';
            e.readyDisplay={};return false;
        }
    }
    void blitCartridge(){cartridgeResolve->blit();}
#ifdef FRESH64_RESIDENT_PROBE
    std::vector<Byte> verifyCartridgeOutput(){return cartridgeResolve->verifyOutput();}
#endif
    bool hasNativeOwner()const{return nativeOwner!=nullptr||(cartridgeNative&&cartridgeResolve&&cartridgeResolve->ownsNative());}
    void finishCartridge(Pipeline& r,Memory& ram){
        if(cartridgeNative&&cartridgeResolve){
            cartridgeResolve->finishNative(r,ram);
            nativeWindowBatches=cartridgeBatches;
            nativeWindowBytes=cartridgeResolve->metrics.nativeGuestBytes;
            nativeWindowMaps=cartridgeResolve->metrics.nativeGuestReads;
        }
    }
    void checkNativePressure(Pipeline& r,Memory& ram){
        if(!nativeAdaptive||!cartridgeNative||!cartridgeResolve)return;
        const auto n=cartridgeBatches-nativeWindowBatches;
        const auto& m=cartridgeResolve->metrics;
        const auto maps=m.nativeGuestReads-nativeWindowMaps,bytes=m.nativeGuestBytes-nativeWindowBytes;
        // A feedback burst can occur between two draws. Waiting for 64
        // accepted lists alone allowed thousands of synchronous maps.
        // A hard burst cap is checked at real memory dependencies too.
        const bool burst=maps>=512&&maps>std::max<U64>(n,1)*16;
        if(n<64&&!burst)return;
        const bool feedbackHeavy=burst||bytes>n*256u*1024u||maps>n*128u;
        nativeWindowBatches=cartridgeBatches;nativeWindowBytes=m.nativeGuestBytes;nativeWindowMaps=m.nativeGuestReads;
        if(!feedbackHeavy)return;
        // A frequently sampled framebuffer is cheaper to synchronize
        // eagerly by compact tiles. Never leave a GPU-authoritative word
        // behind when returning to the threaded reference-coherent path.
        cartridgeResolve->finishNative(r,ram);cartridgeNative=false;++nativeAdaptiveRetreats;
        std::cerr<<"Cartridge native ownership: feedback-heavy workload, returning to compact tiles\n";
        enableWorker();
    }
    // Software RDP blending/depth and arbitrary raw fills must observe all
    // intersecting GPU words before overwriting them. Exact uniform fills
    // replace native coverage and can invalidate without mapping.
    void softwareDraw(Pipeline& r,Memory& ram,unsigned op,const U64* cmd){
        r.nativeClearRows={};
        if(!cartridgeNative||!cartridgeResolve||!cartridgeResolve->ownsNative())return;
        const auto a=U32(*cmd>>32),b=U32(*cmd);
        // Exact full-width raw rows always replace native words and
        // hidden bits; skip old-data downloads even for clipped edge fills.
        const int y0=std::max(r.scissor.top,int((b&4095u)+3)/4);
        const int y1=std::min(r.scissor.bottom,int((a&4095u)+3)/4+1);
        const bool clear=op==0x36&&r.cycle()==3&&r.color.size==2&&r.color.format==0&&r.color.width==320&&
            !r.scissorField&&!(r.modes&0x34)&&(r.fill>>16)==(r.fill&65535)&&
            r.scissor.left==0&&r.scissor.right>=320&&!(b>>12&4095u)&&
            ((a>>12)&4095u)==319u*4&&y0>=0&&y1>y0;
        if(clear){
            cartridgeResolve->accessNative(r,ram,r.color.base+unsigned(y0)*640,unsigned(y1-y0)*640,true,true);
            r.nativeClearRows=[weak=std::weak_ptr<CartridgeResolve>(cartridgeResolve)](U32 base,unsigned first,unsigned count,U32 value){
                auto gpu=weak.lock();return gpu&&gpu->clearNativeRows(base,first,count,value);
            };
            return;
        }
        const auto count=unsigned(std::max(0,r.scissor.bottom))*r.color.width;
        if(r.color.size>=1&&r.color.size<=3)syncSoftwareRange(r,ram,r.color.base,count<<(r.color.size-1));
        if(r.zSet&&((op<16&&(op&1))||(r.modes&4))&&(r.modes&0x30)){
            cartridgeResolve->accessNative(r,ram,r.zBase,count*2);
            if(r.modes&32)cartridgeResolve->accessNative(r,ram,r.zBase,count*2,true);
        }
    }
    void syncPendingSoftware(Pipeline& r,Memory& ram){
        if(!cartridgeNative||!cartridgeResolve)return;
        syncSoftwareRange(r,ram,color.begin,color.end-color.begin);
        if(z.end>z.begin&&std::any_of(draws.begin(),draws.end(),[](const Draw& d){return d.usesDepth();})){
            cartridgeResolve->accessNative(r,ram,z.begin,z.end-z.begin);
            if(std::any_of(draws.begin(),draws.end(),[](const Draw& d){return d.usesDepth()&&(d.modes&32);}))
                cartridgeResolve->accessNative(r,ram,z.begin,z.end-z.begin,true);
        }
    }
    void syncSoftwareRange(Pipeline& r,Memory& ram,U32 at,unsigned bytes){
        if(!cartridgeNative||!cartridgeResolve||!bytes)return;
        cartridgeResolve->accessNative(r,ram,at,bytes);
        cartridgeResolve->accessNative(r,ram,at,bytes,true);
    }
    std::pair<U32,U32> cpuProtected()const{
        auto result=nativeOwner?nativeOwner->cpuProtected():std::pair<U32,U32>{~U32(0),0};
        if(cartridgeNative&&cartridgeResolve){
            const auto b=cartridgeResolve->nativeBounds();
            result.first=std::min(result.first,b.first);result.second=std::max(result.second,b.second);
        }
        for(const auto& range:{color,z})if(range.begin<range.end){
            result.first=std::min(result.first,range.begin);
            result.second=std::max(result.second,range.end);
        }
        return result;
    }
    bool nativeTouches(U32 at,unsigned bytes)const{return (nativeOwner&&nativeOwner->touches(at,bytes))||(cartridgeNative&&cartridgeResolve&&cartridgeResolve->nativeTouches(at,bytes));}
    void retireNative(Pipeline& r,Memory& ram){
        if(nativeOwner)nativeOwner->finish(r,ram);
    }
    void releaseNative(Pipeline& r,Memory& ram){
        if(nativeOwner){nativeOwner->finish(r,ram);nativeOwner->report();nativeOwner.reset();}
    }
    void accessNative(Pipeline& r,Memory& ram,U32 a,unsigned n,bool writing=false){
        if(cartridgeNative&&cartridgeResolve&&cartridgeResolve->nativeTouches(a,n)){
            cartridgeResolve->accessNative(r,ram,a,n,writing);
            checkNativePressure(r,ram);
        }
        if(!nativeOwner)return;
        if(writing)nativeOwner->write(r,ram,a,n);
        else nativeOwner->read(r,ram,a,n);
    }
    bool presentNative(const fresh64::vi::Geometry& v){return nativeOwner&&nativeOwner->present(v);}
    void blitNative(){if(nativeOwner)nativeOwner->blit();}
#ifdef FRESH64_RESIDENT_PROBE
    std::vector<Byte> verifyNativeOutput(){return nativeOwner->verifyOutput();}
#endif
    bool finishNativeList(Pipeline& r,Memory& ram){
        if(!nativeOwner||!enabled||queued||tailSize||!pending()||r.mask.phase||
           !nativeOwner->fits(r,ram)||std::any_of(rows.begin(),rows.end(),[](const Row& row){
               return row.projected||row.y<0||row.y>=240;
           }))return false;
        const auto packetEnd=packet.size();
        try{
            // Independent native ownership: no software resolve or fragment
            // transfer runs on a successful path.
            nativeOwner->seed(r,ram);
            packet[0]=unsigned(packetEnd);packet.insert(packet.end(),blocks.begin(),blocks.end());
            linkResidentDraw(*nativeOwner,r);
        }catch(const std::exception& e){
            std::cerr<<"Native resident list fell back: "<<e.what()<<'\n';
        }
        if(!nativeOwner->drew()){
            packet.resize(packetEnd);
            return false;
        }
        ++dispatches;pixels+=fragments;publishedBatches=dispatches;
        blocks.clear();rows.clear();draws.clear();packet.resize(1);fragments=snapshot=resultWords=0;
        color={};z={};surface=nullptr;
        return true;
    }
    ~ComputeRdp(){
        if(!worker)return;
        {
            std::lock_guard<std::mutex> lock(worker->mutex);
            worker->stop=true;
        }
        worker->changed.notify_one();
        worker->thread.join();
    }
    void enableWorker(){
        if(worker||!enabled||cartridgeNative)return;
        const auto off=[](const char* key){const auto* v=std::getenv(key);return v&&std::strcmp(v,"0")==0;};
        reuse=!off("MICHAEL64_REUSE");
        if(off("MICHAEL64_THREADED"))return;
        try{
            worker=std::make_unique<Worker>();
            worker->thread=std::thread([this]{
                auto& w=*worker;
                std::unique_lock<std::mutex> lock(w.mutex);
                for(;;){
                    w.changed.wait(lock,[&]{return w.requested||w.stop;});
                    if(w.stop)return;
                    w.requested=false;
                    lock.unlock();
                    try{
                        render(w.pipeline,w.scratch);
                        applyTail(w.pipeline,w.scratch);
                        if(w.pipeline.mask.phase)w.pipeline.trackEdges(0x29,0,0);
                        w.pipeline.expanded.seal(w.serial);
                    }catch(...){w.error=std::current_exception();}
                    lock.lock();
                    w.done=true;
                    w.changed.notify_one();
                }
            });
        }catch(const std::exception& e){
            worker.reset();
            std::cerr<<"Using synchronous RDP: "<<e.what()<<'\n';
        }
    }
    bool inFlight()const{return queued;}
    // The VI may be scanning a different completed buffer while we are
    // rendering the next one. Support the same one-line alias as the latch.
    bool needsFrame(U32 origin)const{
        return cartridgeDeferred||!queued||(hasFrame&&(origin==frameBase||origin==frameAlias));
    }
    U64 cartridgeGpuBatches()const{return cartridgeBatches;}
    CartridgeResolve::Metrics cartridgeMetrics()const{return cartridgeResolve?cartridgeResolve->metrics:CartridgeResolve::Metrics{};}
    bool active()const{return queued||enabled;}
    const std::string& driver()const{return device.name();}
    const std::string& reason()const{static const std::string empty;return queued?empty:failure;}
    const char* label(U64 previous)const{
        if(!active()||batches()==previous)return "CPU";
        return device.onBoardGpu()?"GPU":"GL";
    }
    bool pending()const{return !draws.empty();}
    bool touches(unsigned a,unsigned bytes)const{return color.touches(a,bytes)||z.touches(a,bytes);}
    U64 batches()const{return publishedBatches;}
    Metrics metrics()const{return published;}
    void report()const{
        if(nativeOwner)nativeOwner->report();
        if(queued){std::cerr<<"RDP completion pending\n";return;}
        std::cerr<<"RDP compute batches="<<dispatches<<" triangles="<<triangles<<" texrects="<<rectangles
                 <<" candidates="<<pixels<<" colorTies="<<ties<<" zTies="<<zTies<<" CPU replay="<<replayed<<" active="<<enabled
                 <<" uploadBytes="<<totals.upload<<" readbackBytes="<<totals.readback
                 <<" dispatchMs="<<totals.dispatchMs<<" resolveMs="<<totals.resolveMs
                 <<" reuse="<<totals.hits<<" transferAvoided="<<totals.avoided
                 <<" solidGpuRects="<<solidGpuRects<<" cartridgeGpu="<<cartridgeBatches<<" cartridgeFallbacks="<<cartridgeFallbacks
                 <<" cartridgePlaneBytes="<<(cartridgeResolve?cartridgeResolve->metrics.uploads+cartridgeResolve->metrics.downloads:0)
                 <<" cartridgeSeedBytes="<<(cartridgeResolve?cartridgeResolve->metrics.uploads:0)
                 <<" cartridgeReadBytes="<<(cartridgeResolve?cartridgeResolve->metrics.downloads:0)
                 <<" cartridgeSeedHits="<<(cartridgeResolve?cartridgeResolve->metrics.reused:0)
                 <<" cartridgePatchedTiles="<<(cartridgeResolve?cartridgeResolve->metrics.patchTiles:0)
                 <<" cartridgeDeltaTiles="<<(cartridgeResolve?cartridgeResolve->metrics.deltaTiles:0)
                 <<" cartridgeClearSeeds="<<(cartridgeResolve?cartridgeResolve->metrics.clears:0)
                 <<" cartridgeResetSeeds="<<(cartridgeResolve?cartridgeResolve->metrics.resets:0)
                 <<" cartridgeShadeHits="<<(cartridgeResolve?cartridgeResolve->metrics.shadeReuse:0)
                 <<" cartridgeDenseReads="<<(cartridgeResolve?cartridgeResolve->metrics.denseReads:0)
                 <<" cartridgeMetadataReads="<<(cartridgeResolve?cartridgeResolve->metrics.metadataReads:0)
                 <<" cartridgeWorkingReads="<<(cartridgeResolve?cartridgeResolve->metrics.workingReads:0)
                 <<" cartridgeSnapshots="<<(cartridgeResolve?cartridgeResolve->metrics.snapshots:0)
                 <<" cartridgeReadyReads="<<(cartridgeResolve?cartridgeResolve->metrics.readyReads:0)
                 <<" cartridgeNativeAdaptiveRetreats="<<nativeAdaptiveRetreats
                 <<" cartridgeNativeGuestBytes="<<(cartridgeResolve?cartridgeResolve->metrics.nativeGuestBytes:0)
                 <<" cartridgeNativeGuestReads="<<(cartridgeResolve?cartridgeResolve->metrics.nativeGuestReads:0)
                 <<" cartridgeNativeMetadata="<<(cartridgeResolve?cartridgeResolve->metrics.nativeMetadata:0)
                 <<" cartridgeNativeSeeds="<<(cartridgeResolve?cartridgeResolve->metrics.nativeSeeds:0)
                 <<" cartridgeNativeReuses="<<(cartridgeResolve?cartridgeResolve->metrics.nativeReuses:0)
                 <<" cartridgeNativeRetirements="<<(cartridgeResolve?cartridgeResolve->metrics.nativeRetirements:0)
                 <<" cartridgeNativeCpuPatches="<<(cartridgeResolve?cartridgeResolve->metrics.nativeCpuPatches:0)
                 <<" cartridgeNativeGpuRects="<<(cartridgeResolve?cartridgeResolve->metrics.nativeGpuRects:0)
                 <<" cartridgeNativeGpuFills="<<(cartridgeResolve?cartridgeResolve->metrics.nativeGpuFills:0)
                 <<" cartridgeNativeDepthCopies="<<(cartridgeResolve?cartridgeResolve->metrics.nativeDepthCopies:0)
                 <<" cartridgeNativeUniformFills="<<(cartridgeResolve?cartridgeResolve->metrics.nativeUniformFills:0)
                 <<" cartridgeGpuRowFills="<<(cartridgeResolve?cartridgeResolve->metrics.gpuRowFills:0)
                 <<" cartridgeGpuEdgeRestores="<<(cartridgeResolve?cartridgeResolve->metrics.gpuEdgeRestores:0)
                 <<" cartridgeGpuClears="<<(cartridgeResolve?cartridgeResolve->metrics.gpuClears:0)
                 <<" cartridgeCoalescedReads="<<(cartridgeResolve?cartridgeResolve->metrics.coalescedReads:0)
                 <<" cartridgeDirectFrames="<<(cartridgeResolve?cartridgeResolve->metrics.directFrames:0)
                 <<" cartridgeBackupBytes="<<(cartridgeResolve?cartridgeResolve->metrics.backupBytes:0)
                 <<" cartridgeFieldFills="<<(cartridgeResolve?cartridgeResolve->metrics.fieldFills:0)
                 <<" threaded="<<totals.background<<" waitMs="<<totals.waitMs<<" overlappedMs="<<totals.overlapMs<<'\n';
    }
    // FullSync advances the guest immediately. Defer only the host's
    // independent work. All access to these RDRAM ranges still fences it.
    bool queueFrame(Pipeline& r,Memory& ram,U64 serial){
        if(cartridgeNative||!worker||queued||!pending()||fragments<4096||r.mask.phase||
           color.end>ram.size()||z.end>ram.size()||color.end<color.begin||z.end<z.begin)return false;
        auto& w=*worker;
        if(w.scratch.size()!=ram.size()){
            try{w.scratch.resize(ram.size());}catch(const std::bad_alloc&){return false;}
        }
        // The worker only sees its own RDRAM snapshot. Retire desktop-
        // context-owned native surfaces on the guest thread before copying.
        retireNative(r,ram);
        // No Z hazard or copy for a batch whose draws cannot touch depth.
        if(std::none_of(draws.begin(),draws.end(),[](const Draw& d){return d.usesDepth();}))z={};
        hasFrame=r.expanded.width!=0;
        frameBase=r.expanded.base;
        frameAlias=frameBase+r.expanded.sourceWidth*(r.expanded.sourceSize==2?2:4);
        // The experimental compact-plane import needs complete planes,
        // including untouched rows outside the current scissor. Keep normal
        // queue hazards unchanged for all other layouts.
        if(cartridgeEnabled&&r.expandedActive&&r.expanded.width==320&&r.color.width==320&&
           (r.color.size==2||r.color.size==3)&&fragments>=cartridgeMinFragments){
            const auto end=U64(r.color.base)+320u*240u*(r.color.size==2?2:4);
            if(end<=ram.size())color.end=std::max(color.end,U32(end));
            if(r.zSet&&!std::none_of(draws.begin(),draws.end(),[](const Draw& d){return d.usesDepth();})&&
               U64(r.zBase)+320u*240u*2<=ram.size())z.end=std::max(z.end,r.zBase+320u*240u*2);
        }
        copyTargets(w.scratch,ram);
        auto& dst=w.pipeline;
        dst.color=r.color;dst.zSet=r.zSet;dst.zBase=r.zBase;dst.expandedActive=r.expandedActive;
        dst.scissor=r.scissor;dst.scissorField=r.scissorField;dst.modes=r.modes;
        dst.fill=r.fill;dst.rectangles=r.rectangles;dst.mask.phase=0;
        std::swap(dst.expanded,r.expanded);std::swap(dst.hidden,r.hidden);
        surface=&dst.expanded;
        w.serial=serial;w.error=nullptr;
        queued=true;
        {
            std::lock_guard<std::mutex> lock(w.mutex);
            w.requested=true;w.done=false;
        }
        w.changed.notify_one();
        return true;
    }
    void flush(Pipeline& r,Memory& ram){
        if(!pending())return;
        if(queued){
            auto& w=*worker;
            const auto t=Clock::now();
            std::unique_lock<std::mutex> lock(w.mutex);
            w.changed.wait(lock,[&]{return w.done;});
            lock.unlock();
            const auto wait=Millis(Clock::now()-t).count();
            totals.waitMs+=wait;
            totals.overlapMs+=std::max(0.0,totals.dispatchMs-published.dispatchMs+
                                         totals.resolveMs-published.resolveMs-wait);
            ++totals.background;
            queued=false;
            std::swap(r.expanded,w.pipeline.expanded);std::swap(r.hidden,w.pipeline.hidden);
            if(w.error)std::rethrow_exception(w.error);
            copyTargets(ram,w.scratch);
            if(tailSize){
                r.scissor=w.pipeline.scissor;r.scissorField=w.pipeline.scissorField;
                r.modes=w.pipeline.modes;r.fill=w.pipeline.fill;r.rectangles=w.pipeline.rectangles;
            }
        }else{
            retireNative(r,ram);
            render(r,ram);
            applyTail(r,ram);
        }
        tailSize=0;
        published=totals;publishedBatches=dispatches;
        blocks.clear();rows.clear();draws.clear();packet.resize(1);fragments=snapshot=resultWords=0;
        color={};z={};surface=nullptr;
    }
private:
    void copyTargets(Memory& dst,const Memory& src)const{
        for(const auto& range:{color,z})
            if(range.end>range.begin)std::memcpy(dst.data()+range.begin,src.data()+range.begin,range.end-range.begin);
    }
    bool renderCartridge(Pipeline& r,Memory& ram){
        checkNativePressure(r,ram);
        constexpr unsigned n=320*240;
        auto& e=r.expanded;
        const auto bpp=r.color.size==2?2u:4u;
        const bool usesDepth=r.zSet&&std::any_of(draws.begin(),draws.end(),[](const Draw& d){return d.usesDepth();});
        const bool depth=usesDepth||(cartridgeNative&&r.zSet&&
            (U64(r.color.base)+n*bpp<=r.zBase||U64(r.zBase)+2*n<=r.color.base)&&U64(r.zBase)+2*n<=ram.size());
        const auto fits=[&](U32 at,unsigned bytes){return U64(at)+bytes<=ram.size();};
        const bool disjoint=!depth||U64(r.color.base)+n*bpp<=r.zBase||U64(r.zBase)+2*n<=r.color.base;
        // Only use the bounded dual plane resolve on progressive layouts.
        // Interlaced fields and projected surfaces retain the legacy path.
        const bool shadowActive=r.expandedActive&&e.matches(r.color);
        if(!cartridgeEnabled||(cartridgeNative&&nativeOwner)||fragments<cartridgeMinFragments||(!shadowActive&&!cartridgeNative)||
           (shadowActive&&(e.width!=320||e.height!=240||e.projected))||
           (shadowActive&&std::any_of(draws.begin(),draws.end(),[](const Draw& d){return d.field!=0;}))||
           r.color.width!=320||(r.color.size!=2&&r.color.size!=3)||
           !fits(r.color.base,n*bpp)||(depth&&!fits(r.zBase,2*n))||!disjoint||
           std::any_of(rows.begin(),rows.end(),[](const Row& row){return row.projected||row.y<0||row.y>=240;}))
            return false;
        // Both results must be validated before any CPU state is changed.
        try{
            if(!cartridgeResolve)cartridgeResolve=std::make_shared<CartridgeResolve>(cartridgePersistent);
            auto& gpu=*cartridgeResolve;
            return gpu.transaction(r.color.size,softwareAllowed,[&]()->bool{
                std::vector<U32> initial;
                if(!cartridgeNative||(shadowActive&&!e.workingRead))initial.resize(2*n);
                if(!cartridgeNative)for(unsigned i=0;i<n;++i){
                    U32 c=0,zv=65535;
                    if(!load(ram,r.color.base+i*bpp,bpp,c)||(depth&&!load(ram,r.zBase+i*2,2,zv)))return false;
                    initial[2*i]=c;
                    initial[2*i+1]=zv|((bpp==2?r.hidden.get(r.color.base+i*bpp):0u)<<16);
                }
                if(cartridgeNative)gpu.beginNative(r,ram,r.color.size,r.color.base,depth?r.zBase:~U32(0),softwareAllowed);
                else gpu.seed(r.color.size,r.color.base,depth?r.zBase:~U32(0),initial,softwareAllowed);
                // Shade and resolve the native plane first. The correction queue
                // covers all shading rows, not just native scissor survivors.
                linkResidentDraw(gpu,r);
                if(!gpu.ready()){if(cartridgeNative)gpu.abortNative();++cartridgeFallbacks;return false;}
                const auto native=cartridgeNative?std::vector<U32>{}:gpu.changedTiles();
                if(!shadowActive){
                    gpu.commitNative();
                    for(const auto& d:draws){if(d.op<16)++triangles;else ++rectangles;}
                    ++cartridgeBatches;++dispatches;pixels+=fragments;return true;
                }
                const bool reset=e.sealed&&e.complete()&&e.presentedSerial==e.serial;
                if(!e.workingRead)for(unsigned i=0;i<n;++i){
                    initial[2*i]=encode32({e.rgb[3*i],e.rgb[3*i+1],e.rgb[3*i+2],reset?0:e.coverage[i]});
                    initial[2*i+1]=reset?0xffffffffu:e.depth[i];
                }
                if(cartridgeDeferred)gpu.beginDeferred(e,r.color.size+2,reset,initial);
                else gpu.secondPlane(r.color.size+2,e.base,initial);
                linkResidentDraw(gpu,r,true);
                if(!gpu.ready()||(cartridgeDeferred&&!gpu.commitDeferred(e,reset))){
                    if(cartridgeDeferred)gpu.abortDeferred();
                    if(cartridgeNative)gpu.abortNative();
                    ++cartridgeFallbacks;return false;
                }
                if(cartridgeNative)gpu.commitNative();
                const auto shadow=cartridgeDeferred?std::vector<U32>{}:gpu.changedTiles();
                const auto changed=gpu.shadowChanges();
                const bool entered=changed&2u;
                if(entered&&!cartridgeDeferred){
                    if(e.sealed){
                        if(reset)e.nextFrame();
                        else {e.sealed=false;e.onlyClear=true;}
                    }
                    e.fieldMask=3;
                }
                // Commit only GPU-dirty tiles. Native and shadow both have exact
                // CPU seeds, so unchanged pixels retain their prior guest state.
                for(unsigned at=0;at<native.size();at+=65){
                    const auto first=native[at]*32;
                    for(unsigned lane=0;lane<32;++lane){
                        const auto i=first+lane,c=native[at+1+2*lane],zv=native[at+2+2*lane];
                        store(ram,r.color.base+i*bpp,bpp,c);
                        if(bpp==2)r.hidden.set(r.color.base+2*i,zv>>16);
                        if(depth)store(ram,r.zBase+2*i,2,zv&65535u);
                    }
                }
                if(entered)for(unsigned at=0;at<shadow.size();at+=65){
                    const auto first=shadow[at]*32;
                    for(unsigned lane=0;lane<32;++lane){
                        const auto i=first+lane;
                        const auto c=rgba(shadow[at+1+2*lane]);
                        if(e.coverage[i]&&!c[3])--e.covered;
                        if(!e.coverage[i]&&c[3])++e.covered;
                        e.coverage[i]=Byte(c[3]);
                        for(unsigned k=0;k<3;++k)e.rgb[3*i+k]=Byte(c[k]);
                        e.depth[i]=shadow[at+2+2*lane];
                    }
                }
                if(!cartridgeDeferred&&(changed&1u)){e.dirty=true;e.onlyClear=false;}
                for(const auto& d:draws){if(d.op<16)++triangles;else ++rectangles;}
                ++cartridgeBatches;++dispatches;pixels+=fragments;
                return true;
            });
        }catch(const std::exception& error){
            if(cartridgeDeferred&&cartridgeResolve)cartridgeResolve->abortDeferred();
            if(cartridgeNative&&cartridgeResolve)cartridgeResolve->abortNative();
            ++cartridgeFallbacks;cartridgeEnabled=false;
            std::cerr<<"Cartridge resolve disabled: "<<error.what()<<'\n';
            return false;
        }
    }
    void render(Pipeline& r,Memory& ram){
        // Both callers have already synchronized any native owner on the
        // guest thread. Never touch that owner's GL surfaces on the worker.
        if(!forced&&fragments<4096&&!(cartridgeEnabled&&fragments>=cartridgeMinFragments)){syncPendingSoftware(r,ram);replay(r,ram);return;}
        packet[0]=unsigned(packet.size());packet.insert(packet.end(),blocks.begin(),blocks.end());
        const auto start=Clock::now();
        if(renderCartridge(r,ram)){
            totals.dispatchMs+=Millis(Clock::now()-start).count();return;
        }
        syncPendingSoftware(r,ram);
        const bool cacheable=reuse&&fragments>=4096&&packet.size()+resultWords<=1024*1024;
        Shaded* hit=nullptr;
        if(cacheable){
            for(auto& item:recent){
                if(item.results.size()==resultWords&&item.inputs==packet){hit=&item;break;}
            }
        }
        if(hit){
            output.swap(hit->results);++totals.hits;
            totals.avoided+=(packet.size()+resultWords)*sizeof(U32);
        }else{
            output.resize(resultWords);
            try{
                device.dispatch(packet,unsigned(blocks.size()),output);
                ++dispatches;pixels+=fragments;
            }catch(const std::exception& e){
                enabled=false;failure=e.what();
                std::cerr<<"RDP compute failed, replaying in software: "<<e.what()<<'\n';
                replay(r,ram);return;
            }
            totals.upload+=packet.size()*sizeof(U32);
            totals.readback+=output.size()*sizeof(U32);
        }
        const auto returned=Clock::now();
        resolve(r,ram);
        totals.resolveMs+=Millis(Clock::now()-returned).count();
        totals.dispatchMs+=Millis(returned-start).count();
        if(hit)output.swap(hit->results);
        else if(cacheable){
            auto& item=recent[victim++%recent.size()];
            packet.swap(item.inputs);output.swap(item.results);
        }
    }
public:
    // Submit only draws. State setters remain synchronous. Before any
    // dependency, retire earlier spans in command order (including Z/alpha).
    bool submit(Pipeline& r,Memory& ram,unsigned op,const U64* cmd){
        if(queued)flush(r,ram);
        if(tailSize){
            const bool raw=op==0x36&&((tailModes>>52)&3)==3&&!(tailModes&0x34);
            if(tailSize<tail.size()&&(op==0x27||op==0x2f||op==0x37||raw)){
                if(op==0x2f)tailModes=*cmd;
                tail[tailSize++]=*cmd;
                return true;
            }
            flush(r,ram);
        }
        if(!enabled){
            if(cartridgeNative&&cartridgeResolve&&(op==0x30||op==0x33||op==0x34)){
                const auto [at,size]=textureRange(r.texture,op,*cmd);cartridgeResolve->accessNative(r,ram,at,size);
                checkNativePressure(r,ram);
            }
            return false;
        }
        if(worker&&op==0x2d&&pending()&&fragments>=4096&&r.color.width==320&&r.color.size==2&&
           r.expandedActive&&r.expanded.matches(r.color)&&!r.expanded.projected&&
           !r.scissorField&&!r.mask.phase&&changesTarget(r,op,*cmd)){
            // Restoring the full 320x240 scissor may introduce edge fills
            // beyond the previous clip. Protect those bytes from the CPU.
            color.end=std::max(color.end,color.begin+320u*240u*2u);
            tailModes=r.modes;tail[tailSize++]=*cmd;
            return true;
        }
        const bool tri=op>=8&&op<16;
        const bool solid=op==0x36&&cartridgeEnabled&&r.cycle()!=3&&
            (!r.expandedActive||!r.expanded.matches(r.color)||
             (r.expanded.sourceWidth==r.expanded.width&&r.expanded.sourceHeight==r.expanded.height));
        if(!tri&&op!=0x24&&op!=0x25&&!solid){
            const bool tmem=op==0x30||op==0x33||op==0x34;
            if(pending()&&(op==0x29||op==0x36||changesTarget(r,op,*cmd)||
               (tmem&&textureHazard(r.texture,op,*cmd))))flush(r,ram);
            if(cartridgeNative&&cartridgeResolve&&tmem){
                const auto [at,size]=textureRange(r.texture,op,*cmd);
                cartridgeResolve->accessNative(r,ram,at,size);
                checkNativePressure(r,ram);
            }
            // Raw RGBA5551 rectangles to an already resident offscreen
            // color target need no CPU rasterization, even for odd widths
            // or alternating fill words. The GPU keeps hidden coverage.
            if(op==0x36&&cartridgeNative&&cartridgeResolve&&!r.mask.phase&&r.cycle()==3&&
               r.color.format==0&&r.color.size==2&&r.color.width==320&&!r.scissorField&&!(r.modes&0x34)&&
               !(r.expandedActive&&r.expanded.matches(r.color))){
                const auto a=U32(*cmd>>32),b=U32(*cmd);
                const int x0=std::max({0,r.scissor.left,(int((b>>12)&4095u)+3)/4});
                const int x1=std::min({320,r.scissor.right,(int((a>>12)&4095u)+3)/4+1});
                const int y0=std::max({0,r.scissor.top,(int(b&4095u)+3)/4});
                const int y1=std::min(r.scissor.bottom,(int(a&4095u)+3)/4+1);
                if(x1>x0&&y1>y0&&y1<=240&&
                   cartridgeResolve->clearNativeRect(r.color.base,unsigned(x0),unsigned(y0),unsigned(x1-x0),unsigned(y1-y0),r.fill)){
                    ++r.rectangles;++rectangles;return true;
                }
            }
            if(nativeOwner){
                if(tmem&&nativeOwner->owns()){
                    const auto [at,size]=textureRange(r.texture,op,*cmd);
                    nativeOwner->read(r,ram,at,size);
                }
                if(op==0x36){
                    // Only an exact whole native clear replaces both color
                    // words and hidden coverage without needing old pixels.
                    const U32 a=U32(*cmd>>32),b=U32(*cmd);
                    const bool clear=r.cycle()==3&&r.color.size==2&&r.color.format==0&&r.color.width==320&&
                        !r.scissorField&&!r.expandedActive&&!(r.modes&0x34)&&
                        r.scissor.left==0&&r.scissor.top==0&&r.scissor.right==320&&r.scissor.bottom==240&&
                        b==0&&(a&0xffffffu)==((319u*4<<12)|239u*4);
                    if(clear)nativeOwner->noteClear(r,ram,r.color.base,r.fill);
                    else retireNative(r,ram);
                }
            }
            return false;
        }
        r.mask.phase=0; // An intervening queued primitive cancels the paired edge fills.
        const unsigned inputs=r.textureInputs(!solid&&(!tri||(op&2)));
        const unsigned tile=unsigned(*cmd>>(tri?48:24))&7;
        if(!r.color.width||r.cycle()==3||r.color.size<1||r.color.size>3||
           (r.color.size!=1&&r.color.format!=0)||
           ((inputs&1)&&!supported(r,r.tiles[tile]))||((inputs&2)&&!supported(r,r.tiles[(tile+1)&7]))){
            flush(r,ram);return false;
        }
        const auto bound=r.drawingBounds();
        const auto w=unsigned(std::max(0,bound.right-bound.left)),h=unsigned(std::max(0,bound.bottom-bound.top));
        // One draw must fit the minimum ES dispatch limit. Leave room for
        // the second, directly projected pass of oversized progressive modes.
        const auto worst=((w+31)/32)*h+(r.projecting()?2400u:0u);
        if(w>1024||worst>65535){flush(r,ram);return false;}
        if(blocks.size()+worst>65535||packet.size()>(4u<<20)||draws.size()>=4096)flush(r,ram);
        if(!enabled)return false;
        if(!pending()){
            color={r.color.base,r.color.base};
            if(r.zSet)z={r.zBase,r.zBase};
            surface=&r.expanded;
        }
        // Registers may widen the clip without ending the batch. Preserve
        // hazards for both the old and new ranges until all draws retire.
        const unsigned size=r.color.width*unsigned(std::max(0,r.scissor.bottom));
        color.end=std::max(color.end,r.color.base+(size<<(r.color.size-1)));
        if(r.zSet)z.end=std::max(z.end,r.zBase+2*size);
        const auto first=unsigned(rows.size());
        draws.emplace_back(r,op,tile,inputs?snapshotTexture(r):0,first);
        auto& d=draws.back();std::copy_n(cmd,commandWords(op),d.command.begin());
        encode(r,d,inputs);
        if(tri)r.triangle(ram,op,cmd,this);else r.rectangle(ram,op,cmd,this);
        d.end=unsigned(rows.size());
        if(solid&&first!=d.end)++solidGpuRects;
        if(first==d.end){
            draws.pop_back();
            if(!pending()){packet.resize(1);snapshot=0;color={};z={};surface=nullptr;}
        }
        return true;
    }
};
}
