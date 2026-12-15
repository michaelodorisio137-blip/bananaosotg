/*
 * GLES live hybrid renderer for AzeezOS. GPL-3.0-or-later.
 * Span structures and SetupAttrs/SetupYSpan adapted from melonDS
 * Copyright 2016-2026 melonDS team, pinned commit 906e9ebb27da8c6a715cd7abab4abfe8a8d29427.
 * Uses the original compute raster, depth blend and resolve shaders.
 * Textured polygons use the decoded Gengis atlas; unsupported bitmap-clear, malformed and over-budget scenes fall back.
 */
#pragma once
#include "GPU3D.h"
#include "azeez-ds-gles-shaders.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <vector>
#include <functional>
#include <unordered_map>
namespace azlive {
using namespace melonDS;
using U=uint32_t;using I=int32_t;using P=void*;using Z=std::ptrdiff_t;
struct alignas(16) Meta {
    U NumPolygons=0,NumVariants=8; I AlphaRef=0; U DispCnt=0;
    U ToonTable[4*34]={};
    U ClearColor=0,ClearDepth=0,ClearAttr=0;
    U FogOffset=0,FogShift=0,FogColor=0;
    float ClearBitmapOffset[2]={};
};
static_assert(sizeof(Meta)==592);
struct TextureView {
    const void* texels=nullptr;
    const U* palette=nullptr;
    unsigned width=0,height=0;
    bool paletted=false;
};
using TextureLookup=std::function<TextureView(U,U)>;
class Renderer {
    struct SpanSetupY
    {
        // Attributes
        s32 Z0, Z1, W0, W1;
        s32 ColorR0, ColorG0, ColorB0;
        s32 ColorR1, ColorG1, ColorB1;
        s32 TexcoordU0, TexcoordV0;
        s32 TexcoordU1, TexcoordV1;

        // Interpolator
        s32 I0, I1;
        s32 Linear;
        s32 IRecip;
        s32 W0n, W0d, W1d;

        // Slope
        s32 Increment;

        s32 X0, X1, Y0, Y1;
        s32 XMin, XMax;
        s32 DxInitial;

        s32 XCovIncr;
        u32 IsDummy;
    };
    struct SpanSetupX
    {
        s32 X0, X1;

        s32 EdgeLenL, EdgeLenR, EdgeCovL, EdgeCovR;

        s32 XRecip;

        u32 Flags;

        s32 Z0, Z1, W0, W1;
        s32 ColorR0, ColorG0, ColorB0;
        s32 ColorR1, ColorG1, ColorB1;
        s32 TexcoordU0, TexcoordV0;
        s32 TexcoordU1, TexcoordV1;

        s32 CovLInitial, CovRInitial;
    };
    struct SetupIndices
    {
        u16 PolyIdx, SpanIdxL, SpanIdxR, Y;
    };
    struct RenderPolygon
    {
        u32 FirstXSpan;
        s32 YTop, YBot;

        s32 XMin, XMax;
        s32 XMinY, XMaxY;

        u32 Variant;
        u32 Attr;

        float TextureLayer;
    };


