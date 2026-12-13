// Azeez DS GPU bring-up: standalone, no ROM, no guest or display state changes.
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <dlfcn.h>
#include <chrono>
#include <vector>
#include "azeez-ds-gles-shaders.h"
namespace azgpu {
using U=uint32_t; using I=int32_t; using P=void*; using Z=std::ptrdiff_t;
static inline int run(bool shaderMatrix=false) {
    // Prefer Mesa's hardware surfaceless platform. Never count software GL as Mali.
    P egl=dlopen("libEGL.so.1",RTLD_NOW|RTLD_LOCAL);
    if(!egl) egl=dlopen("libEGL.so",RTLD_NOW|RTLD_LOCAL);
    if(!egl) { puts("FAIL: EGL unavailable"); return 1; }
    #define E(ret,n,...) auto n=reinterpret_cast<ret(*)(__VA_ARGS__)>(dlsym(egl,#n)); if(!n){puts("FAIL: " #n);return 1;}
    E(P,eglGetProcAddress,const char*)
    E(P,eglGetDisplay,P)
    E(U,eglInitialize,P,I*,I*)
    E(U,eglBindAPI,U)
    E(U,eglChooseConfig,P,const I*,P*,I,I*)
    E(P,eglCreateContext,P,P,P,const I*)
    E(U,eglMakeCurrent,P,P,P,P)
    E(U,eglDestroyContext,P,P)
    E(U,eglTerminate,P)
    auto platform=reinterpret_cast<P(*)(U,P,const I*)>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    P d=platform?platform(0x31DD,nullptr,nullptr):nullptr;
    I maj=0,min=0;
    if(!d||!eglInitialize(d,&maj,&min)) {d=eglGetDisplay(nullptr); if(!d||!eglInitialize(d,&maj,&min)){puts("FAIL: no EGL display");return 1;}}
    const I attrs[]={0x3040,0x40,0x3033,1,0x3038}, ca[]={0x3098,3,0x3038};
    P cfg=nullptr; I count=0;
    if(!eglBindAPI(0x30A0)||!eglChooseConfig(d,attrs,&cfg,1,&count)||!count){puts("FAIL: no GLES3 config");return 1;}
    P ctx=eglCreateContext(d,cfg,nullptr,ca);
    if(!ctx||!eglMakeCurrent(d,nullptr,nullptr,ctx)){puts("FAIL: surfaceless GLES3 context");return 1;}
    #define G(ret,n,...) auto n=reinterpret_cast<ret(*)(__VA_ARGS__)>(eglGetProcAddress(#n)); if(!n){puts("FAIL: " #n);return 1;}
    G(const unsigned char*,glGetString,U)
    G(void,glGetIntegerv,U,I*)
    G(U,glCreateShader,U)
    G(void,glShaderSource,U,I,const char*const*,const I*)
    G(void,glCompileShader,U)
    G(void,glGetShaderiv,U,U,I*)
    G(void,glGetShaderInfoLog,U,I,I*,char*)
    G(U,glCreateProgram)
    G(void,glAttachShader,U,U)
    G(void,glLinkProgram,U)
    G(void,glGetProgramiv,U,U,I*)
    G(void,glGetProgramInfoLog,U,I,I*,char*)
    G(void,glUseProgram,U)
    G(void,glGenBuffers,I,U*)
    G(void,glBindBuffer,U,U)
    G(void,glBufferData,U,Z,const void*,U)
    G(void,glBindBufferBase,U,U,U)
    G(void,glDispatchCompute,U,U,U)
    G(void,glMemoryBarrier,U)
    G(void,glFinish)
    G(P,glMapBufferRange,U,Z,Z,U)
    G(unsigned char,glUnmapBuffer,U)
    G(U,glGetError)
    G(void,glUniform2i,I,I,I)
    G(I,glGetUniformLocation,U,const char*)
    G(void,glGenTextures,I,U*)
    G(void,glBindTexture,U,U)
    G(void,glTexParameteri,U,U,I)
    G(void,glTexImage2D,U,I,I,I,I,I,U,U,const void*)
    G(void,glUniform1i,I,I)
    G(void,glDeleteTextures,I,const U*)
    G(void,glDeleteBuffers,I,const U*)
    G(void,glDeleteProgram,U)
    G(void,glDeleteShader,U)
    const char* version=(const char*)glGetString(0x1F02);
    const char* renderer=(const char*)glGetString(0x1F01);
    printf("EGL %d.%d | GLES %s | renderer %s\n",maj,min,version?version:"?",renderer?renderer:"?");
    if(!renderer||(!strstr(renderer,"Mali")&&!strstr(renderer,"mali")&&!strstr(renderer,"Panfrost"))){puts("FAIL: not a Mali/Panfrost hardware renderer");return 1;}
    I gm=0,gn=0; glGetIntegerv(0x821B,&gm);glGetIntegerv(0x821C,&gn);
    if(gm<3||(gm==3&&gn<1)){puts("FAIL: GLES 3.1 compute unavailable");return 1;}
    if(shaderMatrix) {
        // This checks the actual melonDS compute programs, not a simplified triangle substitute.
        I blocks=0,bindings=0,invocations=0;
        glGetIntegerv(0x90DB,&blocks); // GL_MAX_COMPUTE_SHADER_STORAGE_BLOCKS
        glGetIntegerv(0x90DD,&bindings); // GL_MAX_SHADER_STORAGE_BUFFER_BINDINGS
        glGetIntegerv(0x90EB,&invocations); // GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS
        printf("GPU resource limits: compute SSBOs=%d bindings=%d workgroup=%d\n",blocks,bindings,invocations);
        G(void,glTexStorage2D,U,I,U,I,I)
        G(void,glBindImageTexture,U,U,I,unsigned char,I,U,U)
        G(void,glGenFramebuffers,I,U*)
        G(void,glBindFramebuffer,U,U)
        G(void,glFramebufferTexture2D,U,U,U,U,I)
        G(U,glCheckFramebufferStatus,U)
        G(void,glReadPixels,I,I,I,I,U,U,P)
        G(void,glDeleteFramebuffers,I,const U*)
        // Execute the upstream unmodified final resolve kernel using
        // deterministic DS-format 6-bit RGB / 5-bit alpha data.
        // Readback is deliberately confined to the diagnostic.
        auto checkResolve=[&](U program,int w,int h) {
            const size_t n=size_t(w)*h;
            std::vector<U> input(n*6,0);
            for(size_t j=0;j<n;++j)
                input[j]=U(j&63u)|(U((j>>3)&63u)<<8)|(U((j>>7)&63u)<<16)|(U((j>>11)&31u)<<24);
            U buffer=0,tex=0,fbo=0;
            glGenBuffers(1,&buffer);glBindBuffer(0x90D2,buffer);
            glBufferData(0x90D2,Z(input.size()*sizeof(U)),input.data(),0x88E4);
            glBindBufferBase(0x90D2,5,buffer);
            glGenTextures(1,&tex);glBindTexture(0x0DE1,tex);
            glTexStorage2D(0x0DE1,1,0x8058,w,h);
            glBindImageTexture(0,tex,0,0,0,0x88B9,0x8058);
            glUseProgram(program);
            auto start=std::chrono::steady_clock::now();
            glDispatchCompute(U(w/32),U(h),1);
            glMemoryBarrier(0x20|0x400);glFinish();
            const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();
            glGenFramebuffers(1,&fbo);glBindFramebuffer(0x8D40,fbo);
            glFramebufferTexture2D(0x8D40,0x8CE0,0x0DE1,tex,0);
            bool good=glCheckFramebufferStatus(0x8D40)==0x8CD5;
            std::vector<unsigned char> pixels(n*4);
            if(good)glReadPixels(0,0,w,h,0x1908,0x1401,pixels.data());
            size_t bad=0;
            if(good)for(size_t j=0;j<n;++j)for(unsigned c=0;c<4;++c) {
                const unsigned max=c==3?31:63;
                const unsigned val=(input[j]>>(c*8))&max;
                const int expected=int((val*255+max/2)/max);
                if(abs(int(pixels[j*4+c])-expected)>1)++bad;
            }
            good=good&&!bad&&!glGetError();
            printf("%dx%d actual melonDS final resolve: %s, %.3f ms, %zu mismatched channels\n",w,h,good?"PASS":"FAIL",ms,bad);
            glBindFramebuffer(0x8D40,0);glDeleteFramebuffers(1,&fbo);
            glBindImageTexture(0,0,0,0,0,0x88B9,0x8058);
            glDeleteTextures(1,&tex);glDeleteBuffers(1,&buffer);
            return good;
        };
        unsigned passed=0,resolved=0;
        for(int scale=1;scale<=2;++scale) for(unsigned i=0;i<33;++i) {
            const auto code=azgles::source(i,320*scale,240*scale);
            const char* ptr=code.c_str();
            U shader=glCreateShader(0x91B9);glShaderSource(shader,1,&ptr,nullptr);glCompileShader(shader);
            I status=0;char msg[8192]={};
            glGetShaderiv(shader,0x8B81,&status);
            if(!status) glGetShaderInfoLog(shader,sizeof msg,nullptr,msg);
            else {
                U program=glCreateProgram();glAttachShader(program,shader);glLinkProgram(program);
                glGetProgramiv(program,0x8B82,&status);
                if(!status)glGetProgramInfoLog(program,sizeof msg,nullptr,msg);
                else if(i==25 && checkResolve(program,320*scale,240*scale))++resolved;
                glDeleteProgram(program);
            }
            printf("%dx%d shader %02u: %s %s\n",320*scale,240*scale,i,status?"PASS":"FAIL",msg);
            if(status)++passed;
            glDeleteShader(shader);
        }
        eglMakeCurrent(d,nullptr,nullptr,nullptr);eglDestroyContext(d,ctx);eglTerminate(d);
        printf("Mali native shader compile/link: %u/66. Not gameplay FPS.\n",passed);
        printf("Actual GPU final resolve: %u/2. Diagnostic only.\n",resolved);
        return passed==66&&resolved==2?0:1;
    }
    // Ordered overlapping triangles, integer edge tests and depth comparison.
    // 2x2 texture sampling exercises hardware bilinear independently.
    const char* src=R"GLSL(#version 310 es
precision highp float;
precision highp int;
layout(local_size_x=8,local_size_y=8) in;
layout(std430,binding=0) buffer Frame { uint pixel[]; };
uniform ivec2 size;
uniform sampler2D tex;
int edge(ivec2 a,ivec2 b,ivec2 p){ivec2 d=b-a,q=p-a;return d.x*q.y-d.y*q.x;}
void main(){
 ivec2 p=ivec2(gl_GlobalInvocationID.xy);
 if(any(greaterThanEqual(p,size)))return;
 ivec2 q=p*ivec2(640,480)/size;
 uint c=0u; int depth=1000;
 for(int i=0;i<16;i++){
  ivec2 a=ivec2(i*19,12+i*7),b=a+ivec2(320,35),d=a+ivec2(48,280);
  int z=(i*37)%101;
  if(edge(a,b,q)>=0&&edge(b,d,q)>=0&&edge(d,a,q)>=0&&z<depth){depth=z;c=uint(i+1);}
 }
 uint filterValue=uint(round(textureLod(tex,vec2(0.5),0.0).r*255.0));
 pixel[p.y*size.x+p.x]=c|(uint(depth)<<8)|(filterValue<<24);
}
)GLSL";
    U sh=glCreateShader(0x91B9);glShaderSource(sh,1,&src,nullptr);glCompileShader(sh);
    I ok=0;char log[4096]={};glGetShaderiv(sh,0x8B81,&ok);
    if(!ok){glGetShaderInfoLog(sh,sizeof log,nullptr,log);printf("FAIL: shader: %s\n",log);return 1;}
    U program=glCreateProgram();glAttachShader(program,sh);glLinkProgram(program);glGetProgramiv(program,0x8B82,&ok);
    if(!ok){glGetProgramInfoLog(program,sizeof log,nullptr,log);printf("FAIL: link: %s\n",log);return 1;}
    glUseProgram(program);
    U tex=0;glGenTextures(1,&tex);glBindTexture(0x0DE1,tex);
    glTexParameteri(0x0DE1,0x2801,0x2601);glTexParameteri(0x0DE1,0x2800,0x2601);
    glTexParameteri(0x0DE1,0x2802,0x812F);glTexParameteri(0x0DE1,0x2803,0x812F);
    const unsigned char colors[]={0,0,0,255,255,0,0,255,255,0,0,255,0,0,0,255};
    glTexImage2D(0x0DE1,0,0x8058,2,2,0,0x1908,0x1401,colors);
    glUniform1i(glGetUniformLocation(program,"tex"),0);
    U buf=0;glGenBuffers(1,&buf);
    for(int scale=1;scale<=2;scale++){
        const int w=320*scale,h=240*scale;const Z bytes=Z(w)*h*4;
        glBindBuffer(0x90D2,buf);glBufferData(0x90D2,bytes,nullptr,0x88E8);glBindBufferBase(0x90D2,0,buf);
        glUniform2i(glGetUniformLocation(program,"size"),w,h);
        auto dispatch=[&]{glDispatchCompute((w+7)/8,(h+7)/8,1);glMemoryBarrier(0x2000|0x0200);glFinish();};
        dispatch();
        if(glGetError()){puts("FAIL: compute dispatch");return 1;}
        const auto begin=std::chrono::steady_clock::now();
        for(int f=0;f<60;f++)dispatch();
        const double ms=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-begin).count()/60;
        const U* p=(const U*)glMapBufferRange(0x90D2,0,bytes,1);
        if(!p){puts("FAIL: SSBO readback");return 1;}
        unsigned bad=0;
        auto edge=[](int ax,int ay,int bx,int by,int x,int y){return (bx-ax)*(y-ay)-(by-ay)*(x-ax);};
        for(int y=0;y<h;y++)for(int x=0;x<w;x++){
            int qx=x*640/w,qy=y*480/h,depth=1000;U c=0;
            for(int i=0;i<16;i++){
                int a=i*19,b=12+i*7,z=i*37%101;
                if(edge(a,b,a+320,b+35,qx,qy)>=0&&edge(a+320,b+35,a+48,b+280,qx,qy)>=0&&edge(a+48,b+280,a,b,qx,qy)>=0&&z<depth){depth=z;c=i+1;}
            }
            U v=p[y*w+x],f=v>>24;
            if((v&0xffffff)!=(c|(U(depth)<<8))||(f!=127&&f!=128))++bad;
        }
        glUnmapBuffer(0x90D2);
        printf("%dx%d: %.3f ms/dispatch, %u/%d mismatched pixels\n",w,h,ms,bad,w*h);
        if(bad||glGetError()){puts("FAIL: GPU/reference mismatch or GL error");return 1;}
    }
    glDeleteBuffers(1,&buf);glDeleteTextures(1,&tex);glDeleteProgram(program);glDeleteShader(sh);
    eglMakeCurrent(d,nullptr,nullptr,nullptr);eglDestroyContext(d,ctx);eglTerminate(d);
    puts("PASS: Mali compute triangle/depth and bilinear microbenchmark; not full DS rendering or FPS");
    return 0;
    #undef E
    #undef G
}
}
