/* Host KMS safety regression. Requires installed kernel DRM UAPI headers.
From experimental/fresh64, use the DRM include directory on your host:
c++ -std=c++17 -O2 -Wall -Wextra -Werror -I/usr/include/drm \
  test_dd_bottom_kms.cpp \
  -Wl,--wrap=dlopen,--wrap=dlclose,--wrap=dlsym,--wrap=ioctl,--wrap=mmap,--wrap=munmap \
  -o /tmp/test_dd_bottom_kms && /tmp/test_dd_bottom_kms
Some hosts place drm.h under /usr/include/libdrm instead. */
#include "rgds_bottom.hpp"
#include <drm.h>
#include <cassert>
#include <cstdarg>
namespace rgds {class Sdl{}; struct Window{};}
static constexpr size_t pitch=2624;
static std::array<uint32_t,pitch/4*480> memory{};
static bool sharedConnector, wrongTop, wrongDriver;
static uint32_t front=77;
static int activate=0,restore=0,flipOther=0,logs=0;
extern "C" void* __wrap_dlopen(const char*,int){return reinterpret_cast<void*>(1);}
extern "C" int __wrap_dlclose(void*){return 0;}
static const char* driver(){return wrongDriver?"dummy":"KMSDRM";}
static int info(rgds::Window*,void* p){
    auto* out=static_cast<unsigned char*>(p);
    int subs=13, fd=123;
    std::memcpy(out+4,&subs,4);std::memcpy(out+12,&fd,4);return 1;
}
extern "C" void* __wrap_dlsym(void*,const char* name){
    if(!std::strcmp(name,"SDL_GetCurrentVideoDriver"))return reinterpret_cast<void*>(driver);
    if(!std::strcmp(name,"SDL_GetWindowWMInfo"))return reinterpret_cast<void*>(info);
    assert(false);return nullptr;
}
extern "C" void* __wrap_mmap(void*,size_t size,int,int,int fd,off_t off){
    assert(size==memory.size()*4&&fd==123&&off==4096);return memory.data();
}
extern "C" int __wrap_munmap(void* p,size_t size){assert(p==memory.data()&&size==memory.size()*4);return 0;}
template<class T> static T* at(uint64_t p){return reinterpret_cast<T*>(static_cast<uintptr_t>(p));}
static drm_mode_modeinfo mode(){
    drm_mode_modeinfo r{};r.hdisplay=640;r.vdisplay=480;return r;
}
extern "C" int __wrap_ioctl(int fd,unsigned long req,...){
    assert(fd==123);++logs;
    va_list ap;va_start(ap,req);void* a=va_arg(ap,void*);va_end(ap);
    switch(req){
    case DRM_IOCTL_MODE_GETRESOURCES:{
        auto& p=*static_cast<drm_mode_card_res*>(a);
        if(p.crtc_id_ptr){assert(p.count_crtcs==2);auto* arr=at<uint32_t>(p.crtc_id_ptr);arr[0]=10;arr[1]=11;}
        if(p.connector_id_ptr){assert(p.count_connectors==3);auto* arr=at<uint32_t>(p.connector_id_ptr);arr[0]=20;arr[1]=21;arr[2]=22;}
        assert(!p.count_fbs&&!p.count_encoders);
        p.count_fbs=p.count_encoders=p.count_connectors=3;p.count_crtcs=2;return 0;}
    case DRM_IOCTL_MODE_GETCRTC:{
        auto& p=*static_cast<drm_mode_crtc*>(a);p.mode=mode();p.mode_valid=1;
        assert(p.crtc_id==10||p.crtc_id==11);
        p.fb_id=p.crtc_id==10?(wrongTop?0:99):front;return 0;}
    case DRM_IOCTL_MODE_GETCONNECTOR:{
        auto& p=*static_cast<drm_mode_get_connector*>(a);assert(p.modes_ptr&&p.count_modes>=1);
        assert(p.connector_id>=20&&p.connector_id<=22);
        if(p.count_encoders) *at<uint32_t>(p.encoders_ptr)=p.connector_id+20;
        if(p.count_props){*at<uint32_t>(p.props_ptr)=p.connector_id+30;
          *at<uint64_t>(p.prop_values_ptr)=p.connector_id==20?10:p.connector_id==21?11:sharedConnector?11:0;}
        *at<drm_mode_modeinfo>(p.modes_ptr)=mode();
        p.count_modes=p.count_encoders=p.count_props=1;
        p.connector_type=p.connector_id==22?DRM_MODE_CONNECTOR_HDMIA:DRM_MODE_CONNECTOR_DSI;
        p.connector_type_id=p.connector_id==20?2:1;p.connection=1;p.encoder_id=p.connector_id+20;
        return 0;}
    case DRM_IOCTL_MODE_GETENCODER:{
        auto& p=*static_cast<drm_mode_get_encoder*>(a);p.possible_crtcs=3;
        p.crtc_id=p.encoder_id==40?10:p.encoder_id==41?11:0;return 0;}
    case DRM_IOCTL_MODE_GETPROPERTY:{
        auto& p=*static_cast<drm_mode_get_property*>(a);std::memcpy(p.name,"CRTC_ID",8);return 0;}
    case DRM_IOCTL_MODE_CREATE_DUMB:{
        auto& p=*static_cast<drm_mode_create_dumb*>(a);assert(p.width==640&&p.height==480&&p.bpp==32);
        p.handle=333;p.pitch=pitch;p.size=memory.size()*4;return 0;}
    case DRM_IOCTL_MODE_ADDFB:{
        auto& p=*static_cast<drm_mode_fb_cmd*>(a);assert(p.bpp==32&&p.depth==24&&p.handle==333);p.fb_id=44;return 0;}
    case DRM_IOCTL_MODE_MAP_DUMB:{
        auto& p=*static_cast<drm_mode_map_dumb*>(a);assert(p.handle==333);p.offset=4096;return 0;}
    case DRM_IOCTL_MODE_SETCRTC:{
        auto& p=*static_cast<drm_mode_crtc*>(a);
        if(p.crtc_id!=11)++flipOther;
        assert(p.count_connectors==1&&*at<uint32_t>(p.set_connectors_ptr)==21);
        front=p.fb_id;
        if(front==44)++activate;else if(front==77)++restore;else assert(false);
        return 0;}
    case DRM_IOCTL_MODE_RMFB:assert(*static_cast<uint32_t*>(a)==44);return 0;
    case DRM_IOCTL_MODE_DESTROY_DUMB:assert(*static_cast<uint32_t*>(a)==333);return 0;
    }
    assert(false);return -1;
}
int main(){
    rgds::Sdl s; rgds::Window w;
    unsetenv("SDL_KMSDRM_FIRST");{rgds::BottomDisplay b(s,&w);assert(!b.ready());}assert(!logs);
    setenv("SDL_KMSDRM_FIRST","DSI-2",1);
    wrongDriver=true;{rgds::BottomDisplay b(s,&w);assert(!b.ready());}assert(!logs);
    wrongDriver=false;
    sharedConnector=true;{rgds::BottomDisplay b(s,&w);assert(!b.ready());}assert(!activate);
    sharedConnector=false;
    wrongTop=true;{rgds::BottomDisplay b(s,&w);assert(!b.ready());}assert(!activate);
    wrongTop=false;
    {
        rgds::BottomDisplay b(s,&w);assert(b.ready()&&!activate&&front==77);
        std::vector<uint8_t> rgb(640*480*3);rgb[0]=0x12;rgb[1]=0x34;rgb[2]=0x56;
        rgb[640*3]=1;rgb[640*3+1]=2;rgb[640*3+2]=3;
        b.show(rgb);assert(activate==1&&front==44&&memory[0]==0x123456&&memory[pitch/4]==0x010203);
        b.show(rgb);assert(activate==1&&front==44);
    }
    assert(restore==1&&front==77&&!flipOther);
    {
        rgds::BottomDisplay b(s,&w);assert(b.ready());
        b.show(std::vector<uint8_t>(640*480*3));front=66;
    }
    assert(activate==2&&restore==1&&front==66&&!flipOther);
}