    static_assert(sizeof(SpanSetupY)==124 && sizeof(SpanSetupX)==96);
    static_assert(sizeof(SetupIndices)==8 && sizeof(RenderPolygon)==40);
void SetupAttrs(SpanSetupY* span, Polygon* poly, int from, int to)
{
    span->Z0 = poly->FinalZ[from];
    span->W0 = poly->FinalW[from];
    span->Z1 = poly->FinalZ[to];
    span->W1 = poly->FinalW[to];
    span->ColorR0 = poly->Vertices[from]->FinalColor[0];
    span->ColorG0 = poly->Vertices[from]->FinalColor[1];
    span->ColorB0 = poly->Vertices[from]->FinalColor[2];
    span->ColorR1 = poly->Vertices[to]->FinalColor[0];
    span->ColorG1 = poly->Vertices[to]->FinalColor[1];
    span->ColorB1 = poly->Vertices[to]->FinalColor[2];
    span->TexcoordU0 = poly->Vertices[from]->TexCoords[0];
    span->TexcoordV0 = poly->Vertices[from]->TexCoords[1];
    span->TexcoordU1 = poly->Vertices[to]->TexCoords[0];
    span->TexcoordV1 = poly->Vertices[to]->TexCoords[1];
}

void SetupYSpanDummy(RenderPolygon* rp, SpanSetupY* span, Polygon* poly, int vertex, int side, s32 positions[10][2])
{
    s32 x0 = positions[vertex][0];
    if (side)
    {
        span->DxInitial = -0x40000;
        x0--;
    }
    else
    {
        span->DxInitial = 0;
    }

    span->X0 = span->X1 = x0;
    span->XMin = x0;
    span->XMax = x0;
    span->Y0 = span->Y1 = positions[vertex][1];

    if (span->XMin < rp->XMin)
    {
        rp->XMin = span->XMin;
        rp->XMinY = span->Y0;
    }
    if (span->XMax > rp->XMax)
    {
        rp->XMax = span->XMax;
        rp->XMaxY = span->Y0;
    }

    span->Increment = 0;

    span->I0 = span->I1 = span->IRecip = 0;
    span->Linear = true;

    span->XCovIncr = 0;

    span->IsDummy = true;

    SetupAttrs(span, poly, vertex, vertex);
}

void SetupYSpan(RenderPolygon* rp, SpanSetupY* span, Polygon* poly, int from, int to, int side, s32 positions[10][2])
{
    span->X0 = positions[from][0];
    span->X1 = positions[to][0];
    span->Y0 = positions[from][1];
    span->Y1 = positions[to][1];

    SetupAttrs(span, poly, from, to);

    s32 minXY, maxXY;
    bool negative = false;
    if (span->X1 > span->X0)
    {
        span->XMin = span->X0;
        span->XMax = span->X1-1;

        minXY = span->Y0;
        maxXY = span->Y1;
    }
    else if (span->X1 < span->X0)
    {
        span->XMin = span->X1;
        span->XMax = span->X0-1;
        negative = true;

        minXY = span->Y1;
        maxXY = span->Y0;
    }
    else
    {
        span->XMin = span->X0;
        if (side) span->XMin--;
        span->XMax = span->XMin;

        // doesn't matter for completely vertical slope
        minXY = span->Y0;
        maxXY = span->Y0;
    }

    if (span->XMin < rp->XMin)
    {
        rp->XMin = span->XMin;
        rp->XMinY = minXY;
    }
    if (span->XMax > rp->XMax)
    {
        rp->XMax = span->XMax;
        rp->XMaxY = maxXY;
    }

    span->IsDummy = false;

    s32 xlen = span->XMax+1 - span->XMin;
    s32 ylen = span->Y1 - span->Y0;

    // slope increment has a 18-bit fractional part
    // note: for some reason, x/y isn't calculated directly,
    // instead, 1/y is calculated and then multiplied by x
    // TODO: this is still not perfect (see for example x=169 y=33)
    if (ylen == 0)
    {
        span->Increment = 0;
    }
    else if (ylen == xlen)
    {
        span->Increment = 0x40000;
    }
    else
    {
        s32 yrecip = (1<<18) / ylen;
        span->Increment = (span->X1-span->X0) * yrecip;
        if (span->Increment < 0) span->Increment = -span->Increment;
    }

    bool xMajor = (span->Increment > 0x40000);

    if (side)
    {
        // right

        if (xMajor)
            span->DxInitial = negative ? (0x20000 + 0x40000) : (span->Increment - 0x20000);
        else if (span->Increment != 0)
            span->DxInitial = negative ? 0x40000 : 0;
        else
            span->DxInitial = -0x40000;
    }
    else
    {
        // left

        if (xMajor)
            span->DxInitial = negative ? ((span->Increment - 0x20000) + 0x40000) : 0x20000;
        else if (span->Increment != 0)
            span->DxInitial = negative ? 0x40000 : 0;
        else
            span->DxInitial = 0;
    }

    if (xMajor)
    {
        if (side)
        {
            span->I0 = span->X0 - 1;
            span->I1 = span->X1 - 1;
        }
        else
        {
            span->I0 = span->X0;
            span->I1 = span->X1;
        }

        // used for calculating AA coverage
        span->XCovIncr = (ylen << 10) / xlen;
    }
    else
    {
        span->I0 = span->Y0;
        span->I1 = span->Y1;
    }

    if (span->I0 != span->I1)
        span->IRecip = (1<<30) / (span->I1 - span->I0);
    else
        span->IRecip = 0;

    span->Linear = (span->W0 == span->W1) && !(span->W0 & 0x7E) && !(span->W1 & 0x7E);

    if ((span->W0 & 0x1) && !(span->W1 & 0x1))
    {
        span->W0n = (span->W0 - 1) >> 1;
        span->W0d = (span->W0 + 1) >> 1;
        span->W1d = span->W1 >> 1;
    }
    else
    {
        span->W0n = span->W0 >> 1;
        span->W0d = span->W0 >> 1;
        span->W1d = span->W1 >> 1;
    }
}

