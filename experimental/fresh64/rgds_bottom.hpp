#pragma once
// Use the DRM file SDL already owns. Never open a second master and never
// substitute the top display if DSI-1 cannot safely be routed.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <iostream>
#include <limits>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/types.h>
#include <vector>
#include "../../tools/n64-ota/bottom-panel-route.h"

namespace rgds {
class Sdl;
struct Window;

class BottomDisplay {
    // Fixed-width Linux DRM UAPI (drm_mode.h). Keep this header-only so the
    // standalone build does not acquire link or target SDK dependencies.
    struct Mode {
        uint32_t clock;
        uint16_t w, hs, he, ht, hskew, h, vs, ve, vt, vscan;
        uint32_t refresh, flags, type;
        char name[32];
    };
    struct Card {
        uint64_t fbs, crtcs, connectors, encoders;
        uint32_t nfbs, ncrtcs, nconnectors, nencoders, minW, maxW, minH, maxH;
    };
    struct Crtc {
        uint64_t connectors;
        uint32_t nconnectors, id, framebuffer, x, y, gamma, valid;
        Mode mode;
    };
    struct Connector {
        uint64_t encoders, modes, properties, values;
        uint32_t nmodes, nproperties, nencoders, encoder, id, type, typeId,
                 connection, mmW, mmH, subpixel, pad;
    };
    struct Encoder { uint32_t id, type, crtc, possible, clones; };
    struct Property {
        uint64_t values, enumeration;
        uint32_t id, flags;
        char name[32];
        uint32_t nvalues, nenumeration;
    };
    struct Dumb { uint32_t h, w, bpp, flags, handle, pitch; uint64_t bytes; };
    struct Map { uint32_t handle, pad; uint64_t offset; };
    struct Framebuffer { uint32_t id, w, h, pitch, bpp, depth, handle; };
    struct WmInfo {
        uint8_t major, minor, patch;
        int subsystem;
        alignas(void*) uint8_t payload[64];
    };
    static_assert(sizeof(Mode)==68 && sizeof(Card)==64 && sizeof(Crtc)==104 &&
                  sizeof(Connector)==80 && sizeof(Encoder)==20 && sizeof(Property)==64 &&
                  sizeof(Dumb)==32 && sizeof(Map)==16 && sizeof(Framebuffer)==28 &&
                  offsetof(WmInfo,payload)==8 && sizeof(WmInfo)==72,
                  "Unexpected RG DS display ABI");
    static constexpr unsigned long getCard=_IOWR('d',0xa0,Card), getCrtc=_IOWR('d',0xa1,Crtc),
        setCrtc=_IOWR('d',0xa2,Crtc), getEncoder=_IOWR('d',0xa6,Encoder),
        getConnector=_IOWR('d',0xa7,Connector), getProperty=_IOWR('d',0xaa,Property),
        addFb=_IOWR('d',0xae,Framebuffer), rmFb=_IOWR('d',0xaf,uint32_t),
        createDumb=_IOWR('d',0xb2,Dumb), mapDumb=_IOWR('d',0xb3,Map),
        destroyDumb=_IOWR('d',0xb4,uint32_t);
    static constexpr uint32_t dsi=16, connected=1;
    static constexpr size_t w=640, h=480, rgbSize=w*h*3;
    int fd=-1;
    uint32_t bottom=0, fb=0, pitch=0, handle=0;
    size_t size=0;
    uint8_t* pixels=nullptr;
    Crtc previous{};
    Mode mode{};
    bool active=false;

