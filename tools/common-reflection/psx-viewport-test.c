#define _GNU_SOURCE
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dlfcn.h>
struct geometry { unsigned base_width,base_height,max_width,max_height; float aspect_ratio; };
struct timing { double fps,sample_rate; };
struct av_info { struct geometry geometry; struct timing timing; };
struct game_info { const char *path; const void *data; size_t size; const char *meta; };
static unsigned w,h,fmt,frames,framesize,bpp;
static unsigned char pixels[640*480*4];
static bool environment(unsigned cmd, void *p) {
  static const char *dir="/tmp";
  switch(cmd) {
  case 3: *(bool*)p=true; return true;
  case 9: case 30: case 31: *(const char**)p=dir; return true;
  case 10: fmt=*(unsigned*)p; return fmt<=2;
  case 15: { const char **q=p; q[1]=NULL; if(!strcmp(q[0],"pcsx_rearmed_bios"))q[1]="hle"; return q[1]!=NULL; }
  case 16: case 18: case 35: return true;
  case 17: *(bool*)p=false; return true;
  case 52: *(unsigned*)p=0; return true;
  default: return false;
  }
}
static void video(const void *p,unsigned x,unsigned y,size_t pitch) {
  if(!p)return;
  w=x;h=y;bpp=fmt==1?4:2;frames++;
  if(x<=640&&y<=480&&pitch>=x*bpp){
    framesize=x*y*bpp;
    for(unsigned j=0;j<y;j++)memcpy(pixels+j*x*bpp,(const unsigned char*)p+j*pitch,x*bpp);
  }
}
static void audio(int16_t l,int16_t r){(void)l;(void)r;}
static size_t batch(const int16_t *p,size_t n){(void)p;return n;}
static void poll_input(void){}
static int16_t input(unsigned p,unsigned d,unsigned i,unsigned id){(void)p;(void)d;(void)i;(void)id;return 0;}
#define SYM(T,N,A) T (*N) A = dlsym(core,#N); assert(N)
int main(int argc,char **argv){
  assert(argc==3);
  void *core=dlopen(argv[1],RTLD_NOW); if(!core){fprintf(stderr,"%s\n",dlerror());return 1;}
  SYM(void,retro_set_environment,(bool(*)(unsigned,void*)));
  SYM(void,retro_set_video_refresh,(void(*)(const void*,unsigned,unsigned,size_t)));
  SYM(void,retro_set_audio_sample,(void(*)(int16_t,int16_t)));
  SYM(void,retro_set_audio_sample_batch,(size_t(*)(const int16_t*,size_t)));
  SYM(void,retro_set_input_poll,(void(*)(void)));
  SYM(void,retro_set_input_state,(int16_t(*)(unsigned,unsigned,unsigned,unsigned)));
  SYM(void,retro_init,(void)); SYM(void,retro_deinit,(void)); SYM(void,retro_run,(void));
  SYM(bool,retro_load_game,(const struct game_info*)); SYM(void,retro_unload_game,(void));
  SYM(void,retro_get_system_av_info,(struct av_info*));
  retro_set_environment(environment); retro_set_video_refresh(video);
  retro_set_audio_sample(audio);retro_set_audio_sample_batch(batch);
  retro_set_input_poll(poll_input);retro_set_input_state(input);retro_init();
  FILE *f=fopen(argv[2],"rb");assert(f); assert(!fseek(f,0,SEEK_END));long sz=ftell(f);assert(sz>0&&sz<8*1024*1024);rewind(f);unsigned char *rom=malloc((size_t)sz);assert(rom&&fread(rom,1,(size_t)sz,f)==(size_t)sz);fclose(f);
  struct game_info info={argv[2],rom,(size_t)sz,NULL};
  assert(retro_load_game(&info));
  struct av_info av={0};retro_get_system_av_info(&av);
  for(unsigned i=0;i<100;i++)retro_run();
  unsigned changed=0;
  if(framesize&&w==320&&h==240)for(unsigned y=50;y<190;y++)for(unsigned x=1;x<31;x++)if(memcmp(pixels+(y*w+x)*bpp,pixels+(y*w+x-1)*bpp,bpp))changed++;
  printf("CORE %s expanded=%s av=%ux%u aspect=%.4f callback=%ux%u frames=%u fmt=%u left-edge-pixel-changes=%u\n",argv[1],getenv("AZEEZ_EXPANDED_VIEWPORT")?"yes":"no",av.geometry.base_width,av.geometry.base_height,av.geometry.aspect_ratio,w,h,frames,fmt,changed);
  assert(frames&&w&&h);
  if(getenv("AZEEZ_EXPANDED_VIEWPORT")&&strstr(argv[1],"fceumm"))assert(av.geometry.base_width==320&&av.geometry.base_height==240&&w==320&&h==240&&changed>100);
  const char *dump=getenv("NES_TEST_FRAME"); if(dump){FILE *o=fopen(dump,"wb");assert(o&&fwrite(pixels,1,framesize,o)==framesize);fclose(o);}
  retro_unload_game();retro_deinit();dlclose(core);free(rom);
}
