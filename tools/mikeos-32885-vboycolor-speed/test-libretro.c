#define _GNU_SOURCE
#include "libretro.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <dlfcn.h>
#include <stdarg.h>
#include <time.h>
static uint64_t vh=1469598103934665603ULL,ah=1469598103934665603ULL,sh=1469598103934665603ULL,an,vn;static uint16_t *movie;static size_t movie_n;static bool bench;static unsigned width,height,fmt=RETRO_PIXEL_FORMAT_0RGB1555,frame;static uint32_t*img;static char sysdir[4096],savedir[4096];
struct opt {char*key,*value;} opts[256];static unsigned nop;
static void logfn(enum retro_log_level l,const char*f,...){va_list a;va_start(a,f);vfprintf(stderr,f,a);va_end(a);}
static bool env(unsigned c,void*p){switch(c){case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:fmt=*(enum retro_pixel_format*)p;return true;
case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY:*(const char**)p=sysdir;return true;case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:*(const char**)p=savedir;return true;
case RETRO_ENVIRONMENT_GET_CAN_DUPE:*(bool*)p=true;return true;case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:{static bool sent;*(bool*)p=getenv("VB_SWITCH")&&frame>=60&&!sent;if(*(bool*)p)sent=true;return true;}
case RETRO_ENVIRONMENT_GET_CORE_OPTIONS_VERSION:*(unsigned*)p=0;return true;case RETRO_ENVIRONMENT_GET_LANGUAGE:*(unsigned*)p=0;return true;
case RETRO_ENVIRONMENT_SET_VARIABLES:{struct retro_variable*v=p;for(;v&&v->key&&nop<256;v++){const char*q=strchr(v->value,';');if(!q)continue;q++;while(*q==' ')q++;const char*e=strchr(q,'|');opts[nop]=(struct opt){strdup(v->key),strndup(q,e?(size_t)(e-q):strlen(q))};fprintf(stderr,"OPTION %s = %s [%s]\n",opts[nop].key,opts[nop].value,v->value);nop++;}return true;}
case RETRO_ENVIRONMENT_GET_VARIABLE:{struct retro_variable*v=p;v->value=NULL;if(!strcmp(v->key,"vboycolor_3d")&&getenv("VB_OUTPUT")){v->value=getenv("VB_SWITCH")&&frame>=60?"side-by-side":getenv("VB_OUTPUT");return true;}if(!strcmp(v->key,"vb_anaglyph_preset")&&getenv("VB_PRESET")){v->value=getenv("VB_PRESET");return true;}for(unsigned i=0;i<nop;i++)if(!strcmp(v->key,opts[i].key)){v->value=opts[i].value;return true;}return false;}
case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:((struct retro_log_callback*)p)->log=logfn;return true;case RETRO_ENVIRONMENT_SET_GEOMETRY:case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:case RETRO_ENVIRONMENT_SET_SUPPORT_NO_GAME:return true;
#ifdef RETRO_ENVIRONMENT_GET_INPUT_BITMASKS
case RETRO_ENVIRONMENT_GET_INPUT_BITMASKS:return false;
#endif
 default:return false;}}