    // A surfaceless context is current only on the calling conversion worker.
    P lib=nullptr,display=nullptr,context=nullptr;
    bool initialized=false,dead=false;
    I W=0,H=0;
    I storageBlocks=0;
    bool pending=false, pendingAA=false;
    const char* reason="none";
    double submitMs=0,readMs=0;
    unsigned textured=0;
    bool reject(const char* why){reason=why;return false;}
    enum Buf { POLY,XS,YS,INDICES,COL,DEP,ATTR,RESULT,BIN,WORK,OUTPUT,META,ATLAS,AAOUTPUT,BUFS };
    U buffers[BUFS]={},programs[34]={},tex[2]={};
    size_t capacity[BUFS]={};
#define AZFN(n,r,...) r (*n)(__VA_ARGS__)=nullptr;
    AZFN(eglGetProcAddress,P,const char*)
    AZFN(eglGetDisplay,P,P)
    AZFN(eglInitialize,U,P,I*,I*)
    AZFN(eglBindAPI,U,U)
    AZFN(eglChooseConfig,U,P,const I*,P*,I,I*)
    AZFN(eglCreateContext,P,P,P,P,const I*)
    AZFN(eglGetCurrentContext,P)
    AZFN(eglMakeCurrent,U,P,P,P,P)
    AZFN(eglDestroyContext,U,P,P)
    AZFN(eglTerminate,U,P)
    AZFN(glGetString,const unsigned char*,U)
    AZFN(glGetIntegerv,void,U,I*)
    AZFN(glGetError,U)
    AZFN(glCreateShader,U,U)
    AZFN(glShaderSource,void,U,I,const char*const*,const I*)
    AZFN(glCompileShader,void,U)
    AZFN(glGetShaderiv,void,U,U,I*)
    AZFN(glGetShaderInfoLog,void,U,I,I*,char*)
    AZFN(glDeleteShader,void,U)
    AZFN(glCreateProgram,U)
    AZFN(glAttachShader,void,U,U)
    AZFN(glLinkProgram,void,U)
    AZFN(glGetProgramiv,void,U,U,I*)
    AZFN(glGetProgramInfoLog,void,U,I,I*,char*)
    AZFN(glDeleteProgram,void,U)
    AZFN(glUseProgram,void,U)
    AZFN(glUniform1ui,void,I,U)
    AZFN(glGenBuffers,void,I,U*)
    AZFN(glDeleteBuffers,void,I,const U*)
    AZFN(glBindBuffer,void,U,U)
    AZFN(glBufferData,void,U,Z,const void*,U)
    AZFN(glBufferSubData,void,U,Z,Z,const void*)
    AZFN(glBindBufferBase,void,U,U,U)
    AZFN(glDispatchCompute,void,U,U,U)
    AZFN(glMemoryBarrier,void,U)
    AZFN(glFlush,void)
    AZFN(glMapBufferRange,P,U,Z,Z,U)
    AZFN(glUnmapBuffer,unsigned char,U)
    AZFN(glGenTextures,void,I,U*)
    AZFN(glDeleteTextures,void,I,const U*)
    AZFN(glActiveTexture,void,U)
    AZFN(glBindTexture,void,U,U)
    AZFN(glTexStorage2D,void,U,I,U,I,I)
    AZFN(glTexParameteri,void,U,U,I)
#undef AZFN
    static constexpr U SSBO=0x90D2,UBO=0x8A11;
    bool fail(const char* why) {
        if(!dead)std::fprintf(stderr,"[az-mali] disabled: %s\n",why);
        dead=true;return reject(why);
    }
    bool load() {
        if(dead)return false;
        if(initialized)return true;
        lib=dlopen("libEGL.so.1",RTLD_NOW|RTLD_LOCAL);
        if(!lib)lib=dlopen("libEGL.so",RTLD_NOW|RTLD_LOCAL);
        if(!lib)return fail("EGL unavailable");
#define AZE(n) n=reinterpret_cast<decltype(n)>(dlsym(lib,#n));if(!n)return fail(#n);
        AZE(eglGetProcAddress) AZE(eglGetDisplay) AZE(eglInitialize)
        AZE(eglBindAPI) AZE(eglChooseConfig) AZE(eglCreateContext)
        AZE(eglGetCurrentContext) AZE(eglMakeCurrent) AZE(eglDestroyContext) AZE(eglTerminate)
#undef AZE
        if(eglGetCurrentContext())return fail("another EGL context is current");
        auto platform=reinterpret_cast<P(*)(U,P,const I*)>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
        display=platform?platform(0x31DD,nullptr,nullptr):nullptr;
        I major=0,minor=0;
        if(!display||!eglInitialize(display,&major,&minor)){
            display=eglGetDisplay(nullptr);
            if(!display||!eglInitialize(display,&major,&minor)){display=nullptr;return fail("no EGL display");}
        }
        const I attrs[]={0x3040,0x40,0x3033,1,0x3038}, ca[]={0x3098,3,0x3038};
        P cfg=nullptr;I count=0;
        if(!eglBindAPI(0x30A0)||!eglChooseConfig(display,attrs,&cfg,1,&count)||!count)
            return fail("GLES3 EGL config");
        context=eglCreateContext(display,cfg,nullptr,ca);
        if(!context)return fail("GLES3 context");
#define AZG(n) n=reinterpret_cast<decltype(n)>(eglGetProcAddress(#n));if(!n)return fail(#n);
        AZG(glGetString) AZG(glGetIntegerv) AZG(glGetError) AZG(glCreateShader)
        AZG(glShaderSource) AZG(glCompileShader) AZG(glGetShaderiv) AZG(glGetShaderInfoLog)
        AZG(glDeleteShader) AZG(glCreateProgram) AZG(glAttachShader) AZG(glLinkProgram)
        AZG(glGetProgramiv) AZG(glGetProgramInfoLog) AZG(glDeleteProgram) AZG(glUseProgram)
        AZG(glUniform1ui) AZG(glGenBuffers) AZG(glDeleteBuffers) AZG(glBindBuffer)
        AZG(glBufferData) AZG(glBufferSubData) AZG(glBindBufferBase) AZG(glDispatchCompute)
        AZG(glMemoryBarrier) AZG(glFlush) AZG(glMapBufferRange) AZG(glUnmapBuffer)
        AZG(glGenTextures) AZG(glDeleteTextures) AZG(glActiveTexture) AZG(glBindTexture)
        AZG(glTexStorage2D) AZG(glTexParameteri)
#undef AZG
        initialized=true;
        return true;
    }
    bool current() {
        return eglGetCurrentContext()==nullptr&&eglBindAPI(0x30A0)&&
            eglMakeCurrent(display,nullptr,nullptr,context);
    }
    struct Release {
        Renderer& r;
        ~Release(){r.eglMakeCurrent(r.display,nullptr,nullptr,nullptr);}
    };
    bool initGL() {
        if(buffers[0])return true;
        const char* gpu=(const char*)glGetString(0x1F01);
#ifndef AZ_MALI_HOST_TEST
        if(!gpu||(!strstr(gpu,"Mali")&&!strstr(gpu,"mali")&&!strstr(gpu,"Panfrost")))
            return fail("hardware Mali/Panfrost required");
#else
        if(!gpu)return fail("CI GL renderer missing");
#endif
        I major=0,minor=0,blocks=0,bindings=0,threads=0;
        glGetIntegerv(0x821B,&major);glGetIntegerv(0x821C,&minor);
        glGetIntegerv(0x90DB,&blocks);glGetIntegerv(0x90DD,&bindings);glGetIntegerv(0x90EB,&threads);
        if(major<3||(major==3&&minor<1)||blocks<7||bindings<8||threads<64)
            return fail("GLES compute resource limits");
        storageBlocks=blocks;
        glGenBuffers(BUFS,buffers);glGenTextures(2,tex);
        for(unsigned i=0;i<2;i++){
            glActiveTexture(0x84C0+i);glBindTexture(0x0DE1,tex[i]);
            glTexStorage2D(0x0DE1,1,0x8236,1,1); // unused clear bitmap samplers
            glTexParameteri(0x0DE1,0x2801,0x2600);
            glTexParameteri(0x0DE1,0x2800,0x2600);
        }
        std::fprintf(stderr,"[az-mali] live compute on %s\n",gpu);
        return glGetError()==0||fail("GL initialization");
    }
    U program(unsigned i) {
        if(programs[i])return programs[i];
        const auto src=i==33?azgles::polygon_aa_source(W,H):i>=25?azgles::native_source(i,W,H):azgles::source(i,W,H);
        const char* ptr=src.c_str(); U sh=glCreateShader(0x91B9);
        glShaderSource(sh,1,&ptr,nullptr);glCompileShader(sh);
        I ok=0;char log[4096]={};glGetShaderiv(sh,0x8B81,&ok);
        if(!ok){glGetShaderInfoLog(sh,sizeof log,nullptr,log);glDeleteShader(sh);std::fprintf(stderr,"[az-mali] shader %u: %s\n",i,log);fail("compile");return 0;}
        U p=glCreateProgram();glAttachShader(p,sh);glLinkProgram(p);glDeleteShader(sh);
        glGetProgramiv(p,0x8B82,&ok);
        if(!ok){glGetProgramInfoLog(p,sizeof log,nullptr,log);glDeleteProgram(p);std::fprintf(stderr,"[az-mali] program %u: %s\n",i,log);fail("link");return 0;}
        return programs[i]=p;
    }
    void upload(Buf b,size_t bytes,const void* data=nullptr) {
        const U target=b==META?UBO:SSBO;
        const size_t allocation=std::max<size_t>(bytes,16);
        glBindBuffer(target,buffers[b]);
        // Don't overread a small caller buffer when allocating a minimum-size SSBO.
        if(capacity[b]<allocation){glBufferData(target,Z(allocation),nullptr,0x88E8);capacity[b]=allocation;}
        if(data)glBufferSubData(target,0,Z(bytes),data);
    }
    void bind(Buf b,U index){glBindBufferBase(b==META?UBO:SSBO,index,buffers[b]);}
    bool dispatch(unsigned i,U x,U y=1,U z=1,int variant=-1,unsigned filter=0) {
        const U p=program(i);if(!p)return false;
        glUseProgram(p);if(variant>=0)glUniform1ui(0,U(variant));
        if(i>=11&&i<=18)glUniform1ui(4,filter);
        glDispatchCompute(x,y,z);glMemoryBarrier(0x2000);
        return glGetError()==0||fail("compute dispatch");
    }
    struct Prepared {
        std::vector<RenderPolygon> polys;
        std::vector<SpanSetupY> ys;
        std::vector<SetupIndices> indices;
        std::vector<U> bin;
        std::vector<std::array<U,2>> work;
        std::array<U,8> counts{};
        std::vector<U> atlas;
        std::unordered_map<uint64_t,U> atlasOffsets;
        unsigned total=0;
        bool wbuffer=false;
    };
    bool prepare(Prepared& q,Polygon*const* list,unsigned count,const Meta& meta,int scale,const TextureLookup& lookup) {
        if(!count)return reject("empty scene");
        if(count>2048)return reject("polygon limit");
        if(meta.DispCnt&(1u<<14))return reject("bitmap clear");
        const int tw=W/8,th=H/8,tileCount=tw*th;
        const unsigned maxWork=unsigned(tileCount)*16;
        const unsigned workLimit=std::min(32768u,maxWork);
        std::vector<std::vector<uint16_t>> tiles(tileCount);
        std::array<std::vector<std::array<U,2>>,8> groups;
        q.wbuffer=list[0]&&list[0]->WBuffer;
        q.polys.resize(count);
        for(unsigned id=0;id<count;id++){
            auto* p=list[id];
            if(!p||p->Degenerate||p->Type!=0||p->NumVertices<3||p->NumVertices>10||
               p->WBuffer!=q.wbuffer)return reject("unsupported polygon geometry");
            const unsigned n=p->NumVertices;
            int pos[10][2]={};int left=W,right=0,top=H,bottom=0;
            for(unsigned k=0;k<n;k++){
                if(!p->Vertices[k])return false;
                int x=(p->Vertices[k]->HiresPosition[0]*scale)>>4;
                int y=(p->Vertices[k]->HiresPosition[1]*scale)>>4;
                if(x<0||x>W||y<0||y>H)return false;
                pos[k][0]=x;pos[k][1]=y;
                left=std::min(left,x);right=std::max(right,x);
                top=std::min(top,y);bottom=std::max(bottom,y);
            }
            if(top==bottom||left==right||bottom>H||top<0||p->VTop>=n||pos[p->VTop][1]!=top)return false;
            if(q.indices.size()+unsigned(bottom-top)>65504)return false;
            auto& rp=q.polys[id];rp={};rp.FirstXSpan=q.indices.size();rp.YTop=top;rp.YBot=bottom;
            rp.XMin=W;rp.XMax=0;rp.Attr=p->Attr;
            const bool useTex=!p->IsShadowMask&&(meta.DispCnt&1u)&&((p->TexParam>>26)&7u);
            const unsigned mode=(p->Attr>>4)&3u;
            rp.Variant=p->IsShadowMask?3:mode==2?((meta.DispCnt&2u)?2:1):0;
            if(useTex){
                if(!lookup)return reject("texture lookup unavailable");
                rp.Variant=mode==2?((meta.DispCnt&2u)?7:6):mode==1?4:5;
                ++textured;
                const uint64_t key=uint64_t(p->TexParam)|(uint64_t(p->TexPalette)<<32);
                auto it=q.atlasOffsets.find(key);
                if(it==q.atlasOffsets.end()){
                    const auto tx=lookup(p->TexParam,p->TexPalette);
                    const unsigned width=tx.width,height=tx.height;
                    if(!tx.texels||!width||!height||width>1024||height>1024||
                       (width&(width-1))||(height&(height-1))||
                       (tx.paletted&&!tx.palette))return reject("invalid decoded texture");
                    const size_t n=size_t(width)*height;
                    if(q.atlas.size()+3+n>2u*1024*1024)return reject("texture atlas budget");
                    const U offset=U(q.atlas.size());
                    q.atlas.push_back(width);q.atlas.push_back(height);q.atlas.push_back(p->TexParam);
                    if(tx.paletted){
                        auto* idx=static_cast<const uint8_t*>(tx.texels);
                        for(size_t j=0;j<n;j++)q.atlas.push_back(tx.palette[idx[j]]);
                    }else{
                        auto* colors=static_cast<const U*>(tx.texels);
                        q.atlas.insert(q.atlas.end(),colors,colors+n);
                    }
                    it=q.atlasOffsets.emplace(key,offset).first;
                }
                rp.TextureLayer=float(it->second);
            }
            std::vector<uint16_t> rows[2];
            for(int side=0;side<2;side++){
                rows[side].assign(bottom-top,0xffff);
                int dir=(p->FacingView?1:-1)*(side?-1:1);
                unsigned cur=p->VTop;
                for(unsigned edge=0;edge<n;edge++){
                    unsigned next=unsigned((int(cur)+dir+int(n))%int(n));
                    int a=pos[cur][1],b=pos[next][1];
                    if(b<a){if(a==bottom)break;return false;}
                    if(b>a){
                        if(q.ys.size()>=12288)return false;
                        const auto ix=uint16_t(q.ys.size());q.ys.emplace_back();
                        SetupYSpan(&rp,&q.ys.back(),p,int(cur),int(next),side,pos);
                        for(int y=a;y<b;y++){
                            auto& dest=rows[side][y-top];
                            if(dest!=0xffff)return false;
                            dest=ix;
                        }
                    }
                    cur=next;if(pos[cur][1]==bottom)break;
                }
            }
            for(int y=top;y<bottom;y++){
                auto l=rows[0][y-top],r=rows[1][y-top];
                if(l==0xffff||r==0xffff)return false;
                q.indices.push_back({uint16_t(id),l,r,uint16_t(y)});
            }
            const int x0=std::max(0,left-1)/8,x1=std::min(W-1,right+1)/8;
            const int y0=top/8,y1=(bottom-1)/8;
            for(int ty=y0;ty<=y1;ty++)for(int tx=x0;tx<=x1;tx++){
                if(++q.total>workLimit)return false;
                tiles[ty*tw+tx].push_back(uint16_t(id));
            }
        }
        if(!q.total||q.indices.empty())return false;
        // Pad the span dispatch with valid duplicate records; no out-of-bounds loads.
        while(q.indices.size()%32)q.indices.push_back(q.indices.back());
        constexpr unsigned header=256*4+256+4;
        const unsigned coarse=header,mask=coarse+tileCount*2,offset=mask+tileCount*64;
        q.bin.assign(offset+tileCount*64,0);
        U workIndex=0;
        for(int t=0;t<tileCount;t++){
            int prev=-1;
            for(U id:tiles[t]){
                const int group=int(id/32);
                if(group!=prev){q.bin[offset+t*64+group]=workIndex;prev=group;}
                q.bin[mask+t*64+group]|=1u<<(id&31);
                q.bin[coarse+t*2+group/32]|=1u<<(group&31);
                const U xy=U((t%tw)*8)|(U((t/tw)*8)<<16);
                groups[q.polys[id].Variant].push_back({xy,id|(workIndex<<11)});
                ++workIndex;
            }
        }
        if(workIndex!=q.total)return false;
        q.work.resize(maxWork+q.total);
        U sorted=0;
        for(unsigned v=0;v<8;v++){
            q.bin[256*4+v]=sorted;q.counts[v]=groups[v].size();
            std::copy(groups[v].begin(),groups[v].end(),q.work.begin()+maxWork+sorted);
            sorted+=q.counts[v];
        }
        return sorted==q.total;
    }
public:
    bool disabled()const{return dead;}
    ~Renderer(){
        if(initialized&&context&&current()){
            for(U p:programs)if(p)glDeleteProgram(p);
            if(buffers[0])glDeleteBuffers(BUFS,buffers);
            if(tex[0])glDeleteTextures(2,tex);
            eglMakeCurrent(display,nullptr,nullptr,nullptr);
        }
        if(context&&eglDestroyContext)eglDestroyContext(display,context);
        if(display&&eglTerminate)eglTerminate(display);
        if(lib)dlclose(lib);
    }
    const char* fallbackReason()const{return reason;}
    double submissionMs()const{return submitMs;}
    double readbackMs()const{return readMs;}
    unsigned texturedPolygons()const{return textured;}
    bool submit(Polygon*const* list,unsigned count,Meta meta,int scale,const TextureLookup& lookup={},unsigned filter=0,bool polygonAA=false) {
        if(pending)return fail("unconsumed GPU frame");
        const auto start=std::chrono::steady_clock::now();
        reason="geometry or work budget";textured=0;submitMs=0;readMs=0;
        if(dead||(scale!=1&&scale!=2))return false;
        if(W&&W!=320*scale)return fail("unexpected resolution change");
        W=320*scale;H=240*scale;
        Prepared q;
        if(!prepare(q,list,count,meta,scale,lookup))return false;
        if(!load()||!current())return fail("make current");
        Release release{*this};
        if(!initGL())return false;
        if(textured&&storageBlocks<8)return reject("insufficient texture SSBO bindings");
        meta.NumPolygons=count;
        const size_t pixels=size_t(W)*H;
        upload(POLY,q.polys.size()*sizeof(RenderPolygon),q.polys.data());
        upload(XS,q.indices.size()*sizeof(SpanSetupX));
        upload(YS,q.ys.size()*sizeof(SpanSetupY),q.ys.data());
        upload(INDICES,q.indices.size()*sizeof(SetupIndices),q.indices.data());
        upload(BIN,q.bin.size()*sizeof(U),q.bin.data());
        upload(WORK,q.work.size()*sizeof(q.work[0]),q.work.data());
        const size_t tileBytes=size_t(q.total)*64*sizeof(U);
        upload(COL,tileBytes);upload(DEP,tileBytes);upload(ATTR,tileBytes);
        upload(RESULT,pixels*6*sizeof(U));upload(OUTPUT,pixels*sizeof(U));
        upload(META,sizeof(meta),&meta);
        if(textured)upload(ATLAS,q.atlas.size()*sizeof(U),q.atlas.data());
        if(glGetError())return fail("buffer allocation");
        bind(POLY,0);bind(XS,1);bind(YS,2);bind(INDICES,3);
        bind(RESULT,5);bind(BIN,6);bind(WORK,7);bind(META,0);
        const unsigned wb=q.wbuffer?1:0;
        if(!dispatch(wb,U(q.indices.size()/32)))return false;
        bind(COL,2);bind(DEP,3);bind(ATTR,4);
        for(unsigned v=0;v<8;v++){
            const unsigned shader[]={5,7,9,19,11,13,15,17};
            if(v==4&&textured)bind(ATLAS,5);
            if(q.counts[v]&&!dispatch(shader[v]+wb,1,1,q.counts[v],int(v),filter))return false;
        }
        if(textured)bind(RESULT,5);
        if(!dispatch(3+wb,W/8,H/8))return false;
        bind(OUTPUT,0);
        const unsigned effects=((meta.DispCnt&(1u<<4))?4:0)|((meta.DispCnt&(1u<<7))?2:0)|((meta.DispCnt&(1u<<5))?1:0);
        if(!dispatch(25+effects,W/32,H))return false;
        pendingAA=polygonAA;
        if(polygonAA) {
            upload(AAOUTPUT,pixels*sizeof(U));
            bind(AAOUTPUT,1);
            if(!dispatch(33,W/32,H))return false;
        }
        glMemoryBarrier(0x200);
        glFlush();
        if(glGetError())return fail("GPU submit");
        pending=true;reason="none";
        submitMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        return true;
    }
    // Consume the same frame at the first dependent bin, not during conversion.
    bool finish(std::vector<U>& result) {
        if(!pending)return false;
        pending=false;
        const auto start=std::chrono::steady_clock::now();
        if(!current())return fail("readback context");
        Release release{*this};
        const size_t pixels=size_t(W)*H;
        glBindBuffer(SSBO,buffers[pendingAA?AAOUTPUT:OUTPUT]);
        auto* mapped=static_cast<const U*>(glMapBufferRange(SSBO,0,Z(pixels*sizeof(U)),1));
        if(!mapped)return fail("GPU native readback");
        result.resize(pixels);std::memcpy(result.data(),mapped,pixels*sizeof(U));
        if(!glUnmapBuffer(SSBO)||glGetError())return fail("GPU readback error");
        readMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
        return true;
    }
    bool render(Polygon*const* list,unsigned count,Meta meta,int scale,std::vector<U>& result,const TextureLookup& lookup={},unsigned filter=0) {
        return submit(list,count,meta,scale,lookup,filter)&&finish(result);
    }
};
}
