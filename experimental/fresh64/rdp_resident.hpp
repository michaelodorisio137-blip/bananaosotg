#pragma once
// Experimental ordered GLES compositor. Surfaces persist across submissions;
// this path is not selected by the handheld frontend yet.
#include "gles_compute.hpp"
#include "rdp_reference.hpp"

namespace fresh64::rdp {
inline constexpr char residentShader[]=R"GLSL(#version 310 es
precision highp int;
precision highp float;
layout(local_size_x=32) in;
layout(std430,binding=0) readonly buffer Packet {uint p[];};
layout(std430,binding=1) buffer Surface {uvec2 pixel[];};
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
void composite(inout uvec2 state,uvec4 c,uint z,uint cv,uint modes,uint args,uint fmt){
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
void main(){
    uint i=gl_GlobalInvocationID.x,op=p[0],w=p[1],h=p[2],fmt=p[3];
    if(op==2u){
        uint scale=p[4],ow=w*scale,oh=h*scale;
        if(i>=ow*oh)return;
        uint x=i%ow,y=i/ow;
        uint raw=pixel[(y/scale)*w+(x/scale)].x;
        uvec3 rgb=fmt==2u?expandRgb5(raw):decode(raw).xyz;
        imageStore(scanout,ivec2(x,y),vec4(vec3(rgb)/255.0,1.0));
        return;
    }
    uint n=w*h;
    if(i>=n)return;
    if(op==0u){pixel[i]=uvec2(p[4],p[5]);return;}
    if(op==3u){pixel[i]=uvec2(p[4u+2u*i],p[5u+2u*i]);return;}
    uvec2 state=pixel[i];
    // Each destination has one owner. Submission order is preserved even
    // where translucent or depth-tested triangles overlap.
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
            composite(state,decode(p[at+1u]),p[at+2u],cv,p[at+3u],p[at+4u],fmt);
        }
        pixel[i]=state;
        return;
    }
    for(uint j=p[4u+i];j<p[5u+i];++j){
        uint at=5u+n+5u*j;
        uvec4 c=decode(p[at]);
        uint z=p[at+1u],cv=p[at+2u],modes=p[at+3u],args=p[at+4u];
        composite(state,c,z,cv,modes,args,fmt);
    }
    pixel[i]=state;
}
)GLSL";

class ResidentTarget {
    ComputeDevice device;
    unsigned width=0,height=0,format=0,scale=0,count=0;
    std::vector<U32> packet,cursor;
    U64 guestRead=0;
    unsigned packets=0,presentations=0;
    void dispatch(unsigned pixels,bool present=false){
        device.dispatchResident(packet,(pixels+31)/32,2*count,present);
        ++packets;
    }
    void header(U32 op){packet={op,width,height,format};}
public:
    struct Fragment { U32 position,color,depth,coverage,modes,inputs; };
    // Native flat-shaded spans transfer one packet per row, not per pixel.
    // Each edge packs a half-open interval in eighths relative to left.
    struct FlatSpan { unsigned y,left,right; U32 color,depth,modes,inputs;std::array<U32,4> edges; };
    // inputs: low two bits cycle; bit 2 says depth enabled with a Z image;
    // bits 8..15 are the alpha-compare threshold. Already shaded RGBA.
    void start(unsigned w,unsigned h,unsigned fmt,unsigned integerScale,bool softwareOk=false,bool shareCurrent=false){
        if(width||!w||!h||(integerScale!=1&&integerScale!=2)||(fmt!=2&&fmt!=3)||
           w>640/integerScale||h>480/integerScale)throw std::runtime_error("Unsupported resident target");
        device.start(residentShader,softwareOk,shareCurrent);
        device.createResidentOutput(w*integerScale,h*integerScale);
        width=w;height=h;format=fmt;scale=integerScale;count=w*h;
        clear(0,65535);
    }
    void clear(U32 rawColor,U32 depth,U32 hidden=0){
        if(!count||depth>65535||hidden>3||(format==2&&rawColor>65535))
            throw std::runtime_error("Invalid resident clear");
        header(0);packet.push_back(rawColor);packet.push_back(depth|(hidden<<16));dispatch(count);
    }
    // Snapshot import is only for switching from the legacy owner. Once
    // resident, subsequent batches don't re-upload color or depth.
    void importState(const std::vector<U32>& words){
        if(!count||words.size()!=2u*count)throw std::runtime_error("Invalid resident import");
        header(3);packet.insert(packet.end(),words.begin(),words.end());dispatch(count);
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
    void renderScanout(){
        if(!count)throw std::runtime_error("Resident target missing");
        header(2);packet.push_back(scale);dispatch(count*scale*scale,true);++presentations;
    }
    std::vector<U32> readGuest(unsigned first,unsigned pixels){
        if(first>count||pixels>count-first)throw std::runtime_error("Guest read outside resident target");
        std::vector<U32> result(2*pixels);
        device.readResident(2*first,result);
        guestRead+=result.size()*sizeof(U32);return result;
    }
    U64 guestReadbackBytes()const{return guestRead;}
    unsigned passes()const{return packets;}
    unsigned frames()const{return presentations;}
    void blitToDisplay(bool flip=true){device.blitResidentToCurrent(width*scale,height*scale,flip);}
    std::vector<Byte> verifyTexture(){return device.verifyResidentTexture();}
};
}
