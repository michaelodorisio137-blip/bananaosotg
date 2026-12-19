#pragma once
namespace fresh64::rdp {
// One workgroup per 32-pixel span segment. Packet offsets are uint indices.
// All TMEM reads wrap in the emulated 4 KiB bank, not host address space.
inline constexpr char rdpComputeShader[]=R"GLSL(#version 310 es
precision highp float;
precision highp int;
layout(local_size_x=32) in;
layout(std430,binding=0) readonly buffer Packet {uint p[];};
layout(std430,binding=1) writeonly buffer Fragments {uint outPixel[];};
const uint coverageTag=0x00d17ebau<<4u;
#ifdef RESIDENT_SHADE
layout(std430,binding=3) buffer Ties {uint ties[];};
void flagShadeTie(uint dst){
    if(ties[1]==0u)return;
    uint index=atomicAdd(ties[0],1u);
    if(index<ties[1])ties[2u+index]=dst;
}
#endif

uint base,flags;
// ES highp may round either way across a truncation or texel boundary.
// Reserve bits 20/21 for the CPU's double-precision tie resolver.
uint uncertain;
vec2 stError;
bool boundary(float value,float error){
    return error>0.0&&abs(value-round(value))<=error;
}
void checkChannels(vec4 value,vec4 error){
    for(int k=0;k<4;++k)
        if(value[k]>0.0&&value[k]<=255.0+error[k]&&boundary(value[k],error[k]))uncertain|=1048576u;
}
vec4 vecAt(uint i){
    return uintBitsToFloat(uvec4(p[i],p[i+1u],p[i+2u],p[i+3u]));
}
ivec4 color(uint a){return ivec4((uvec4(a)>>uvec4(24,16,8,0))&255u);}
ivec4 rgba16(uint a){
    uvec3 v=(uvec3(a)>>uvec3(11,6,1))&31u;
    return ivec4((v<<3u)|(v>>2u),(a&1u)*255u);
}
int axis(float x,uint extent,uint mode){
    uint shift=mode&15u,mask=(mode>>4u)&15u;
    float c=shift<=10u?x/float(1u<<shift):x*float(1u<<(16u-shift));
    int i=int(clamp(floor(c-float(extent&65535u)*0.25),-1000000.0,1000000.0));
    if((mode&512u)!=0u||mask==0u)
        i=clamp(i,0,max(0,int(extent>>18u)-int((extent&65535u)>>2u)));
    if(mask!=0u){
        uint period=1u<<mask,w=uint(i)&(period-1u);
        i=int((mode&256u)!=0u&&(uint(i)&period)!=0u?period-1u-w:w);
    }
    return i;
}
uint readBank(uint pos,uint bits){
    uint word=p[p[base+7u]+((pos>>5u)&1023u)];
    return (word>>(32u-bits-(pos&31u)))&((1u<<bits)-1u);
}
ivec4 texel(uint t,int x,int y){
    uint spec=p[t],fmt=(spec>>2u)&7u,size=spec&3u;
    uint bits=min(16u,4u<<size);
    uint pos=((spec>>16u)+uint(y)*p[t+1u]+uint(x)*bits)^((uint(y)&1u)*32u);
    uint v=readBank(pos,bits);
    if(size==3u)return color((readBank(pos&16383u,16u)<<16u)|readBank(pos|16384u,16u));
    if(fmt==0u&&size==2u)return rgba16(v);
    if(size<2u&&(fmt==2u||(flags&4096u)!=0u)){
        uint index=size==0u?(((spec>>8u)&15u)<<4u)+v:v;
        v=p[p[p[base+7u]+1024u]+index];
        if((flags&8192u)==0u)return rgba16(v);
        return ivec4(ivec3(v>>8u),v&255u);
    }
    if(fmt==3u){
        if(size==2u)return ivec4(ivec3(v>>8u),v&255u);
        if(size==1u)return ivec4(ivec3((v>>4u)*17u),(v&15u)*17u);
        return ivec4(ivec3((v>>1u)*255u/7u),(v&1u)*255u);
    }
    return ivec4(size==0u?v*17u:v);
}
ivec4 lookupColor(uint t,vec2 st){
    uint filterMode=(flags>>6u)&3u;
    if(filterMode==0u){
        // The axis transform includes the quarter-texel tile origin.
        for(uint k=0u;k<2u;++k){
            uint shift=p[t+4u+k]&15u;
            float scale=shift<=10u?1.0/float(1u<<shift):float(1u<<(16u-shift));
            if(boundary(st[k]*scale-float(p[t+2u+k]&65535u)*0.25,stError[k]*scale))
                uncertain|=1048576u;
        }
    }else if(boundary(st.x,stError.x)||boundary(st.y,stError.y))uncertain|=1048576u;
    vec2 lo=filterMode==0u?st:floor(st);
    int x=axis(lo.x,p[t+2u],p[t+4u]),y=axis(lo.y,p[t+3u],p[t+5u]);
    vec2 f=st-lo;
    // Three-point filtering also changes planes on the diagonal. A rounded
    // sum can select a different third texel even on a constant-color half.
    if(filterMode==1u&&stError.x+stError.y>0.0&&abs(f.x+f.y-1.0)<=stError.x+stError.y+0.00000012)uncertain|=1048576u;
    if(all(equal(f,vec2(0))))return texel(t,x,y);
    int x1=axis(lo.x+1.0,p[t+2u],p[t+4u]),y1=axis(lo.y+1.0,p[t+3u],p[t+5u]);
    vec4 b=vec4(texel(t,x1,y)),c=vec4(texel(t,x,y1)),r;
    vec4 ddx,ddy;
    if(filterMode==2u){
        vec4 a=vec4(texel(t,x,y)),d=vec4(texel(t,x1,y1));
        ddx=max(abs(b-a),abs(d-c));ddy=max(abs(c-a),abs(d-b));
        r=(a*(1.0-f.x)+b*f.x)*(1.0-f.y)+(c*(1.0-f.x)+d*f.x)*f.y;
    }else if(f.x+f.y<=1.0){
        vec4 a=vec4(texel(t,x,y));ddx=abs(b-a);ddy=abs(c-a);r=a+(b-a)*f.x+(c-a)*f.y;
    }else{
        vec4 d=vec4(texel(t,x1,y1));ddx=abs(c-d);ddy=abs(b-d);r=d+(c-d)*(1.0-f.x)+(b-d)*(1.0-f.y);
    }
    if(any(greaterThan(stError,vec2(0)))||filterMode==2u)
        checkChannels(r,ddx*(stError.x+0.0000004)+ddy*(stError.y+0.0000004));
    return ivec4(clamp(r,0.0,255.0));
}
ivec4 sourceColor(uint k,ivec4 acc,ivec4 tex,ivec4 nextTex,ivec4 prim,ivec4 shade,ivec4 env){
    if(k==0u)return acc;
    if(k==1u)return tex;
    if(k==2u)return nextTex;
    if(k==3u)return prim;
    if(k==4u)return shade;
    if(k==5u)return env;
    return ivec4(k==6u?255:0);
}
#define SRC(k) sourceColor(k,acc,tex,nextTex,prim,shade,env)
ivec4 combine(ivec4 shade,ivec4 tex,ivec4 nextTex,ivec4 prim){
    if((flags&32u)==0u)return (flags&3u)!=0u?tex:shade;
    uint cycle=(flags>>8u)&3u;
    if(cycle==2u)return tex;
    ivec4 acc=ivec4(0),env=color(p[base+2u]);
    uint a=p[base+3u],b=p[base+4u];
    int lod=int(p[base+5u]);
    for(int i=cycle==1u?0:1;i<2;++i){
        bool second=i==1;
        uint sa=second?(a>>5u)&15u:(a>>20u)&15u,sb=second?(b>>24u)&15u:(b>>28u)&15u;
        uint m=second?a&31u:(a>>15u)&31u,d=second?(b>>6u)&7u:(b>>15u)&7u;
        uint aa=second?(b>>21u)&7u:(a>>12u)&7u,ab=second?(b>>3u)&7u:(b>>12u)&7u;
        uint ac=second?(b>>18u)&7u:(a>>9u)&7u,ad=second?b&7u:(b>>9u)&7u;
        ivec3 mult=m<6u?SRC(m).rgb:ivec3(m>=7u&&m<=12u?SRC(m-7u).a:m==14u?lod:0);
        int am=ac>=1u&&ac<=5u?SRC(ac).a:ac==6u?lod:0;
        ivec4 prod=ivec4((SRC(sa).rgb-SRC(sb).rgb)*mult,(SRC(aa).a-SRC(ab).a)*am);
        acc=clamp(prod+ivec4(SRC(d).rgb,SRC(ad).a)*255,0,65025)/255;
    }
    return acc;
}
#ifdef RESIDENT_SHADE
int exactShade(uint at,uint x){
    uint hi,lo,carry;
    umulExtended(p[at+2u],x,hi,lo);
    hi+=p[at+3u]*x;
    lo=uaddCarry(lo,p[at],carry);hi+=p[at+1u]+carry;
    // Signed Q34; clamp before discarding the fractional bits.
    return (hi&0x80000000u)!=0u?0:int(min(255u,hi>>2u));
}
#endif
void main(){
#ifdef RESIDENT_SHADE
    uint work=p[0]+2u*gl_WorkGroupID.x;
    uint block=p[work],exact=p[work+1u];
#else
    uint block=p[p[0]+gl_WorkGroupID.x];
#endif
    uint row=block&0xffffffu,j=((block>>24u)<<5u)+gl_LocalInvocationID.x;
    uint span=p[row+1u];
    if(j>(span>>22u))return;
    base=p[row]&0x7fffffffu;flags=p[base];
    bool noZ=(flags&16384u)!=0u;
#ifdef RESIDENT_SHADE
    uint dst=(span&0x3fffffu)+2u*j;
#else
    uint dst=(span&0x3fffffu)+(noZ?j:2u*j);
#endif
    bool rect=(flags&1024u)!=0u;
    uint cv=8u;
    if(!rect){
        cv=0u;
        for(uint r=0u;r<4u;++r){
            uint edge=p[row+4u+r],l=edge&65535u,h=edge>>16u;
            uint s=j*8u+1u+(r&1u)*2u;
            cv+=uint(s>=l&&s<h)+uint(s+4u>=l&&s+4u<h);
        }
        if(cv==0u){
            outPixel[dst]=coverageTag;
#ifdef RESIDENT_SHADE
            outPixel[dst+1u]=0u;
#else
            if(!noZ)outPixel[dst+1u]=0u;
#endif
            return;
        }
    }
    uncertain=0u;
    float stride=(p[row]>>31u)!=0u?uintBitsToFloat(p[base+35u]):1.0;
    float origin=uintBitsToFloat(p[row+2u]),offset=float(j)*stride;
    float dx=origin+offset;
    float distanceX=abs(origin)+abs(offset);
    float dy=uintBitsToFloat(p[row+3u]);
    ivec4 prim=color(p[base+1u]),shade=prim;
    if((flags&4u)!=0u){
#ifdef RESIDENT_SHADE
        if(exact!=0u){
            shade=ivec4(exactShade(exact,j),exactShade(exact+4u,j),
                        exactShade(exact+8u,j),exactShade(exact+12u,j));
        }else
#endif
        {
        vec4 a=vecAt(base+8u),b=vecAt(base+12u),c=vecAt(base+16u);
        vec4 value=a+b*dx+c*dy;
        // Constant 16.16 values inside the byte range are exact in highp.
        vec4 error=(abs(a)+abs(b)*distanceX+abs(c*dy))*0.00000055;
        checkChannels(value,mix(vec4(0),error,notEqual(abs(b)+abs(c),vec4(0))));
        shade=ivec4(clamp(value,0.0,255.0));
        }
    }
    ivec4 tex=ivec4(255),nextTex=tex;
    if((flags&3u)!=0u){
        vec3 a=vecAt(base+20u).xyz,b=vecAt(base+24u).xyz,c=vecAt(base+28u).xyz;
        vec3 v=a+b*dx+c*dy;
        vec3 err=(abs(a)+abs(b)*distanceX+abs(c*dy))*0.00000055;
        vec2 st=rect?v.xy:(flags&16u)!=0u&&abs(v.z)>0.00001?v.xy/v.z*1024.0:v.xy/32.0;
        if(rect){
            // Integral-screen texture rectangles usually have exact dyadic
            // coordinates. Leave them on the fast path.
            stError=stride==1.0&&all(lessThan(abs(v.xy),vec2(1024)))?vec2(0):err.xy;
        }else if((flags&16u)!=0u&&abs(v.z)>0.00001){
            if(abs(v.z)<=0.00001+err.z)uncertain|=1048576u;
            stError=(err.xy*1024.0+abs(st)*err.z)/abs(v.z)+abs(st)*0.00000025;
        }else{
            if((flags&16u)!=0u&&abs(v.z)+err.z>=0.00001)uncertain|=1048576u;
            stError=err.xy/32.0;
        }
        if((flags&1u)!=0u)tex=lookupColor(base+36u,st);
        nextTex=(flags&2u)!=0u?lookupColor(base+42u,st):tex;
    }
    uvec4 c=uvec4(combine(shade,tex,nextTex,prim));
    uint rgba=(c.r<<24u)|(c.g<<16u)|(c.b<<8u)|c.a;
#ifdef RESIDENT_SHADE
    if((uncertain&1048576u)!=0u&&(p[row]>>31u)==0u)flagShadeTie(dst);
#endif
    if(noZ){
#ifdef RESIDENT_SHADE
        outPixel[dst]=rgba;outPixel[dst+1u]=(cv<<24u)|uncertain;
#else
        outPixel[dst]=(uncertain!=0u||(rgba&0xfffffff0u)==coverageTag)?(coverageTag|cv):rgba;
#endif
        return;
    }
    uint z=p[base+6u];
    if((flags&8u)!=0u){
        vec3 d=vecAt(base+32u).xyz;
        float value=(d.x+d.y*dx+d.z*dy)*8.0;
        float error=(abs(d.x)+abs(d.y)*distanceX+abs(d.z*dy))*0.0000044;
        if(value>0.0&&value<=262143.0+error&&boundary(value,error))uncertain|=2097152u;
        z=uint(clamp(value,0.0,262143.0));
    }
    outPixel[dst]=rgba;
    outPixel[dst+1u]=(cv<<24u)|uncertain|z;
}
)GLSL";
}
