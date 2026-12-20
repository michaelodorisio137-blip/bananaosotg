#pragma once
// Experimental ordered GLES compositor. Surfaces persist across submissions;
// this path is not selected by the handheld frontend yet.
#include "gles_compute.hpp"
#include "rdp_reference.hpp"
#include "rdp_shader.hpp"
#include "vi_geometry.hpp"

namespace fresh64::rdp {
inline constexpr char residentShader[]=R"GLSL(#version 310 es
precision highp int;
precision highp float;
layout(local_size_x=32) in;
layout(std430,binding=0) readonly buffer Packet {uint p[];};
layout(std430,binding=1) buffer Surface {uvec2 pixel[];};
layout(std430,binding=2) buffer Shaded {uint shaded[];};
layout(std430,binding=3) buffer Delta {uint delta[];};
shared uint tileChanged,tileError,tileLife,tileSlot,tileCoverage,tileNonblack;
layout(binding=0,rgba8) writeonly uniform highp image2D scanout;

uvec3 expandRgb5(uint packedColor){
    uvec3 q=(uvec3(packedColor)>>uvec3(11u,6u,1u))&31u;
    return (q<<3u)|(q>>2u);
}
uvec4 decode(uint value){
    return (uvec4(value)>>uvec4(24u,16u,8u,0u))&255u;
}
uint encode(uvec4 rgba){
    return (rgba.x<<24u)|(rgba.y<<16u)|(rgba.z<<8u)|rgba.w;
}
void composite(inout uvec2 state,uvec4 c,uint z,uint cv,uint modes,uint args,uint fmt,inout uint life){
    uint cycle=args&3u,threshold=(args>>8u)&255u;
    if(cv==0u)return;
    bool blend=false;
    if(cycle==2u){
        if((modes&1u)!=0u&&c.w==0u)return;
    }else{
        uint product=((modes&0x1000u)!=0u?(c.w==255u?256u:c.w):256u)*cv;
        if((modes&0x1000u)!=0u)cv=(product+128u)>>8u;
        if(cv==0u)return;
        if((modes&0x2000u)!=0u)c.w=min(255u,product>>3u);
        if((modes&1u)!=0u&&c.w<threshold)return;
        if((modes&0x4000u)!=0u){
            uint mux=modes>>(cycle!=0u?16u:18u);
            uint first=(mux>>12u)&3u,weight=(mux>>8u)&3u,second=(mux>>4u)&3u;
            if(weight==3u&&second==1u)return;
            blend=!(weight==3u&&second==0u)&&!(first==0u&&second==0u&&(mux&3u)==0u);
        }
    }
    if(fmt>=4u){
        // Independent expanded viewport: keep full Z and a presence bit,
        // without allowing the extra pixels to write native guest RAM.
        if((args&0x10000u)!=0u)life|=2u;
        if((args&4u)!=0u){
            if((modes&16u)!=0u&&z>state.y)return;
            if((modes&32u)!=0u)state.y=z;
        }
        if(blend&&c.w<255u){
            if((state.x&1u)==0u)return;
            c.xyz=(c.xyz*c.w+decode(state.x).xyz*(255u-c.w))/255u;
        }
        if(fmt==4u){
            uvec3 q=c.xyz>>3u;c.xyz=(q<<3u)|(q>>2u);
        }
        c.w=1u;state.x=encode(c);
        if((args&0x10000u)!=0u)life|=1u;
        return;
    }
    if((args&4u)!=0u){
        uint nz=min(65535u,z>>2u),old=state.y&65535u;
        if((modes&16u)!=0u&&nz>old)return;
        if((modes&32u)!=0u)state.y=(state.y&~65535u)|nz;
    }
    if(blend&&c.w<255u){
        uvec3 bg=fmt==2u?expandRgb5(state.x):decode(state.x).xyz;
        c.xyz=(c.xyz*c.w+bg*(255u-c.w))/255u;
    }
    if(fmt==2u){
        uint coverage=min(8u,cv)-1u;
        state.x=((c.x>>3u)<<11u)|((c.y>>3u)<<6u)|((c.z>>3u)<<1u)|(coverage>>2u);
        state.y=(state.y&65535u)|((coverage&3u)<<16u);
    }else state.x=encode(c);
}
uint exactDepth(uint i,uint at){
    uint hi,lo;
    umulExtended(p[at+2u],i,hi,lo);
    hi+=p[at+3u]*i;
    uint carry;
    lo=uaddCarry(lo,p[at],carry);hi+=p[at+1u]+carry;
    // Signed Q31: a negative value clamps before truncation.
    if((hi&0x80000000u)!=0u)return 0u;
    if(hi>=131072u)return 262143u;
    return (hi<<1u)|(lo>>31u);
}
void main(){
    uint i=gl_GlobalInvocationID.x,op=p[0],w=p[1],h=p[2],fmt=p[3];
    if(op==2u||op==13u){
        uint scale=p[4];
        if(i>=w*h)return;
        uint x=i%w*scale,y=i/w*scale;
        uint raw=op==13u?delta[i]:pixel[i].x;
        uvec3 rgb=op==2u&&fmt==2u?expandRgb5(raw):decode(raw).xyz;
        vec4 color=vec4(vec3(rgb)/255.0,1.0);
        imageStore(scanout,ivec2(x,y),color);
        if(scale==2u){
            imageStore(scanout,ivec2(x+1u,y),color);
            imageStore(scanout,ivec2(x,y+1u),color);
            imageStore(scanout,ivec2(x+1u,y+1u),color);
        }
        return;
    }
    if(op==6u){
        if(i<p[4]){
            uint slot=p[5u+2u*i];
            shaded[slot]=p[6u+2u*i];shaded[slot+1u]&=~0x100000u;
        }
        return;
    }
    if(op==7u){
        // Original IPL/guest VI point field. Read one source sample
        // per doubled row pair and share it between both output stores.
        // Rotate the pairs by a pixel for oddly centered active windows;
        // the wrapping pair is necessarily entirely inside blanking.
        if(i>=153600u)return;
        uint x=i%640u,row=i/640u,copyW=p[4],copyH=p[5],left=p[6],top=p[7];
        uint y=row*2u+(top&1u);
        uvec3 rgb=uvec3(0u);
        if(x>=left&&x<left+copyW&&y>=top&&y<top+copyH*2u){
            uint srcX=((x-left+p[8])*p[12]+p[13])>>10u;
            uint srcY=(((y-top)/2u+p[9])*p[14]+p[15])>>10u;
            uint state=pixel[p[10]+srcY*w+srcX].x;
            rgb=fmt==2u?expandRgb5(state):decode(state).xyz;
        }
        vec4 color=vec4(vec3(rgb)/255.0,1.0);
        imageStore(scanout,ivec2(x,y),color);
        imageStore(scanout,ivec2(x,y==479u?0u:y+1u),color);
        return;
    }
    uint n=w*h;
    if(op==8u){
        uint lane=gl_LocalInvocationID.x,at=4u+65u*gl_WorkGroupID.x;
        uint pos=p[at]*32u+lane;
        pixel[pos]=uvec2(p[at+1u+2u*lane],p[at+2u+2u*lane]);
        return;
    }
    if(op==10u){
        if(i<n)pixel[i]=uvec2(pixel[i].x&0xffffff00u,0xffffffffu);
        return;
    }
    if(op==11u){
        if(i<n)pixel[i]=(pixel[i]&~uvec2(p[4],p[6]))|uvec2(p[5],p[7]);
        return;
    }
    if(op==19u){
        uint pos=p[4]+i;
        pixel[pos]=(pixel[pos]&~uvec2(p[6],p[8]))|uvec2(p[7],p[9]);
        return;
    }
    if(op==20u){
        uint width=p[6],height=p[7];
        if(i>=width*height)return;
        uint pos=(p[5]+i/width)*w+p[4]+i%width;
        uint value=(pos&1u)!=0u?p[8]&65535u:p[8]>>16u;
        pixel[pos]=uvec2(value,(pixel[pos].y&65535u)|((value&1u)!=0u?196608u:0u));
        return;
    }
    if(op==18u){
        if(i<n)pixel[i].y=(pixel[i].y&0xffff0000u)|(delta[i*2u+1u]&65535u);
        return;
    }
    if(op==16u||op==17u){
        // Whole 320-pixel rows: raw color/coverage or immutable RGB-only
        // edge restoration. Z remains untouched by these operations.
        uint pos=op==16u?p[4]+i:(i<p[4]?i:n-2u*p[4]+i);
        uvec2 before=pixel[pos],state=before;
        state.x=op==16u?p[6]:((delta[pos]&0xffffff00u)|(before.x&255u));
        pixel[pos]=state;
        uint lane=gl_LocalInvocationID.x;
        if(lane==0u){tileCoverage=0u;tileNonblack=0u;}
        barrier();
        uint dc=(state.x&255u)-(before.x&255u);
        uint dn=uint((state.x>>8u)!=0u)-uint((before.x>>8u)!=0u);
        if(dc!=0u)atomicAdd(tileCoverage,dc);
        if(dn!=0u)atomicAdd(tileNonblack,dn);
        barrier();
        if(lane==0u){
            if(tileCoverage!=0u)atomicAdd(pixel[n+1u].x,tileCoverage);
            if(tileNonblack!=0u)atomicAdd(pixel[n+1u].y,tileNonblack);
        }
        return;
    }
    if(op==15u){
        if(i>=p[4])return;
        uint at=5u+5u*i,pos=p[at];
        pixel[pos]=(pixel[pos]&~uvec2(p[at+1u],p[at+3u]))|uvec2(p[at+2u],p[at+4u]);
        return;
    }
    if(op==12u){if(i<n)delta[i]=pixel[i].x;return;}
    if(op==5u||op==9u||op==14u){
        uint tiles=(w+31u)>>5u,bins=tiles*h,references=5u+bins;
        uint base=references+p[4u+bins];
        uint bin=p[p[base]+gl_WorkGroupID.x];
        uint y=bin/tiles,x=(bin%tiles)*32u+gl_LocalInvocationID.x;
        if(x>=w)return; // op 9 requires a width divisible by 32.
        i=y*w+x;
        uvec2 state=pixel[i],before=state;
        uint life=0u,error=0u;
        for(uint index=p[4u+bin];index<p[5u+bin];++index){
            uint at=base+1u+8u*p[references+index],lr=p[at],left=lr&65535u,right=lr>>16u;
            if(x<left||x>=right)continue;
            uint localX=x-left,slot=p[at+1u]+2u*localX;
            uint aux=shaded[slot+1u],cv=aux>>24u,z=aux&0xfffffu,args=p[at+3u];
            if(cv==0u)continue;
            if((aux&0x100000u)!=0u){error|=1u;continue;}
            if((args&4u)!=0u&&(aux&0x200000u)!=0u){
                if((args&8u)==0u){error|=2u;continue;}
                z=exactDepth(localX,at+4u);
            }
            composite(state,decode(shaded[slot]),z,cv,p[at+2u],args,fmt,life);
        }
        pixel[i]=state;
        if(op==9u){
            // One compact record per actually changed 32-pixel tile,
            // not per candidate fragment. Reduce metadata within the group.
            uint lane=gl_LocalInvocationID.x;
            if(lane==0u){tileChanged=0u;tileError=0u;tileLife=0u;}
            barrier();
            if(any(notEqual(state,before)))atomicOr(tileChanged,1u);
            if(error!=0u)atomicOr(tileError,error);
            if(life!=0u)atomicOr(tileLife,life);
            barrier();
            if(lane==0u){
                if(tileError!=0u)atomicOr(delta[1],tileError);
                if(tileLife!=0u)atomicOr(delta[2],tileLife);
                if(tileChanged!=0u){
                    tileSlot=3u+65u*atomicAdd(delta[0],1u);
                    delta[tileSlot]=bin;
                }
            }
            barrier();
            if(tileChanged!=0u){
                delta[tileSlot+1u+lane*2u]=state.x;
                delta[tileSlot+2u+lane*2u]=state.y;
            }
        }else if(op==14u){
            uint lane=gl_LocalInvocationID.x;
            if(lane==0u){tileError=0u;tileLife=0u;tileCoverage=0u;tileNonblack=0u;}
            barrier();
            uint dc=(state.x&255u)-(before.x&255u);
            uint dn=uint((state.x>>8u)!=0u)-uint((before.x>>8u)!=0u);
            if(dc!=0u)atomicAdd(tileCoverage,dc);
            if(dn!=0u)atomicAdd(tileNonblack,dn);
            if(error!=0u)atomicOr(tileError,error);
            if(life!=0u)atomicOr(tileLife,life);
            barrier();
            if(lane==0u){
                if(tileError!=0u)atomicOr(pixel[n].x,tileError);
                if(tileLife!=0u)atomicOr(pixel[n].y,tileLife);
                if(tileCoverage!=0u)atomicAdd(pixel[n+1u].x,tileCoverage);
                if(tileNonblack!=0u)atomicAdd(pixel[n+1u].y,tileNonblack);
            }
        }else{
            if(error!=0u)atomicOr(pixel[n].x,error);
            if(life!=0u)atomicOr(pixel[n].y,life);
        }
        return;
    }
    if(i>=n){
        if(i==n&&(op==0u||op==3u))pixel[n]=uvec2(0);
        return;
    }
    if(op==0u){pixel[i]=uvec2(p[4],p[5]);return;}
    if(op==3u){pixel[i]=uvec2(p[4u+2u*i],p[5u+2u*i]);return;}
    uvec2 state=pixel[i];
    uint life=0u;
    if(op==4u){
        uint x=i%w,y=i/w,base=5u+h;
        for(uint span=p[4u+y];span<p[5u+y];++span){
            uint at=base+9u*span,lr=p[at],left=lr&65535u,right=lr>>16u;
            if(x<left||x>=right)continue;
            uint cv=0u;
            for(uint row=0u;row<4u;++row){
                uint e=p[at+5u+row],lo=e&65535u,hi=e>>16u,t=(x-left)*8u+1u+(row&1u)*2u;
                cv+=uint(t>=lo&&t<hi)+uint(t+4u>=lo&&t+4u<hi);
            }
            composite(state,decode(p[at+1u]),p[at+2u],cv,p[at+3u],p[at+4u],fmt,life);
        }
        pixel[i]=state;
        return;
    }
    for(uint j=p[4u+i];j<p[5u+i];++j){
        uint at=5u+n+5u*j;
        uvec4 c=decode(p[at]);
        uint z=p[at+1u],cv=p[at+2u],modes=p[at+3u],args=p[at+4u];
        composite(state,c,z,cv,modes,args,fmt,life);
    }
    pixel[i]=state;
}
)GLSL";

