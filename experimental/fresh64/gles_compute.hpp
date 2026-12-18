#pragma once
// Linux EGL/GLES runtime ABI. Keep the handheld executable usable on images
// without an ES 3.1 driver. Never issue GL calls against SDL's render context.
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <cstdint>
#include <cstddef>
#include <dlfcn.h>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace fresh64::rdp {
class ComputeDevice {
    using U=unsigned;
    using Handle=void*;
    using Size=std::ptrdiff_t;
    Handle egl=nullptr,gl=nullptr,display=nullptr,context=nullptr,surface=nullptr;
    U program=0,buffers[2]{};
    Size capacity[2]{};
    bool initialized=false;
    std::string driver;
    bool boardGpu=false;
    static constexpr U storage=0x90d2;
#define MICHAEL_EGL(X) \
    X(Handle,eglGetDisplay,Handle) X(U,eglInitialize,Handle,int*,int*) \
    X(U,eglBindAPI,U) X(U,eglQueryAPI) X(Handle,eglGetCurrentDisplay) \
    X(Handle,eglGetCurrentSurface,int) X(Handle,eglGetCurrentContext) \
    X(U,eglChooseConfig,Handle,const int*,Handle*,int,int*) \
    X(Handle,eglCreateContext,Handle,Handle,Handle,const int*) \
    X(Handle,eglCreatePbufferSurface,Handle,Handle,const int*) \
    X(U,eglMakeCurrent,Handle,Handle,Handle,Handle) \
    X(U,eglDestroySurface,Handle,Handle) X(U,eglDestroyContext,Handle,Handle) \
    X(U,eglTerminate,Handle) X(Handle,eglGetProcAddress,const char*)
#define MICHAEL_GL(X) \
    X(const unsigned char*,glGetString,U) X(U,glGetError) X(void,glGetIntegerv,U,int*) \
    X(U,glCreateShader,U) X(void,glShaderSource,U,int,const char*const*,const int*) \
    X(void,glCompileShader,U) X(void,glGetShaderiv,U,U,int*) X(void,glGetShaderInfoLog,U,int,int*,char*) \
    X(U,glCreateProgram) X(void,glAttachShader,U,U) X(void,glDeleteShader,U) \
    X(void,glLinkProgram,U) X(void,glGetProgramiv,U,U,int*) X(void,glGetProgramInfoLog,U,int,int*,char*) \
    X(void,glUseProgram,U) X(void,glGenBuffers,int,U*) X(void,glBindBuffer,U,U) \
    X(void,glBufferData,U,Size,const void*,U) X(void,glBufferSubData,U,Size,Size,const void*) X(void,glBindBufferBase,U,U,U) \
    X(void,glDispatchCompute,U,U,U) X(void,glMemoryBarrier,U) \
    X(void*,glMapBufferRange,U,Size,Size,U) X(unsigned char,glUnmapBuffer,U)
#define DECL(ret,name,...) ret (*name)(__VA_ARGS__)=nullptr;
    MICHAEL_EGL(DECL)
    MICHAEL_GL(DECL)
#undef DECL
    // Also restore a desktop GL binding, including its distinct read surface.
    struct Binding{
        ComputeDevice& d;
        U api;
        Handle original,draw,read,ctx;
        explicit Binding(ComputeDevice& device):d(device),api(d.eglQueryAPI()),
            original(d.eglGetCurrentDisplay()),draw(d.eglGetCurrentSurface(0x3059)),
            read(d.eglGetCurrentSurface(0x305a)),ctx(d.eglGetCurrentContext()){}
        ~Binding(){
            if(d.display&&d.context&&d.eglGetCurrentContext()==d.context)
                d.eglMakeCurrent(d.display,nullptr,nullptr,nullptr);
            d.eglBindAPI(api);
            if(ctx&&d.eglGetCurrentContext()!=ctx&&!d.eglMakeCurrent(original,draw,read,ctx))
                std::cerr<<"Could not restore EGL presentation context\n";
        }
    };
    void activate(){
        if(!eglBindAPI(0x30a0)||!eglMakeCurrent(display,surface,surface,context))
            throw std::runtime_error("EGL compute context activation failed");
    }
    void check(const char* stage){
        if(auto code=glGetError())throw std::runtime_error(std::string(stage)+" GL error "+std::to_string(code));
    }
public:
    const std::string& name()const{return driver;}
    bool onBoardGpu()const{return boardGpu;}
    enum class Renderer{Software,Board,Other};
    static Renderer classify(std::string name){
        for(char& c:name)c=char(std::tolower(static_cast<unsigned char>(c)));
        for(auto s:{"llvmpipe","softpipe","software rasterizer","swiftshader","swrast","lavapipe"})
            if(name.find(s)!=std::string::npos)return Renderer::Software;
        for(auto s:{"mali","panfrost","panthor"})
            if(name.find(s)!=std::string::npos)return Renderer::Board;
        return Renderer::Other;
    }
    ComputeDevice()=default;
    ComputeDevice(const ComputeDevice&)=delete;
    ComputeDevice& operator=(const ComputeDevice&)=delete;
    ~ComputeDevice(){
        // The private context owns the program, shader and all buffer objects.
        if(context)eglDestroyContext(display,context);
        if(surface)eglDestroySurface(display,surface);
        if(initialized)eglTerminate(display);
        if(gl)dlclose(gl);
        if(egl)dlclose(egl);
    }
    void start(const char* shader,bool softwareOk){
        egl=dlopen("libEGL.so.1",RTLD_NOW|RTLD_LOCAL);
        gl=dlopen("libGLESv2.so.2",RTLD_NOW|RTLD_LOCAL);
        if(!egl||!gl)throw std::runtime_error("Missing EGL/GLES libraries");
#define GET_EGL(ret,name,...) name=reinterpret_cast<decltype(name)>(dlsym(egl,#name));if(!name)throw std::runtime_error("Missing " #name);
        MICHAEL_EGL(GET_EGL)
#undef GET_EGL
        Binding save(*this);
        display=save.original;
        if(!display){
            // SDL's software presenter has no current EGL display. Ask Mesa
            // for a render-node display without touching KMS scanout.
            using GetPlatform=Handle(*)(U,Handle,const int*);
            auto platform=reinterpret_cast<GetPlatform>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
            if(platform)display=platform(0x31dd,nullptr,nullptr); // EGL_PLATFORM_SURFACELESS_MESA
            if(!display||!eglInitialize(display,nullptr,nullptr)){
                display=eglGetDisplay(nullptr);
                if(!display||!eglInitialize(display,nullptr,nullptr))
                    throw std::runtime_error("No usable EGL display");
            }
            initialized=true;
        }
        if(!eglBindAPI(0x30a0))throw std::runtime_error("OpenGL ES unavailable");
        // KMS/GBM may expose only window-capable configs. A compute-only
        // context needs no default framebuffer. Try a surfaceless binding
        // on that display when a pbuffer is unavailable.
        const int attrs[]={0x3098,3,0x3038},size[]={0x3057,1,0x3056,1,0x3038};
        for(int surfaceBits:{1,0}){
#ifdef FRESH64_TEST_SURFACELESS
            if(surfaceBits)continue;
#endif
            const int configAttrs[]={0x3033,surfaceBits,0x3040,0x40,0x3038};
            Handle config=nullptr;int count=0;
            if(!eglChooseConfig(display,configAttrs,&config,1,&count)||!count)continue;
            context=eglCreateContext(display,config,nullptr,attrs);
            if(!context)continue;
            if(surfaceBits)surface=eglCreatePbufferSurface(display,config,size);
            if(eglMakeCurrent(display,surface,surface,context))break;
            if(surface){eglDestroySurface(display,surface);surface=nullptr;}
            eglDestroyContext(display,context);context=nullptr;
        }
        if(!context)throw std::runtime_error("No usable pbuffer or surfaceless ES 3 context");
#define GET_GL(ret,name,...) {auto addr=dlsym(gl,#name);if(!addr)addr=eglGetProcAddress(#name);if(!addr)throw std::runtime_error("Missing " #name);name=reinterpret_cast<decltype(name)>(addr);}
        MICHAEL_GL(GET_GL)
#undef GET_GL
#undef MICHAEL_EGL
#undef MICHAEL_GL
        int major=0,minor=0;
        glGetIntegerv(0x821b,&major);glGetIntegerv(0x821c,&minor);
        auto name=glGetString(0x1f01);
        if(!name)throw std::runtime_error("Missing renderer string");
        driver=reinterpret_cast<const char*>(name);
        std::cerr<<"RDP OpenGL ES "<<major<<"."<<minor<<" renderer="<<driver<<" binding="<<(surface?"pbuffer":"surfaceless")<<'\n';
        if(major<3||(major==3&&minor<1))throw std::runtime_error("OpenGL ES 3.1 required");
        const auto kind=classify(driver);
        if(!softwareOk&&kind==Renderer::Software)throw std::runtime_error("Software OpenGL device");
        boardGpu=kind==Renderer::Board;
        const U compute=glCreateShader(0x91b9);
        glShaderSource(compute,1,&shader,nullptr);glCompileShader(compute);
        int ok=0;char log[2048]{};
        glGetShaderiv(compute,0x8b81,&ok);
        if(!ok){glGetShaderInfoLog(compute,sizeof log,nullptr,log);throw std::runtime_error(std::string("Compute compile: ")+log);}
        program=glCreateProgram();glAttachShader(program,compute);glDeleteShader(compute);
        glLinkProgram(program);glGetProgramiv(program,0x8b82,&ok);
        if(!ok){glGetProgramInfoLog(program,sizeof log,nullptr,log);throw std::runtime_error(std::string("Compute link: ")+log);}
        glUseProgram(program);glGenBuffers(2,buffers);
        check("Compute setup");
    }
    void dispatch(const std::vector<uint32_t>& packet,unsigned groups,std::vector<uint32_t>& result){
        if(!groups||groups>65535||packet.size()>(1u<<24))throw std::runtime_error("Compute batch bounds");
        Binding save(*this);activate();
        // Reuse both SSBOs. Mapping the preceding batch has already
        // synchronized these objects, so no orphan or fence per draw is needed.
        const Size bytes=Size(result.size()*4),input=Size(packet.size()*4);
        for(U i=0;i<2;++i){
            glBindBuffer(storage,buffers[i]);
            const Size required=i?bytes:input;
            if(capacity[i]<required){
                Size grow=4096;
                while(grow<required)grow*=2;
                glBufferData(storage,grow,nullptr,i?0x88e9:0x88e8); // DYNAMIC_READ / DRAW
                glBindBufferBase(storage,i,buffers[i]);
                capacity[i]=grow;
            }
            if(!i)glBufferSubData(storage,0,input,packet.data());
        }
        check("Buffer allocation");
        glDispatchCompute(groups,1,1);
        glMemoryBarrier(0x0200); // BUFFER_UPDATE_BARRIER_BIT before CPU mapping
        check("Dispatch");
        auto data=glMapBufferRange(storage,0,bytes,1);
        if(!data)throw std::runtime_error("Cannot map compute output");
        // Stage before committing any guest writes. An invalid unmap can
        // then replay the entire batch on the CPU without blending twice.
        std::memcpy(result.data(),data,bytes);
        if(!glUnmapBuffer(storage))throw std::runtime_error("Lost compute output");
        check("Readback");
    }
};
}
