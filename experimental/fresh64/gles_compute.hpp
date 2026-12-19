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
    U program=0,buffers[2]{},residentTexture=0,residentFbo=0;
    U linkedShadeProgram=0,linkedShadeBuffer=0,shadeTieBuffer=0;
    Size linkedShadeCapacity=0;
    // Cartridge plane cache. Each slot retains its SSBO across draws;
    // changing planes never copies the shaded fragment buffer.
    struct Plane {U buffer=0;Size capacity=0;};
    Plane residentPlanes[8]{};
    unsigned residentPlane=0;
    Plane shadePlanes[5]{};
    unsigned shadePlane=0;
    U residentDelta=0;
    Plane backupPlanes[2]{};
    Plane readyPlanes[8]{};
    Size residentDeltaCapacity=0;
    uint64_t precisionBytes=0;
    static constexpr U maxShadeTies=32768;
    unsigned residentW=0,residentH=0;
    Handle shareWith=nullptr,scanoutReady=nullptr,scanoutConsumed=nullptr;
    Size capacity[2]{};
    bool initialized=false,scanoutPublished=false;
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
    X(void,glCopyBufferSubData,U,U,Size,Size,Size) X(void,glBufferData,U,Size,const void*,U) X(void,glBufferSubData,U,Size,Size,const void*) X(void,glBindBufferBase,U,U,U) \
    X(void,glDispatchCompute,U,U,U) X(void,glMemoryBarrier,U) \
    X(void*,glMapBufferRange,U,Size,Size,U) X(unsigned char,glUnmapBuffer,U) \
    X(void,glGenTextures,int,U*) X(void,glBindTexture,U,U) \
    X(void,glTexStorage2D,U,int,U,int,int) X(void,glTexParameteri,U,U,int) \
    X(void,glBindImageTexture,U,U,int,unsigned char,int,U,U) \
    X(void,glGenFramebuffers,int,U*) X(void,glBindFramebuffer,U,U) \
    X(void,glFramebufferTexture2D,U,U,U,U,int) X(U,glCheckFramebufferStatus,U) \
    X(void,glReadPixels,int,int,int,int,U,U,void*) \
    X(void,glDeleteFramebuffers,int,const U*) X(void,glDeleteTextures,int,const U*) \
    X(void,glBlitFramebuffer,int,int,int,int,int,int,int,int,U,U) \
    X(Handle,glFenceSync,U,U) X(void,glWaitSync,Handle,U,uint64_t) \
    X(void,glDeleteSync,Handle) X(void,glFlush) \
    X(unsigned char,glIsEnabled,U) X(void,glEnable,U) X(void,glDisable,U)
#define DECL(ret,name,...) ret (*name)(__VA_ARGS__)=nullptr;
    MICHAEL_EGL(DECL)
    MICHAEL_GL(DECL)
