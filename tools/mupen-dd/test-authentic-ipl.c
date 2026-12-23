#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdarg.h>
#include <string.h>
#include <dlfcn.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include "libretro.h"
static const char *sysdir;
static struct retro_hw_render_callback hw;
static const struct retro_core_option_v2_definition *defaults;
static const struct retro_core_option_definition *olddefaults;
static unsigned frame, draws, changed, nonblack, shutdown_request, empty_seen, inserted_seen;
static unsigned last_hash;
static EGLDisplay dpy; static EGLSurface surf; static EGLContext ctx;
static uintptr_t fbo(void){return 0;}
static retro_proc_address_t proc(const char*s){void *p=(void*)eglGetProcAddress(s);if(!p)p=dlsym(RTLD_DEFAULT,s);return (retro_proc_address_t)p;}
static void logger(enum retro_log_level level,const char *fmt,...){char b[4096];va_list ap;va_start(ap,fmt);vsnprintf(b,sizeof b,fmt,ap);va_end(ap);if(strstr(b,"IPL observed empty drive"))empty_seen=frame+1;if(strstr(b,"Start inserted"))inserted_seen=frame+1;if(level>=RETRO_LOG_INFO || strstr(b,"Michael64"))fprintf(stderr,"[%u] %s",frame,b);}
static bool clear_waits(unsigned x,void*y){(void)x;(void)y;return true;}
static bool env(unsigned k,void*p){
 switch(k){
 case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:
 case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:*(const char**)p=sysdir;return true;
 case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:*(unsigned*)p=2;return true;
 case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2:defaults=((struct retro_core_options_v2*)p)->definitions;return true;
 case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_V2_INTL:defaults=((struct retro_core_options_v2_intl*)p)->us->definitions;return true;
 case RETRO_ENVIRONMENT_SET_CORE_OPTIONS:olddefaults=(struct retro_core_option_definition*)p;return true;
 case RETRO_ENVIRONMENT_SET_CORE_OPTIONS_INTL:olddefaults=((struct retro_core_options_intl*)p)->us;return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE:{struct retro_variable*v=p;v->value=NULL;
 if(!strcmp(v->key,"mupen64plus-cpucore"))v->value="dynamic_recompiler";
 else if(!strcmp(v->key,"mupen64plus-rdp-plugin"))v->value="gliden64";
 else if(!strcmp(v->key,"mupen64plus-rsp-plugin"))v->value="cxd4";
 else if(!strcmp(v->key,"mupen64plus-ThreadedRenderer"))v->value="True";
 else if(!strcmp(v->key,"mupen64plus-EnableNativeResFactor"))v->value="1";
 else if(!strcmp(v->key,"mupen64plus-EnableFBEmulation"))v->value="True";
 else if(!strcmp(v->key,"mupen64plus-43screensize"))v->value="640x480";
 else if(defaults){for(const struct retro_core_option_v2_definition*d=defaults;d->key;++d){if(!strcmp(v->key,d->key)){v->value=d->default_value;break;}}}
 else if(olddefaults){for(const struct retro_core_option_definition*d=olddefaults;d->key;++d){if(!strcmp(v->key,d->key)){v->value=d->default_value;break;}}}
 return v->value!=NULL;}
 case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:*(bool*)p=false;return true;
 case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:((struct retro_log_callback*)p)->log=logger;return true;
 case RETRO_ENVIRONMENT_SET_HW_RENDER:{struct retro_hw_render_callback*h=p;h->get_current_framebuffer=fbo;h->get_proc_address=proc;hw=*h;return true;}
 case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO: case RETRO_ENVIRONMENT_SET_SUBSYSTEM_INFO:case RETRO_ENVIRONMENT_SET_MEMORY_MAPS: case RETRO_ENVIRONMENT_SET_GEOMETRY: return true;
 case RETRO_ENVIRONMENT_GET_CAN_DUPE:*(bool*)p=true;return true;
 case RETRO_ENVIRONMENT_SHUTDOWN:shutdown_request=1;return true;
 case 0x800003:*(retro_environment_t*)p=clear_waits;return true;
 case 0x800004:return true;
 default:return false;
 }
}
static void video(const void*data,unsigned w,unsigned h,size_t pitch){(void)pitch;if(data!=RETRO_HW_FRAME_BUFFER_VALID)return;draws++;if(draws%20)return;
 static unsigned char pixels[640*480*4]; if(w>640||h>480)return;glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels);unsigned hash=2166136261u,n=0;for(unsigned i=0;i<w*h;i++){for(unsigned j=0;j<3;j++){hash=(hash^pixels[4*i+j])*16777619u;if(pixels[4*i+j]>8)n++;}}
 if(hash!=last_hash)changed++;last_hash=hash;if(n)nonblack++;fprintf(stderr,"frame %u draw %u size %ux%u n=%u hash=%08x\n",frame,draws,w,h,n,hash);
 if(frame>400 && frame<520 && n){FILE *f=fopen("ready.ppm","wb");if(f){fprintf(f,"P6\n%u %u\n255\n",w,h);for(int y=h-1;y>=0;y--)for(unsigned x=0;x<w;x++)fwrite(&pixels[(y*w+x)*4],1,3,f);fclose(f);}}
}
static void audio(int16_t l,int16_t r){(void)l;(void)r;}
static size_t audio_batch(const int16_t*p,size_t n){(void)p;return n;}
static void poll(void){}
static int16_t input(unsigned port,unsigned dev,unsigned idx,unsigned id){if(port||idx||dev!=RETRO_DEVICE_JOYPAD)return 0;bool press=frame<500||frame>=530;if(id==RETRO_DEVICE_ID_JOYPAD_START)return press;if(id==RETRO_DEVICE_ID_JOYPAD_MASK)return press?(1<<RETRO_DEVICE_ID_JOYPAD_START):0;return 0;}
#define LOAD(type,name) type name=dlsym(core,#name);if(!name){fprintf(stderr,"missing %s\n",#name);return 1;}
int main(int ac,char**av){if(ac!=5)return 2;sysdir=av[2];setenv("MIKE64_DD_RESET",av[3],1);setenv("MIKE64_DD_RECEIPT",av[4],1);
 dpy=eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA,EGL_DEFAULT_DISPLAY,NULL);EGLint maj,min;if(!eglInitialize(dpy,&maj,&min)){fprintf(stderr,"egl init %x\n",eglGetError());return 2;}eglBindAPI(EGL_OPENGL_ES_API);EGLint pa[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_DEPTH_SIZE,24,EGL_NONE};EGLConfig cfg;EGLint n;eglChooseConfig(dpy,pa,&cfg,1,&n);if(!n)return 2;EGLint sa[]={EGL_WIDTH,640,EGL_HEIGHT,480,EGL_NONE};surf=eglCreatePbufferSurface(dpy,cfg,sa);EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};ctx=eglCreateContext(dpy,cfg,EGL_NO_CONTEXT,ca);if(!eglMakeCurrent(dpy,surf,surf,ctx))return 2;
 void*core=dlopen(av[1],RTLD_NOW|RTLD_LOCAL);if(!core){fprintf(stderr,"dlopen %s\n",dlerror());return 3;}
 typedef void(*envfn)(retro_environment_t);typedef void(*vfn)(retro_video_refresh_t);typedef void(*afn)(retro_audio_sample_t);typedef void(*abfn)(retro_audio_sample_batch_t);typedef void(*pfn)(retro_input_poll_t);typedef void(*ifn)(retro_input_state_t);typedef void(*fn)(void);typedef bool(*lfn)(const struct retro_game_info*);typedef void(*cfn)(unsigned,unsigned);
 LOAD(envfn,retro_set_environment);LOAD(vfn,retro_set_video_refresh);LOAD(afn,retro_set_audio_sample);LOAD(abfn,retro_set_audio_sample_batch);LOAD(pfn,retro_set_input_poll);LOAD(ifn,retro_set_input_state);LOAD(fn,retro_init);LOAD(lfn,retro_load_game);LOAD(fn,retro_run);LOAD(fn,retro_unload_game);LOAD(fn,retro_deinit);LOAD(cfn,retro_set_controller_port_device);
 retro_set_environment(env);retro_set_video_refresh(video);retro_set_audio_sample(audio);retro_set_audio_sample_batch(audio_batch);retro_set_input_poll(poll);retro_set_input_state(input);retro_init();retro_set_controller_port_device(0,RETRO_DEVICE_JOYPAD);
 struct retro_game_info game={av[3],NULL,0,NULL};if(!retro_load_game(&game)){fprintf(stderr,"load false\n");return 4;}if(!hw.context_reset)return 5;hw.context_reset();for(frame=0;frame<1800&&!shutdown_request;frame++){retro_run();if(frame<530&&shutdown_request){fprintf(stderr,"EARLY RESET\n");return 6;}}
 fprintf(stderr,"RESULT frames=%u draws=%u changed=%u nonblack=%u empty=%u inserted=%u shutdown=%u\n",frame,draws,changed,nonblack,empty_seen,inserted_seen,shutdown_request);
 retro_unload_game();if(hw.context_destroy)hw.context_destroy();retro_deinit();eglDestroyContext(dpy,ctx);eglDestroySurface(dpy,surf);eglTerminate(dpy);return shutdown_request&&empty_seen&&inserted_seen&&changed>2&&nonblack>2?0:8;
}