    template<class T> static uint64_t ptr(T* p) { return reinterpret_cast<uintptr_t>(p); }
    template<class T> bool call(unsigned long req,T& arg) const { return ioctl(fd,req,&arg)==0; }
    bool route(uint32_t framebuffer, const Crtc& state) const {
        Crtc req{};
        req.id=state.id;
        req.framebuffer=framebuffer;
        if(framebuffer) {
            req.connectors=ptr(&bottom);req.nconnectors=1;
            req.x=state.x;req.y=state.y;req.valid=1;req.mode=state.mode;
        }
        return call(setCrtc,req);
    }
    void release() {
        if(fd<0)return;
        if(active) {
            Crtc now{};now.id=previous.id;
            if(call(getCrtc,now)&&now.framebuffer==fb) {
                if(!previous.valid||!previous.framebuffer||!route(previous.framebuffer,previous))
                    route(0,previous);
            }
        }
        if(fb)call(rmFb,fb);
        if(pixels)munmap(pixels,size);
        if(handle)call(destroyDumb,handle);
        active=false;pixels=nullptr;fd=-1;fb=handle=0;
    }
    bool discover() {
        std::array<uint32_t,32> ctrs{}, connectors{};
        Card card{};
        if(!call(getCard,card)||card.ncrtcs<2||card.ncrtcs>ctrs.size()||
            card.nconnectors<2||card.nconnectors>connectors.size())return false;
        card.crtcs=ptr(ctrs.data());card.connectors=ptr(connectors.data());
        card.nfbs=card.nencoders=0; // No storage requested for these arrays.
        const auto ncrtcs=card.ncrtcs, nc=card.nconnectors;
        if(!call(getCard,card)||card.ncrtcs!=ncrtcs||card.nconnectors!=nc)return false;

        std::array<n64_panel_crtc,32> lanes{};
        std::array<Crtc,32> states{};
        std::array<n64_panel_output,32> outputs{};
        for(unsigned i=0;i<ncrtcs;++i) {
            states[i].id=ctrs[i];
            if(!call(getCrtc,states[i]))return false;
            lanes[i]={states[i].id,states[i].framebuffer,states[i].valid};
        }
        uint32_t top=0;
        for(unsigned i=0;i<nc;++i) {
            uint32_t current=0, possible=0;
            Connector c{};c.id=connectors[i];
            // Nonzero modes with a pointer prevent the connector force-probe
            // that a DRM master would otherwise perform on an active panel.
            Mode noProbe{};c.modes=ptr(&noProbe);c.nmodes=1;
            if(!call(getConnector,c))return false;
            if(c.nencoders>32||c.nproperties>128||c.nmodes>256)return false;
            std::array<uint32_t,32> encoders{};
            std::array<uint32_t,128> properties{};
            std::array<uint64_t,128> values{};
            std::array<Mode,256> modes{};
            const auto ne=c.nencoders,np=c.nproperties,nm=c.nmodes;
            c.encoders=ptr(encoders.data());c.properties=ptr(properties.data());
            c.values=ptr(values.data());c.modes=ptr(modes.data());
            if(!call(getConnector,c)||c.nencoders!=ne||c.nproperties!=np||c.nmodes!=nm)return false;
            for(unsigned j=0;j<ne;++j) {
                Encoder enc{};enc.id=encoders[j];
                if(!call(getEncoder,enc))return false;
                if(c.encoder==enc.id)current=enc.crtc;
                possible|=enc.possible;
            }
            for(unsigned j=0;j<np;++j) {
                Property p{};p.id=properties[j];
                if(!call(getProperty,p))return false;
                if(!std::strncmp(p.name,"CRTC_ID",sizeof p.name)) {
                    if(values[j]>std::numeric_limits<uint32_t>::max())return false;
                    current=uint32_t(values[j]);break;
                }
            }
            outputs[i]={c.id,current,possible};
            if(c.type!=dsi||c.connection!=connected)continue;
            if(c.typeId==2)top=c.id;
            if(c.typeId!=1)continue;
            for(unsigned j=0;j<nm;++j) {
                const auto& m=modes[j];
                if(m.w==w&&m.h==h&&(!bottom||(m.type&8u))) {
                    bottom=c.id;mode=m;
                }
            }
        }
        if(!top||!bottom)return false;
        bool topLive=false;
        for(unsigned i=0;i<nc;++i)if(outputs[i].id==top) {
            for(unsigned j=0;j<ncrtcs;++j)
                if(states[j].id==outputs[i].crtc&&states[j].valid&&states[j].framebuffer)topLive=true;
        }
        if(!topLive)return false;
        const int i=n64_panel_route(outputs.data(),nc,lanes.data(),ncrtcs,top,bottom,0);
        if(i<0)return false;
        previous=states[unsigned(i)];
        if(previous.valid&&previous.mode.w==w&&previous.mode.h==h)mode=previous.mode;
        return true;
    }
public:
    BottomDisplay(Sdl&,Window* window) {
        const char* first=std::getenv("SDL_KMSDRM_FIRST");
        if(!window||!first||std::strcmp(first,"DSI-2"))return;
        auto* sdl=dlopen("libSDL2-2.0.so.0",RTLD_NOW|RTLD_LOCAL);
        if(!sdl)return;
        auto driver=reinterpret_cast<const char*(*)()>(dlsym(sdl,"SDL_GetCurrentVideoDriver"));
        auto wm=reinterpret_cast<int(*)(Window*,WmInfo*)>(dlsym(sdl,"SDL_GetWindowWMInfo"));
        const char* name=driver?driver():nullptr;
        WmInfo info{2,0,15,0,{}};
        // SDL_SYSWM_KMSDRM == 13; payload begins with two native ints.
        if(name&&(!std::strcmp(name,"KMSDRM")||!std::strcmp(name,"kmsdrm"))&&
            wm&&wm(window,&info)&&info.subsystem==13)
            std::memcpy(&fd,info.payload+sizeof(int),sizeof(fd));
        dlclose(sdl);
        if(fd<0)return;
        const auto fail=[this](const char* message) {
            std::cerr<<"64DD bottom LCD unavailable: "<<message<<'\n';release();
        };
        if(!discover()){fail("no exclusive RG DS bottom route");return;}
        Dumb dumb{h,w,32,0,0,0,0};
        if(!call(createDumb,dumb)){fail("could not allocate scanout");return;}
        handle=dumb.handle;pitch=dumb.pitch;
        if(pitch<w*4||dumb.bytes<uint64_t(pitch)*h||dumb.bytes>std::numeric_limits<size_t>::max()) {
            fail("unexpected scanout size");return;
        }
        size=size_t(dumb.bytes);
        Framebuffer buffer{0,w,h,pitch,32,24,handle};
        if(!call(addFb,buffer)){fail("could not create XRGB8888 framebuffer");return;}
        fb=buffer.id;
        Map map{handle,0,0};
        if(!call(mapDumb,map)||map.offset>uint64_t(std::numeric_limits<off_t>::max())) {
            fail("could not map scanout");return;
        }
        auto* mem=mmap(nullptr,size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,off_t(map.offset));
        if(mem==MAP_FAILED){fail("could not map scanout");return;}
        pixels=static_cast<uint8_t*>(mem);
    }
    ~BottomDisplay(){release();}
    BottomDisplay(const BottomDisplay&)=delete;
    BottomDisplay& operator=(const BottomDisplay&)=delete;
    bool ready()const{return pixels!=nullptr;}
    void show(const std::vector<uint8_t>& rgb) {
        if(!ready()||rgb.size()!=rgbSize)return;
        for(size_t y=0;y<h;++y) {
            auto* line=reinterpret_cast<uint32_t*>(pixels+y*pitch);
            for(size_t x=0;x<w;++x) {
                const auto* p=rgb.data()+(y*w+x)*3;
                line[x]=uint32_t(p[0])<<16|uint32_t(p[1])<<8|p[2];
            }
        }
        if(!active) {
            Crtc target{};target.id=previous.id;target.mode=mode;
            if(!route(fb,target)){
                std::cerr<<"64DD bottom LCD unavailable: could not activate bottom scanout\n";
                release();return;
            }
            active=true;
        }
    }
};
}