#undef DECL
    // Also restore a desktop GL binding, including its distinct read surface.
    struct Binding{
        ComputeDevice& d;
        U api;
        Handle original,draw,read,ctx;
        bool nested;
        explicit Binding(ComputeDevice& device):d(device),api(d.eglQueryAPI()),
            original(d.eglGetCurrentDisplay()),draw(d.eglGetCurrentSurface(0x3059)),
            read(d.eglGetCurrentSurface(0x305a)),ctx(d.eglGetCurrentContext()),
            nested(ctx&&ctx==d.context&&original==d.display&&draw==d.surface&&read==d.surface&&api==0x30a0){}
        ~Binding(){
            if(nested)return;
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
        // Shared textures and syncs survive context destruction, so release
        // those explicitly while their owner is available.
        if(context&&residentTexture){
            Binding save(*this);
            if(eglBindAPI(0x30a0)&&eglMakeCurrent(display,surface,surface,context)){
                if(scanoutReady)glDeleteSync(scanoutReady);
                if(scanoutConsumed)glDeleteSync(scanoutConsumed);
                glDeleteTextures(1,&residentTexture);
            }
        }
        if(context)eglDestroyContext(display,context);
        if(surface)eglDestroySurface(display,surface);
        if(initialized)eglTerminate(display);
        if(gl)dlclose(gl);
        if(egl)dlclose(egl);
    }
    void start(const char* shader,bool softwareOk,bool shareCurrent=false){
        egl=dlopen("libEGL.so.1",RTLD_NOW|RTLD_LOCAL);
        gl=dlopen("libGLESv2.so.2",RTLD_NOW|RTLD_LOCAL);
        if(!egl||!gl)throw std::runtime_error("Missing EGL/GLES libraries");
#define GET_EGL(ret,name,...) name=reinterpret_cast<decltype(name)>(dlsym(egl,#name));if(!name)throw std::runtime_error("Missing " #name);
        MICHAEL_EGL(GET_EGL)
#undef GET_EGL
        Binding save(*this);
        display=save.original;
        if(shareCurrent){
            if(!display||!save.ctx)throw std::runtime_error("No current display context to share");
            shareWith=save.ctx;
        }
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
            context=eglCreateContext(display,config,shareWith,attrs);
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
        program=makeProgram(shader);
        glUseProgram(program);glGenBuffers(2,buffers);
        check("Compute setup");
    }
private:
    U makeProgram(const char* shader){
        const U compute=glCreateShader(0x91b9);
        glShaderSource(compute,1,&shader,nullptr);glCompileShader(compute);
        int ok=0;char log[2048]{};
        glGetShaderiv(compute,0x8b81,&ok);
        if(!ok){glGetShaderInfoLog(compute,sizeof log,nullptr,log);throw std::runtime_error(std::string("Compute compile: ")+log);}
        const U compiled=glCreateProgram();glAttachShader(compiled,compute);glDeleteShader(compute);
        glLinkProgram(compiled);glGetProgramiv(compiled,0x8b82,&ok);
        if(!ok){glGetProgramInfoLog(compiled,sizeof log,nullptr,log);throw std::runtime_error(std::string("Compute link: ")+log);}
        return compiled;
    }
    void dispatchBound(const std::vector<uint32_t>& packet,unsigned groups,Size bytes,unsigned barriers,
                       U output=0,Size* outputCapacity=nullptr){
        if(!groups||groups>65535||packet.size()>(1u<<24))throw std::runtime_error("Compute batch bounds");
        const Size input=Size(packet.size()*4);
        for(U i=0;i<2;++i){
            const U buffer=i&&output?output:buffers[i];
            auto& allocated=i&&outputCapacity?*outputCapacity:capacity[i];
            glBindBuffer(storage,buffer);
            const Size required=i?bytes:input;
            const bool needsBinding=allocated<required||(i&&linkedShadeProgram);
            if(allocated<required){
                Size grow=4096;
                while(grow<required)grow*=2;
                glBufferData(storage,grow,nullptr,i?0x88e9:0x88e8);
                allocated=grow;
            }
            // The linked shade and compose passes intentionally reuse slot
            // 1 with distinct output buffers.
            if(needsBinding)glBindBufferBase(storage,i,buffer);
            if(!i)glBufferSubData(storage,0,input,packet.data());
        }
        check("Buffer allocation");
        glDispatchCompute(groups,1,1);
        glMemoryBarrier(barriers);
        check("Dispatch");
    }
public:
    void dispatch(const std::vector<uint32_t>& packet,unsigned groups,std::vector<uint32_t>& result){
        Binding save(*this);if(!save.nested)activate();
        const Size bytes=Size(result.size()*4);
        dispatchBound(packet,groups,bytes,0x0200);
        auto data=glMapBufferRange(storage,0,bytes,1);
        if(!data)throw std::runtime_error("Cannot map compute output");
        // Stage before committing any guest writes. An invalid unmap can
        // then replay the entire batch on the CPU without blending twice.
        std::memcpy(result.data(),data,bytes);
        if(!glUnmapBuffer(storage))throw std::runtime_error("Lost compute output");
        check("Readback");
    }
    // Resident work writes an addressable surface and an RGBA8 scanout
    // texture. Neither submitting nor producing the texture maps a buffer.
    void createResidentOutput(unsigned w,unsigned h){
        if(!w||!h||residentTexture)throw std::runtime_error("Invalid resident output");
        Binding save(*this);if(!save.nested)activate();
        glGenTextures(1,&residentTexture);glBindTexture(0x0de1,residentTexture);
        glTexStorage2D(0x0de1,1,0x8058,int(w),int(h));
        glTexParameteri(0x0de1,0x2801,0x2600);glTexParameteri(0x0de1,0x2800,0x2600);
        glBindImageTexture(0,residentTexture,0,0,0,0x88b9,0x8058);
        check("Resident output setup");
        residentW=w;residentH=h;
    }
    template<class Action>
    void withCurrent(Action&& action){
        Binding save(*this);if(!save.nested)activate();action();
    }
    void shadeToResident(const char* shader,const std::vector<uint32_t>& packet,unsigned groups,unsigned words,bool trackTies){
        if(!residentTexture)throw std::runtime_error("Resident shade target missing");
        Binding save(*this);if(!save.nested)activate();
        if(!linkedShadeProgram){
            linkedShadeProgram=makeProgram(shader);
            glGenBuffers(1,&shadeTieBuffer);glBindBuffer(storage,shadeTieBuffer);
            glBufferData(storage,Size(maxShadeTies+2)*4,nullptr,0x88e9);
        }
        if(!linkedShadeBuffer)glGenBuffers(1,&linkedShadeBuffer);
        const U control[]={0,trackTies?maxShadeTies:0u};
        glBindBuffer(storage,shadeTieBuffer);glBufferSubData(storage,0,sizeof control,control);
        glBindBufferBase(storage,3,shadeTieBuffer);
        glUseProgram(linkedShadeProgram);
        try{
            dispatchBound(packet,groups,Size(words)*4,0x2200,linkedShadeBuffer,&linkedShadeCapacity);
        }catch(...){glUseProgram(program);throw;}
        glUseProgram(program);
        // Ready for the compositor to consume the actual shaded SSBO. No
        // map, memcpy, or CPU-side intermediate color/depth array.
        glBindBufferBase(storage,2,linkedShadeBuffer);
        check("Link shade output to compositor");
    }
    void selectResidentShade(unsigned slot){
        if(slot>=5||!residentTexture)throw std::runtime_error("Resident shade slot");
        if(slot==shadePlane)return;
        Binding save(*this);if(!save.nested)activate();
        shadePlanes[shadePlane]={linkedShadeBuffer,linkedShadeCapacity};
        const auto& next=shadePlanes[slot];
        linkedShadeBuffer=next.buffer;linkedShadeCapacity=next.capacity;shadePlane=slot;
        if(linkedShadeBuffer)glBindBufferBase(storage,2,linkedShadeBuffer);
        check("Select resident shade cache");
    }
    uint64_t shadePrecisionBytes()const{return precisionBytes;}
    bool readShadeTies(std::vector<uint32_t>& ties){
        if(!shadeTieBuffer)throw std::runtime_error("No shade corrections buffer");
        Binding save(*this);if(!save.nested)activate();glBindBuffer(storage,shadeTieBuffer);
        U count=0;
        auto p=glMapBufferRange(storage,0,4,1);
        if(!p)throw std::runtime_error("Shade corrections count unavailable");
        std::memcpy(&count,p,4);precisionBytes+=4;
        if(!glUnmapBuffer(storage))throw std::runtime_error("Lost shade corrections count");
        if(count>maxShadeTies)return false; // Never apply a truncated repair list.
        ties.resize(count);
        if(count){
            p=glMapBufferRange(storage,8,Size(count)*4,1);
            if(!p)throw std::runtime_error("Shade corrections unavailable");
            std::memcpy(ties.data(),p,Size(count)*4);precisionBytes+=Size(count)*4;
            if(!glUnmapBuffer(storage))throw std::runtime_error("Lost shade corrections");
        }
        check("Read sparse shader corrections");
        return true;
    }
    void selectResidentPlane(unsigned plane){
        if(plane>=8||!residentTexture)throw std::runtime_error("Resident plane index");
        if(plane==residentPlane)return;
        Binding save(*this);if(!save.nested)activate();
        residentPlanes[residentPlane]={buffers[1],capacity[1]};
        auto& next=residentPlanes[plane];
        if(!next.buffer)glGenBuffers(1,&next.buffer);
        buffers[1]=next.buffer;capacity[1]=next.capacity;residentPlane=plane;
        if(capacity[1])glBindBufferBase(storage,1,buffers[1]);
        check("Select resident surface");
    }
    void resetResidentStatus(unsigned word,unsigned words=2){
        Binding save(*this);if(!save.nested)activate();
        if(words>4||Size(word+words)*4>capacity[1])throw std::runtime_error("Resident status outside surface");
        const U zero[]={0,0,0,0};
        glBindBuffer(storage,buffers[1]);glBufferSubData(storage,Size(word)*4,Size(words)*4,zero);
        check("Reset resident metadata");
    }
    // Device-local transaction backup. No host mapping or transfer.
    void backupResident(unsigned words,bool restore=false,unsigned slot=0){
        Binding save(*this);if(!save.nested)activate();
        if(slot>=2)throw std::runtime_error("Invalid transaction slot");
        auto& backupBuffer=backupPlanes[slot].buffer;auto& backupCapacity=backupPlanes[slot].capacity;
        const Size bytes=Size(words)*4;
        if(bytes>capacity[1])throw std::runtime_error("Resident backup outside surface");
        if(!backupBuffer)glGenBuffers(1,&backupBuffer);
        glBindBuffer(0x8f37,backupBuffer);
        if(backupCapacity<bytes){
            if(restore)throw std::runtime_error("Missing resident backup");
            glBufferData(0x8f37,bytes,nullptr,0x88e9);backupCapacity=bytes;
        }
        glBindBuffer(0x8f36,restore?backupBuffer:buffers[1]);
        glBindBuffer(0x8f37,restore?buffers[1]:backupBuffer);
        glCopyBufferSubData(0x8f36,0x8f37,0,0,bytes);
        glMemoryBarrier(0x2200);check("Resident transaction copy");
    }
    void bindResidentSource(unsigned slot){
        Binding save(*this);if(!save.nested)activate();
        if(slot>=8||slot==residentPlane||!residentPlanes[slot].buffer)throw std::runtime_error("Invalid resident source");
        glBindBufferBase(storage,3,residentPlanes[slot].buffer);check("Bind resident source");
    }
    void bindReady(unsigned slot,unsigned words){
        Binding save(*this);if(!save.nested)activate();
        if(slot>=8)throw std::runtime_error("Ready snapshot slot");
        auto& ready=readyPlanes[slot];
        if(!ready.buffer)glGenBuffers(1,&ready.buffer);
        glBindBuffer(storage,ready.buffer);
        const Size bytes=Size(words)*4;
        if(ready.capacity<bytes){glBufferData(storage,bytes,nullptr,0x88e9);ready.capacity=bytes;}
        glBindBufferBase(storage,3,ready.buffer);check("Bind ready snapshot");
    }
    void readReady(unsigned slot,std::vector<U>& out){
        Binding save(*this);if(!save.nested)activate();
        const Size bytes=Size(out.size())*4;
        if(slot>=8||!readyPlanes[slot].buffer||bytes>readyPlanes[slot].capacity)throw std::runtime_error("Ready read outside snapshot");
        glBindBuffer(storage,readyPlanes[slot].buffer);
        auto p=glMapBufferRange(storage,0,bytes,1);
        if(!p)throw std::runtime_error("Ready snapshot unavailable");
        std::memcpy(out.data(),p,bytes);
        if(!glUnmapBuffer(storage))throw std::runtime_error("Ready snapshot lost");
        check("Read ready snapshot");
    }
    void prepareResidentDelta(unsigned tiles){
        Binding save(*this);if(!save.nested)activate();
        if(!residentDelta)glGenBuffers(1,&residentDelta);
        glBindBuffer(storage,residentDelta);
        const Size bytes=Size(3+65*tiles)*4;
        if(residentDeltaCapacity<bytes){
            glBufferData(storage,bytes,nullptr,0x88e9);residentDeltaCapacity=bytes;
        }
        const U zero[]={0,0,0};
        glBufferSubData(storage,0,sizeof zero,zero);
        glBindBufferBase(storage,3,residentDelta);
        check("Prepare resident delta");
    }
    // The compact tile output holds count, precision status and lifecycle
    // flags in one header. Map the payload only after validating its size.
    bool readResidentDelta(unsigned tiles,std::vector<U>& out,std::vector<U>& header){
        Binding save(*this);if(!save.nested)activate();
        glBindBuffer(storage,residentDelta);
        header.resize(3);
        auto p=glMapBufferRange(storage,0,12,1);
        if(!p)throw std::runtime_error("Resident delta count unavailable");
        std::memcpy(header.data(),p,12);
        if(!glUnmapBuffer(storage))throw std::runtime_error("Resident delta header lost");
        if(header[0]>tiles||header[1])return false;
        out.resize(65*header[0]);
        if(!out.empty()){
            p=glMapBufferRange(storage,12,Size(out.size())*4,1);
            if(!p)throw std::runtime_error("Resident delta unavailable");
            std::memcpy(out.data(),p,Size(out.size())*4);
            if(!glUnmapBuffer(storage))throw std::runtime_error("Resident delta lost");
        }
        check("Read resident delta");return true;
    }
    void dispatchResident(const std::vector<uint32_t>& packet,unsigned groups,unsigned words,bool present=false){
        if(!residentTexture)throw std::runtime_error("Resident output missing");
        Binding save(*this);if(!save.nested)activate();
        // SSBO order; image writes before subsequent sampling or FBO reads;
        // buffer update order before an explicitly requested guest copy.
        if(present&&scanoutConsumed){
            glWaitSync(scanoutConsumed,0,~uint64_t(0));glDeleteSync(scanoutConsumed);scanoutConsumed=nullptr;
        }
        dispatchBound(packet,groups,Size(words)*4,0x2348);
        if(present&&shareWith){
            if(scanoutReady)glDeleteSync(scanoutReady);
            scanoutReady=glFenceSync(0x9117,0);glFlush();
            if(!scanoutReady)throw std::runtime_error("No GPU scanout fence");
            scanoutPublished=true;
        }
    }
    // GPU-only handoff to the KMS/presentation context. Only framebuffer
    // objects are local to that context; attachment storage is shared.
    void blitResidentToCurrent(unsigned w,unsigned h,bool flip){
        if(!shareWith||eglGetCurrentContext()!=shareWith||eglGetCurrentDisplay()!=display||
           !scanoutPublished||w!=residentW||h!=residentH)throw std::runtime_error("Incompatible display context or extent");
        if(scanoutReady){
            glWaitSync(scanoutReady,0,~uint64_t(0));glDeleteSync(scanoutReady);scanoutReady=nullptr;
        }
        int previousRead=0;
        glGetIntegerv(0x8caa,&previousRead); // READ_FRAMEBUFFER_BINDING
        U read=0;
        glGenFramebuffers(1,&read);glBindFramebuffer(0x8ca8,read);
        glFramebufferTexture2D(0x8ca8,0x8ce0,0x0de1,residentTexture,0);
        const bool ready=glCheckFramebufferStatus(0x8ca8)==0x8cd5;
        const bool scissor=glIsEnabled(0x0c11);
        if(scissor)glDisable(0x0c11);
        if(ready)glBlitFramebuffer(0,flip?int(h):0,int(w),flip?0:int(h),0,0,int(w),int(h),0x4000,0x2600);
        if(scissor)glEnable(0x0c11);
        glBindFramebuffer(0x8ca8,U(previousRead));glDeleteFramebuffers(1,&read);
        if(!ready)throw std::runtime_error("Shared scanout texture is not renderable");
        // Repeated presentation of an unchanged field stays on this same
        // command stream. A newer fence covers all earlier blits as well.
        if(scanoutConsumed)glDeleteSync(scanoutConsumed);
        scanoutConsumed=glFenceSync(0x9117,0);glFlush();
        if(!scanoutConsumed)throw std::runtime_error("No GPU presentation fence");
        check("GPU presentation");
    }
    template<class Action>
    std::vector<uint8_t> verifyResidentBlit(Action&& draw){
        if(!residentTexture)throw std::runtime_error("No verification target");
        Binding save(*this);if(!save.nested)activate();
        U target=0;glGenFramebuffers(1,&target);glBindFramebuffer(0x8d40,target);
        glFramebufferTexture2D(0x8d40,0x8ce0,0x0de1,residentTexture,0);
        if(glCheckFramebufferStatus(0x8d40)!=0x8cd5)throw std::runtime_error("Shared scanout verification target incomplete");
        draw();
        std::vector<uint8_t> out(std::size_t(residentW)*residentH*4);
        glReadPixels(0,0,int(residentW),int(residentH),0x1908,0x1401,out.data());
        glBindFramebuffer(0x8d40,0);glDeleteFramebuffers(1,&target);
        check("Test shared display pixels");
        return out;
    }
    void readResident(unsigned offset,std::vector<uint32_t>& out){
        if(out.empty())return;
        const Size begin=Size(offset)*4,bytes=Size(out.size())*4;
        if(begin>capacity[1]||bytes>capacity[1]-begin)throw std::runtime_error("Resident read outside surface");
        Binding save(*this);if(!save.nested)activate();glBindBuffer(storage,buffers[1]);
        const auto data=glMapBufferRange(storage,begin,bytes,1);
        if(!data)throw std::runtime_error("Resident state unavailable");
        std::memcpy(out.data(),data,bytes);
        if(!glUnmapBuffer(storage))throw std::runtime_error("Lost resident state");
        check("Guest range readback");
    }
    // This is test-only. An actual display consumes the texture, not these
    // bytes. The context still owns it; sharing with the RG DS presenter is
    // a separate integration step.
    std::vector<uint8_t> verifyResidentTexture(){
        if(!residentTexture)throw std::runtime_error("Resident texture missing");
        Binding save(*this);if(!save.nested)activate();
        if(!residentFbo){
            glGenFramebuffers(1,&residentFbo);glBindFramebuffer(0x8d40,residentFbo);
            glFramebufferTexture2D(0x8d40,0x8ce0,0x0de1,residentTexture,0);
            if(glCheckFramebufferStatus(0x8d40)!=0x8cd5)throw std::runtime_error("Resident scanout FBO incomplete");
        }else glBindFramebuffer(0x8d40,residentFbo);
        std::vector<uint8_t> pixels(std::size_t(residentW)*residentH*4);
        glReadPixels(0,0,int(residentW),int(residentH),0x1908,0x1401,pixels.data());
        check("Test scanout readback");
        return pixels;
    }
};
}
