#define _GNU_SOURCE
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <dlfcn.h>
#include <sys/stat.h>
#include <libretro.h>
static unsigned w,h,fmt,frames,framesize,bpp;
static unsigned char pixels[1024*512*4];
static bool changed,opt_filter;
static unsigned buttons;
static unsigned filter_requests;
static const char *dir;
static bool env(unsigned cmd,void *p) {
  switch(cmd) {
  case RETRO_ENVIRONMENT_GET_CAN_DUPE: *(bool*)p=true; return true;
  case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: case RETRO_ENVIRONMENT_GET_CONTENT_DIRECTORY: case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY: *(const char**)p=dir; return true;
  case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT: fmt=*(unsigned*)p; return fmt<=2;
  case RETRO_ENVIRONMENT_GET_VARIABLE: {
    struct retro_variable *v=p;v->value=NULL;
    if(!strcmp(v->key,"pcsx_rearmed_bios"))v->value="HLE";
    if(!strcmp(v->key,"pcsx_rearmed_gpu_thread_rendering"))v->value="enabled";
    if(!strcmp(v->key,"pcsx_rearmed_mikeos_texture_filter"))v->value=opt_filter?"bilinear":"nearest";
    return v->value!=NULL;
  }
  case RETRO_ENVIRONMENT_SET_VARIABLE: {
    struct retro_variable *v=p;
    if(!v)return true;
    assert(!strcmp(v->key,"pcsx_rearmed_mikeos_texture_filter"));
    opt_filter=!strcmp(v->value,"bilinear");changed=true;filter_requests++;return true;
  }
  case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE: *(bool*)p=changed;changed=false;return true;
  case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION: *(unsigned*)p=0;return true;
  case RETRO_ENVIRONMENT_SET_VARIABLES: case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS: case RETRO_ENVIRONMENT_SET_GEOMETRY:case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:return true;
  default:return false;
  }
}
static void video(const void *p,unsigned x,unsigned y,size_t pitch) {
  if(!p)return;
  w=x;h=y;bpp=fmt==1?4:2;frames++;
  if(x<=1024&&y<=512&&pitch>=x*bpp){
    framesize=x*y*bpp;
    for(unsigned j=0;j<y;j++)memcpy(pixels+j*x*bpp,(const unsigned char*)p+j*pitch,x*bpp);
  }
}
static void audio(int16_t l,int16_t r){(void)l;(void)r;}
static size_t batch(const int16_t *p,size_t n){(void)p;return n;}
static void poll(void){}
static int16_t input(unsigned p,unsigned d,unsigned i,unsigned id){(void)i;if(p||d!=RETRO_DEVICE_JOYPAD)return 0;return (buttons>>id)&1;}
#define SYM(T,N,A) T (*N) A = dlsym(core,#N); assert(N)
static void dump(const char *path) {
 FILE *o=fopen(path,"wb");assert(o&&fwrite(pixels,1,framesize,o)==framesize);fclose(o);
 printf("frame %s %ux%u %u bytes\n",path,w,h,framesize);
}
int main(int argc,char **argv){
  assert(argc==5);
  dir=argv[4];
  void *core=dlopen(argv[1],RTLD_NOW); if(!core){fprintf(stderr,"%s\n",dlerror());return 1;}
  SYM(void,retro_set_environment,(retro_environment_t));SYM(void,retro_set_video_refresh,(retro_video_refresh_t));
  SYM(void,retro_set_audio_sample,(retro_audio_sample_t));SYM(void,retro_set_audio_sample_batch,(retro_audio_sample_batch_t));
  SYM(void,retro_set_input_poll,(retro_input_poll_t));SYM(void,retro_set_input_state,(retro_input_state_t));
  SYM(void,retro_init,(void));SYM(void,retro_deinit,(void));SYM(void,retro_run,(void));
  SYM(bool,retro_load_game,(const struct retro_game_info*));SYM(void,retro_unload_game,(void));
  SYM(void,retro_get_system_av_info,(struct retro_system_av_info*));
  SYM(void,retro_set_controller_port_device,(unsigned,unsigned));
  retro_set_environment(env);retro_set_video_refresh(video);retro_set_audio_sample(audio);retro_set_audio_sample_batch(batch);
  retro_set_input_poll(poll);retro_set_input_state(input);retro_init();retro_set_controller_port_device(0,RETRO_DEVICE_JOYPAD);
  FILE *f=fopen(argv[2],"rb");assert(f);assert(!fseek(f,0,SEEK_END));long sz=ftell(f);assert(sz>0&&sz<8*1024*1024);rewind(f);
  unsigned char *rom=malloc((size_t)sz);assert(rom&&fread(rom,1,(size_t)sz,f)==(size_t)sz);fclose(f);
  struct retro_game_info info={argv[2],rom,(size_t)sz,NULL};assert(retro_load_game(&info));
  struct retro_system_av_info av={0};retro_get_system_av_info(&av);
  for(unsigned i=0;i<18;i++)retro_run();
  printf("CORE expanded=%s av=%ux%u callback=%ux%u frames=%u fmt=%u\n",getenv("AZEEZ_EXPANDED_VIEWPORT")?"yes":"no",av.geometry.base_width,av.geometry.base_height,w,h,frames,fmt);assert(frames&&w&&h);
  dump(argv[3]);
  if(getenv("MIKEOS_PSX_FILTER_DEFAULT")) { assert(opt_filter&&filter_requests==1); } else if(strstr(argv[2],"texture-")) {
    char name[2048];assert(strlen(argv[3])<1900);
    unsigned l3=1u<<RETRO_DEVICE_ID_JOYPAD_L3,r3=1u<<RETRO_DEVICE_ID_JOYPAD_R3;
    buttons=l3;retro_run();retro_run();assert(filter_requests==0);
    buttons=l3|r3;retro_run();buttons=0;retro_run();assert(filter_requests==0);
    buttons=r3;retro_run();buttons=r3|l3;retro_run();buttons=l3;retro_run();buttons=0;retro_run();assert(filter_requests==0);
    buttons=l3;retro_run();retro_run();buttons=0;retro_run();assert(filter_requests==1&&opt_filter);
    for(int j=0;j<10;j++)retro_run();
    sprintf(name,"%s.bilinear",argv[3]);dump(name);
    opt_filter=false;changed=true;for(int j=0;j<10;j++)retro_run();
    sprintf(name,"%s.nearest",argv[3]);dump(name);
  }
  retro_unload_game();retro_deinit();dlclose(core);free(rom);
}
