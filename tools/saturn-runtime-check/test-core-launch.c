#define _GNU_SOURCE
#include <EGL/egl.h>
#include <GLES3/gl32.h>
#include "libretro.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <stdint.h>
#include <string.h>
#include <dlfcn.h>
#include <time.h>
static struct retro_hw_render_callback hw;
static const char *directory, *filter="point";
static GLuint fbo;
static unsigned frame,real_frames,low_frames,high_frames,red,green,blue,other;
static unsigned init_ok,filter_changes,shutdown,geow,geoh,geo_changes;
static size_t audio_frames;
static void logger(enum retro_log_level level,const char *fmt,...){
 char b[4096];va_list a;va_start(a,fmt);vsnprintf(b,sizeof b,fmt,a);va_end(a);
 if(strstr(b,"hardware initialization succeeded"))init_ok++;
 if(strstr(b,"VDP2 texture filtering:"))filter_changes++;
 if(level>=RETRO_LOG_WARN||strstr(b,"MikeOS Saturn")||strstr(b,"AZEEZ_SATURN")||strstr(b,"initialization succeeded"))fprintf(stderr,"%s",b);
}
static uintptr_t fb(void){return fbo;}
static retro_proc_address_t proc(const char *s){retro_proc_address_t p=(retro_proc_address_t)eglGetProcAddress(s);return p?p:(retro_proc_address_t)dlsym(RTLD_DEFAULT,s);}
static bool environment(unsigned cmd,void *data){
 switch(cmd){
 case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:((struct retro_log_callback*)data)->log=logger;return true;
 case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:*(const char**)data=directory;return true;
 case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:return true;
 case RETRO_ENVIRONMENT_GET_FASTFORWARDING:*(bool*)data=false;return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:*(bool*)data=(frame==91||frame==111);return true;
 case RETRO_ENVIRONMENT_GET_VARIABLE:{
  struct retro_variable *v=data;v->value=NULL;
  if(!strcmp(v->key,"yabasanshiro_force_hle_bios"))v->value="disabled";
  else if(!strcmp(v->key,"yabasanshiro_frameskip"))v->value="disabled";
  else if(!strcmp(v->key,"yabasanshiro_sh2coretype"))v->value="dynarec";
  else if(!strcmp(v->key,"yabasanshiro_rbg_use_compute_shader"))v->value="enabled";
  else if(!strcmp(v->key,"yabasanshiro_rbg_resolution_mode"))v->value="original";
  else if(!strcmp(v->key,"yabasanshiro_resolution_mode"))v->value="240p";
  else if(!strcmp(v->key,"yabasanshiro_addon_cart"))v->value="4M_extended_ram";
  else if(!strcmp(v->key,"yabasanshiro_system_language"))v->value="english";
  else if(!strcmp(v->key,"yabasanshiro_polygon_mode"))v->value="perspective_correction";
  else if(!strcmp(v->key,"yabasanshiro_texture_filter"))v->value=filter;
  else if(!strcmp(v->key,"yabasanshiro_multitap_port1")||!strcmp(v->key,"yabasanshiro_multitap_port2"))v->value="disabled";
  return v->value!=NULL;}
 case RETRO_ENVIRONMENT_SET_HW_RENDER:{struct retro_hw_render_callback *v=data;v->get_current_framebuffer=fb;v->get_proc_address=proc;hw=*v;return true;}
 case RETRO_ENVIRONMENT_SET_GEOMETRY:{struct retro_game_geometry *g=data;geow=g->base_width;geoh=g->base_height;geo_changes++;assert(g->max_width==640&&g->max_height==480);return true;}
 case RETRO_ENVIRONMENT_SHUTDOWN:shutdown++;return true;
 case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:case RETRO_ENVIRONMENT_SET_VARIABLES:case RETRO_ENVIRONMENT_SET_PERFORMANCE_LEVEL:case RETRO_ENVIRONMENT_SET_SERIALIZATION_QUIRKS:case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:return true;
 default:return false;
 }
}
static void video(const void *data,unsigned w,unsigned h,size_t pitch){
 (void)pitch;if(data!=RETRO_HW_FRAME_BUFFER_VALID)return;
 real_frames++;assert((w==320&&h==240)||(w==640&&h==480));assert(w==geow&&h==geoh);
 if(w==320)low_frames++;else high_frames++;
 unsigned char p[4];int prev=0;glGetIntegerv(GL_FRAMEBUFFER_BINDING,&prev);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
 glReadPixels(w/2,h/2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);glBindFramebuffer(GL_FRAMEBUFFER,(GLuint)prev);
 if(p[0]>192&&p[1]<64&&p[2]<64)red++;else if(p[0]<64&&p[1]>192&&p[2]<64)green++;else if(p[0]<64&&p[1]<64&&p[2]>192)blue++;else other++;
}
static void audio(int16_t l,int16_t r){(void)l;(void)r;audio_frames++;}
static size_t batch(const int16_t *p,size_t frames){(void)p;audio_frames+=frames;return frames;}
static void poll(void){}
static int16_t input(unsigned port,unsigned device,unsigned index,unsigned id){
 (void)index;if(port||device!=RETRO_DEVICE_JOYPAD)return 0;
 int l3=(frame>=15&&frame<18)||(frame>=40&&frame<45)||(frame>=60&&frame<64),r3=(frame>=60&&frame<64);
 int16_t mask=(l3?(1<<RETRO_DEVICE_ID_JOYPAD_L3):0)|(r3?(1<<RETRO_DEVICE_ID_JOYPAD_R3):0);
 return id==RETRO_DEVICE_ID_JOYPAD_MASK?mask:((mask>>id)&1);
}
static double now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
#define CALL(name,type) __typeof__(type) name=(__typeof__(type))dlsym(handle,#name);assert(name)
int main(int argc,char **argv){
 assert(argc==3);directory=argv[2];
 EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);EGLint count;assert(eglInitialize(d,NULL,NULL));assert(eglBindAPI(EGL_OPENGL_ES_API));
 EGLConfig cfg;EGLint ca[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};assert(eglChooseConfig(d,ca,&cfg,1,&count)&&count);
 EGLint sa[]={EGL_WIDTH,640,EGL_HEIGHT,480,EGL_NONE},ctx[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};EGLSurface surf=eglCreatePbufferSurface(d,cfg,sa);EGLContext c=eglCreateContext(d,cfg,EGL_NO_CONTEXT,ctx);assert(surf&&c&&eglMakeCurrent(d,surf,surf,c));
 printf("Renderer %s\n",glGetString(GL_RENDERER));
 GLuint tex,dep;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,640,480);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
 glGenRenderbuffers(1,&dep);glBindRenderbuffer(GL_RENDERBUFFER,dep);glRenderbufferStorage(GL_RENDERBUFFER,GL_DEPTH24_STENCIL8,640,480);glFramebufferRenderbuffer(GL_FRAMEBUFFER,GL_DEPTH_STENCIL_ATTACHMENT,GL_RENDERBUFFER,dep);assert(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
 void *handle=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);if(!handle){fprintf(stderr,"%s\n",dlerror());return 2;}
 CALL(retro_set_environment,(void(*)(retro_environment_t))0);CALL(retro_set_video_refresh,(void(*)(retro_video_refresh_t))0);CALL(retro_set_audio_sample,(void(*)(retro_audio_sample_t))0);CALL(retro_set_audio_sample_batch,(void(*)(retro_audio_sample_batch_t))0);CALL(retro_set_input_poll,(void(*)(retro_input_poll_t))0);CALL(retro_set_input_state,(void(*)(retro_input_state_t))0);
 CALL(retro_init,(void(*)(void))0);CALL(retro_load_game,(bool(*)(const struct retro_game_info*))0);CALL(retro_run,(void(*)(void))0);CALL(retro_unload_game,(void(*)(void))0);CALL(retro_deinit,(void(*)(void))0);
 retro_set_environment(environment);retro_set_video_refresh(video);retro_set_audio_sample(audio);retro_set_audio_sample_batch(batch);retro_set_input_poll(poll);retro_set_input_state(input);retro_init();
 char path[4096];snprintf(path,sizeof path,"%s/fixture.iso",directory);struct retro_game_info game={path,NULL,0,NULL};assert(retro_load_game(&game));assert(hw.context_reset);hw.context_reset();assert(init_ok==1&&!shutdown);
 double t=now();
 for(frame=0;frame<150;frame++){if(frame==91)filter="bilinear";if(frame==111)filter="point";retro_run();assert(!shutdown);}
 fprintf(stderr,"actual core: frames=%u low=%u high=%u red=%u green=%u blue=%u other=%u geometry=%u audio=%zu L3=%u time=%.3f\n",real_frames,low_frames,high_frames,red,green,blue,other,geo_changes,audio_frames,filter_changes,now()-t);
 assert(real_frames>=100&&low_frames>0&&high_frames>0&&geo_changes>=3&&audio_frames>0&&red>0&&green>0&&blue>0&&filter_changes==2);
 retro_unload_game();retro_deinit();eglTerminate(d);
 puts("PASS actual synthetic ROM+disc runtime with dynamic display, sound callbacks, live L3");return 0;
}