class ResidentTarget {
    ComputeDevice device;
    unsigned width=0,height=0,format=0,scale=0,count=0,outputWidth=0,outputHeight=0;
    std::vector<U32> packet,cursor,lastNativeVi;
    U64 guestRead=0;
    unsigned packets=0,presentations=0,shadedWords=0,viReused=0;
    static constexpr unsigned stateWords(unsigned pixels){return 2*(pixels+2); }
    void dispatch(unsigned pixels,bool present=false){
        // Any non-VI dispatch may replace pixels or the scanout texture.
        if(packet[0]!=7u)lastNativeVi.clear();
        device.dispatchResident(packet,(pixels+31)/32,stateWords(count),present);
        ++packets;
    }
    void header(U32 op){packet={op,width,height,format};}
public:
    struct Fragment { U32 position,color,depth,coverage,modes,inputs; };
    // Native flat-shaded spans transfer one packet per row, not per pixel.
    // Each edge packs a half-open interval in eighths relative to left.
    struct FlatSpan { unsigned y,left,right; U32 color,depth,modes,inputs;std::array<U32,4> edges; };
    // inputs bit 3 marks a checked signed Q31 depth row. Words use the
    // linked shade output's uniform two-word layout.
    struct ShadedSpan {
        unsigned y,left,right;
        U32 shadeOffset,modes,inputs;
        std::int64_t depthOrigin=0,depthStep=0;
    };
    // inputs: low two bits cycle; bit 2 says depth enabled with a Z image;
    // bits 8..15 are the alpha-compare threshold. Already shaded RGBA.
    void start(unsigned w,unsigned h,unsigned fmt,unsigned integerScale,bool softwareOk=false,bool shareCurrent=false,
               bool nativeVi=false){
        if(width||!w||!h||(integerScale!=1&&integerScale!=2)||(fmt<2||fmt>5)||(nativeVi&&fmt>=4)||
           w>640/integerScale||h>480/integerScale)throw std::runtime_error("Unsupported resident target");
        device.start(residentShader,softwareOk,shareCurrent);
        outputWidth=nativeVi?640:w*integerScale;outputHeight=nativeVi?480:h*integerScale;
        device.createResidentOutput(outputWidth,outputHeight);
        width=w;height=h;format=fmt;scale=integerScale;count=w*h;
        clear(0,fmt>=4?0xffffffffu:65535u);
    }
    void clear(U32 rawColor,U32 depth,U32 hidden=0){
        if(!count||(format<4&&depth>65535)||hidden>3||(format==2&&rawColor>65535)||(format>=4&&hidden))
            throw std::runtime_error("Invalid resident clear");
        header(0);packet.push_back(rawColor);packet.push_back(format>=4?depth:(depth|(hidden<<16)));dispatch(count+1);
    }
    // Snapshot import is only for switching from the legacy owner. Once
    // resident, subsequent batches don't re-upload color or depth.
    void importState(const std::vector<U32>& words){
        if(!count||words.size()!=2u*count)throw std::runtime_error("Invalid resident import");
        header(3);packet.insert(packet.end(),words.begin(),words.end());dispatch(count+1);
    }
    // Switch only the state representation; the immutable linked shade
    // buffer remains valid for the second plane of the same draw list.
    void importPlane(unsigned fmt,const std::vector<U32>& words){
        if(fmt<2||fmt>5)throw std::runtime_error("Invalid resident plane");
        format=fmt;
        importState(words);
    }
    std::array<U32,2> linkedStatus(){
        std::vector<U32> status(2);device.readResident(2*count,status);
        return {status[0],status[1]};
    }
    void apply(const std::vector<Fragment>& draws){
        if(!count||draws.size()>1000000)throw std::runtime_error("Invalid resident fragment list");
        if(draws.empty())return;
        header(1);packet.resize(5+count+5*draws.size());
        // Validate before any GPU command. Stable counting sort keeps depth
        // and blend order while allowing one GPU lane per destination.
        for(const auto& d:draws){
            if(d.position>=count||d.coverage>8||(d.inputs&3u)==3u)
                throw std::runtime_error("Invalid resident fragment");
            ++packet[5+d.position];
        }
        for(unsigned i=0;i<count;++i)packet[5+i]+=packet[4+i];
        cursor.assign(packet.begin()+4,packet.begin()+4+count);
        for(const auto& d:draws){
            const auto at=5+count+5*cursor[d.position]++;
            packet[at]=d.color;packet[at+1]=d.depth;packet[at+2]=d.coverage;
            packet[at+3]=d.modes;packet[at+4]=d.inputs;
        }
        dispatch(count);
    }
    void applySpans(const std::vector<FlatSpan>& spans){
        if(!count||spans.size()>1000000)throw std::runtime_error("Invalid resident span list");
        if(spans.empty())return;
        header(4);packet.resize(5+height+9*spans.size());
        for(const auto& span:spans){
            if(span.y>=height||span.left>=span.right||span.right>width||(span.inputs&3u)==3u)
                throw std::runtime_error("Invalid resident span");
            ++packet[5+span.y];
        }
        for(unsigned i=0;i<height;++i)packet[5+i]+=packet[4+i];
        cursor.assign(packet.begin()+4,packet.begin()+4+height);
        for(const auto& span:spans){
            const auto at=5+height+9*cursor[span.y]++;
            packet[at]=span.left|(span.right<<16);packet[at+1]=span.color;packet[at+2]=span.depth;
            packet[at+3]=span.modes;packet[at+4]=span.inputs;
            std::copy(span.edges.begin(),span.edges.end(),packet.begin()+at+5);
        }
        dispatch(count);
    }
    void shadeDirect(const std::vector<U32>& shaderPacket,unsigned groups,unsigned words,bool trackTies=true){
        if(!count||!words||(words&1)||words>(1u<<22))throw std::runtime_error("Invalid linked shade size");
        static const std::string shader=[]{
            std::string source=rdpComputeShader;
            source.insert(source.find('\n')+1,"#define RESIDENT_SHADE 1\n");return source;
        }();
        device.shadeToResident(shader.c_str(),shaderPacket,groups,words,trackTies);
        shadedWords=words;
    }
    void selectShade(unsigned slot,unsigned words){
        device.selectResidentShade(slot);shadedWords=words;
    }
    template<class Action>
    void withCurrent(Action&& action){device.withCurrent(std::forward<Action>(action));}
    bool readColorTies(std::vector<U32>& ties){return device.readShadeTies(ties);}
    void patchColorTies(const std::vector<std::pair<U32,U32>>& corrected){
        if(corrected.empty())return;
        header(6);packet.push_back(U32(corrected.size()));
        for(const auto& [slot,rgba]:corrected){
            if((slot&1)||slot>=shadedWords)throw std::runtime_error("Invalid linked correction");
            packet.push_back(slot);packet.push_back(rgba);
        }
        dispatch(unsigned(corrected.size()));
    }
    void selectPlane(unsigned slot,unsigned fmt){
        if(fmt<2||fmt>5)throw std::runtime_error("Invalid resident plane format");
        device.selectResidentPlane(slot);format=fmt;lastNativeVi.clear();
    }
    // Each tile record is its linear tile index plus 32 packed state pairs.
    void patchTiles(const std::vector<U32>& records){
        if(width%32||records.size()%65)throw std::runtime_error("Invalid resident tile patch");
        if(records.empty())return;
        for(unsigned i=0;i<records.size();i+=65)
            if(records[i]>=count/32)throw std::runtime_error("Resident patch outside target");
        header(8);packet.insert(packet.end(),records.begin(),records.end());
        dispatch(unsigned(records.size()/65)*32);
    }
    void fillPlaneFields(U32 mask0,U32 value0,U32 mask1,U32 value1){
        if((value0&~mask0)||(value1&~mask1))throw std::runtime_error("Invalid resident field fill");
        header(11);packet.insert(packet.end(),{mask0,value0,mask1,value1});dispatch(count);
    }
    void resetShadowDepth(){
        if(format<4)throw std::runtime_error("Cannot reset native depth as shadow");
        header(10);dispatch(count);
    }
    void resetStatus(){device.resetResidentStatus(count*2);}
    bool readDelta(std::vector<U32>& records,std::vector<U32>& status){
        return device.readResidentDelta(count/32,records,status);
    }
    void composeShaded(const std::vector<ShadedSpan>& spans,bool delta=false,bool deferred=false){
        if(!shadedWords||spans.size()>1000000)throw std::runtime_error("Invalid linked shade list");
        if(spans.empty())return;
        // CPU builds only references to overlapping 32-pixel bins. The
        // GPU doesn't scan every primitive on a whole row for each pixel,
        // and a span touching several bins keeps one copy of its metadata.
        const unsigned tiles=(width+31)/32,bins=tiles*height;
        if((delta||deferred)&&width%32)throw std::runtime_error("Delta requires whole tiles");
        header(deferred?14:delta?9:5);packet.resize(5+bins);
        for(const auto& span:spans){
            if(span.y>=height||span.left>=span.right||span.right>width||
               (span.inputs&3u)==3u||(span.shadeOffset&1)||span.shadeOffset>=shadedWords||
               2u*(span.right-span.left)>shadedWords-span.shadeOffset)
                throw std::runtime_error("Invalid linked shade span");
            for(unsigned t=span.left>>5;t<=(span.right-1)>>5;++t)++packet[5+span.y*tiles+t];
        }
        for(unsigned i=0;i<bins;++i)packet[5+i]+=packet[4+i];
        const unsigned references=5+bins,metadata=references+packet[4+bins];
        const unsigned active=metadata+1+8*unsigned(spans.size());
        if(active+bins>(1u<<24))throw std::runtime_error("Linked tile bins too large");
        packet.resize(active);
        packet[metadata]=active;
        for(unsigned b=0;b<bins;++b)if(packet[4+b]!=packet[5+b])packet.push_back(b);
        const unsigned activeBins=unsigned(packet.size())-active;
        cursor.assign(packet.begin()+4,packet.begin()+4+bins);
        for(unsigned id=0;id<spans.size();++id){
            const auto& s=spans[id];
            for(unsigned t=s.left>>5;t<=(s.right-1)>>5;++t)packet[references+cursor[s.y*tiles+t]++]=id;
            const auto at=metadata+1+8*id;
            packet[at]=s.left|(s.right<<16);packet[at+1]=s.shadeOffset;
            packet[at+2]=s.modes;packet[at+3]=s.inputs;
            const U64 start=U64(s.depthOrigin),step=U64(s.depthStep);
            packet[at+4]=U32(start);packet[at+5]=U32(start>>32);
            packet[at+6]=U32(step);packet[at+7]=U32(step>>32);
        }
        if(deferred)device.resetResidentStatus(count*2,4);
        else if(delta)device.prepareResidentDelta(bins);
        dispatch(activeBins*32);
    }
    // Only a correctness/qualification probe may sample this small status
    // slot. Never present a batch that can have unresolved precision flags.
    U32 verifyLinkedStatus(){
        return linkedStatus()[0];
    }
    std::array<U32,4> deferredStatus(){
        std::vector<U32> s(4);device.readResident(2*count,s);
        return {s[0],s[1],s[2],s[3]};
    }
    void backup(bool restore=false,unsigned slot=0){device.backupResident(2*count,restore,slot);}
    void fillNativeRows(unsigned first,unsigned amount,U32 mask0,U32 value0,U32 mask1,U32 value1){
        if(format>=4||!amount||amount%32||first>count||amount>count-first)throw std::runtime_error("Invalid native row fill");
        header(19);packet.insert(packet.end(),{first,amount,mask0,value0,mask1,value1});dispatch(amount);
    }
    void fillNativeRect(unsigned x,unsigned y,unsigned w,unsigned h,U32 fill){
        if(format!=2||!w||!h||x>=width||w>width-x||y>=height||h>height-y)
            throw std::runtime_error("Invalid native raw rectangle");
        header(20);packet.insert(packet.end(),{x,y,w,h,fill});dispatch(w*h);
    }
    void copyNativeDepth(unsigned source){
        if(format>=4)throw std::runtime_error("Cannot share native Z with shadow");
        device.bindResidentSource(source);header(18);dispatch(count);
    }
    std::array<U32,4> fillShadowRows(unsigned first,unsigned amount,U32 raw){
        if(format<4||!amount||amount%32||first>count||amount>count-first)throw std::runtime_error("Invalid shadow row fill");
        device.resetResidentStatus(count*2,4);header(16);packet.insert(packet.end(),{first,amount,raw});dispatch(amount);
        return deferredStatus();
    }
    std::array<U32,4> restoreShadowEdges(unsigned slot,unsigned edgePixels){
        if(format<4||!edgePixels||edgePixels%32||edgePixels>count/2)throw std::runtime_error("Invalid shadow edges");
        device.bindReady(slot,count);device.resetResidentStatus(count*2,4);header(17);packet.push_back(edgePixels);dispatch(2*edgePixels);
        return deferredStatus();
    }
    void patchFields(const std::vector<U32>& records){
        if(records.empty())return;
        if(records.size()%5||records.size()/5>count)throw std::runtime_error("Invalid native patch");
        header(15);packet.push_back(unsigned(records.size()/5));
        packet.insert(packet.end(),records.begin(),records.end());dispatch(unsigned(records.size()/5));
    }
    void captureReady(unsigned slot){device.bindReady(slot,count);header(12);dispatch(count);}
    std::vector<U32> readReady(unsigned slot){std::vector<U32> r(count);device.readReady(slot,r);return r;}
    void renderReady(unsigned slot){device.bindReady(slot,count);header(13);packet.push_back(scale);dispatch(count,true);++presentations;}
    void renderScanout(){
        if(!count)throw std::runtime_error("Resident target missing");
        header(2);packet.push_back(scale);dispatch(count,true);++presentations;
    }
    bool renderNativeVi(const fresh64::vi::Geometry& field,U32 physicalBase){
        const unsigned bpp=format==2?2u:4u;
        if(!count||outputWidth!=640||outputHeight!=480||!field.visible()||field.interlaced||
           field.stride!=width||field.bytesPerPixel()!=bpp||field.origin<physicalBase||
           (field.origin-physicalBase)%bpp||!field.containsPointField(U64(physicalBase)+U64(count)*bpp))
            return false;
        const auto w=field.xVideo.size(),h=field.activeFieldLines();
        const auto ww=std::min(640u,w),hh=std::min(240u,h);
        header(7);
        packet.insert(packet.end(),{ww,hh,(640-ww)/2,(480-2*hh)/2,(w-ww)/2,(h-hh)/2,
                                    (field.origin-physicalBase)/bpp,0,
                                    field.x.step,field.x.offset,field.y.step,field.y.offset});
        // The VI can scan the same surface twice without another RDP
        // draw. Reuse only if both the pixels and VI register inputs match.
        if(packet!=lastNativeVi){
            dispatch(640u*240u,true);
            lastNativeVi=packet;
        }else ++viReused;
        ++presentations;return true;
    }
    std::vector<U32> readGuest(unsigned first,unsigned pixels){
        if(first>count||pixels>count-first)throw std::runtime_error("Guest read outside resident target");
        std::vector<U32> result(2*pixels);
        device.readResident(2*first,result);
        guestRead+=result.size()*sizeof(U32);return result;
    }
    U64 guestReadbackBytes()const{return guestRead;}
    U64 precisionReadbackBytes()const{return device.shadePrecisionBytes();}
    unsigned passes()const{return packets;}
    unsigned frames()const{return presentations;}
    unsigned reusedViFrames()const{return viReused;}
    void blitToDisplay(bool flip=true){device.blitResidentToCurrent(outputWidth,outputHeight,flip);}
    std::vector<Byte> verifyTexture(){return device.verifyResidentTexture();}
};
}