static uint64_t hash(uint64_t h,const void*buf,size_t n){const uint8_t*p=buf;for(size_t i=0;i<n;i++)h=(h^p[i])*1099511628211ULL;return h;}
static void video(const void*p,unsigned w,unsigned h,size_t pitch){if(!p||p==RETRO_HW_FRAME_BUFFER_VALID||!w||!h)return;vn++;if(w!=width||h!=height){width=w;height=h;fprintf(stderr,"VIDEO %ux%u fmt%u pitch%zu\n",w,h,fmt,pitch);}if(!bench){unsigned bpp=fmt==RETRO_PIXEL_FORMAT_XRGB8888?4:2;for(unsigned y=0;y<h;y++)vh=hash(vh,(const uint8_t*)p+y*pitch,w*bpp);}}
static void aud(int16_t l,int16_t r){int16_t pair[2]={l,r};an++;if(!bench)ah=hash(ah,pair,4);}
static size_t audb(const int16_t*p,size_t n){an+=n;if(!bench)ah=hash(ah,p,n*4);return n;}
static void poll(void){}
static int16_t input(unsigned port,unsigned dev,unsigned idx,unsigned id){if(port||dev!=RETRO_DEVICE_JOYPAD||frame>=movie_n)return 0;if(id==RETRO_DEVICE_ID_JOYPAD_MASK)return movie[frame];return id<16&&((movie[frame]>>id)&1);}
static void shot(unsigned fr){if(!img)return;char n[64];sprintf(n,"frame-%05u.ppm",fr);FILE*f=fopen(n,"wb");fprintf(f,"P6\n%u %u\n255\n",width,height);for(unsigned i=0;i<width*height;i++){fputc(img[i]>>16,f);fputc(img[i]>>8,f);fputc(img[i],f);}fclose(f);}
#define LOAD(sym) __typeof__(&sym) p_##sym=dlsym(h,#sym);if(!p_##sym){fprintf(stderr,"missing %s\n",#sym);return 2;}
int main(int argc,char**argv){if(argc!=5)return 1;bench=getenv("VB_BENCH")!=NULL;FILE*moviefile=fopen(argv[4],"rb");if(!moviefile)return 8;fseek(moviefile,0,SEEK_END);movie_n=ftell(moviefile)/2;rewind(moviefile);movie=malloc(movie_n*2);if(fread(movie,2,movie_n,moviefile)!=movie_n)return 9;fclose(moviefile);void*h=dlopen(argv[1],RTLD_NOW|RTLD_LOCAL);if(!h){fprintf(stderr,"%s\n",dlerror());return 2;}LOAD(retro_set_environment);LOAD(retro_set_video_refresh);LOAD(retro_set_audio_sample);LOAD(retro_set_audio_sample_batch);LOAD(retro_set_input_poll);LOAD(retro_set_input_state);LOAD(retro_init);LOAD(retro_get_system_info);LOAD(retro_get_system_av_info);LOAD(retro_load_game);LOAD(retro_run);LOAD(retro_unload_game);LOAD(retro_deinit);LOAD(retro_serialize_size);LOAD(retro_serialize);
 realpath(".",sysdir);snprintf(savedir,sizeof savedir,"%s",sysdir);p_retro_set_environment(env);p_retro_set_video_refresh(video);p_retro_set_audio_sample(aud);p_retro_set_audio_sample_batch(audb);p_retro_set_input_poll(poll);p_retro_set_input_state(input);p_retro_init();struct retro_system_info si={0};p_retro_get_system_info(&si);fprintf(stderr,"CORE %s %s needpath=%d\n",si.library_name,si.library_version,si.need_fullpath);
 FILE*f=fopen(argv[2],"rb");if(!f){perror("ROM");return 3;}fseek(f,0,SEEK_END);size_t n=ftell(f);rewind(f);void*data=malloc(n);fread(data,1,n,f);fclose(f);char path[4096];realpath(argv[2],path);struct retro_game_info gi={.path=path,.data=si.need_fullpath?NULL:data,.size=si.need_fullpath?0:n};if(!p_retro_load_game(&gi)){fprintf(stderr,"load game failed\n");return 4;}struct retro_system_av_info av={0};p_retro_get_system_av_info(&av);fprintf(stderr,"AV %ux%u AR%.3f fps%.6f\n",av.geometry.base_width,av.geometry.base_height,av.geometry.aspect_ratio,av.timing.fps);
 unsigned count=atoi(argv[3]);size_t z=p_retro_serialize_size();void*state=malloc(z);struct timespec t0,t1;clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t0);for(frame=0;frame<count;frame++){p_retro_run();if(!bench&&frame%60==0){if(!p_retro_serialize(state,z))return 10;sh=hash(sh,state,z);}}clock_gettime(CLOCK_PROCESS_CPUTIME_ID,&t1);free(state);printf("PROOF %ux%u frames=%llu audio=%llu video=%016llx audiohash=%016llx state=%016llx\n",width,height,(unsigned long long)vn,(unsigned long long)an,(unsigned long long)vh,(unsigned long long)ah,(unsigned long long)sh);double elapsed=(t1.tv_sec-t0.tv_sec)+(t1.tv_nsec-t0.tv_nsec)/1e9;fprintf(stderr,"%u frames %.3fs %.2f fps\n",count,elapsed,count/elapsed);p_retro_unload_game();p_retro_deinit();dlclose(h);free(data);free(img);}
