#define _GNU_SOURCE
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <alsa/asoundlib.h>
#include "stereo-route.h"
static const char*lib;
static void load_route(const char*play,const char*cap,const char*extra){
 const char*template_path=getenv("MIKEOS_HOOK_TEMPLATE");
 const char*width_route=getenv("MIKEOS_HOOK_WIDTH_ROUTE");
 if(width_route){unlink(width_route);
  if(access("stereo62/hook-width",F_OK)==0){
   FILE*wf=fopen(width_route,"w");assert(wf);
   fprintf(wf,"hook_func.mikeos_stereo_route { lib \"%s\" func \"snd_config_hook_mikeos_stereo_route\" }\n@hooks [ { func mikeos_stereo_route pcm_lib \"%s\" } ]\n",lib,lib);
   fclose(wf);
  }
 }
 const char*route_path=getenv("MIKEOS_HOOK_ROUTE");
 FILE*f=fopen(template_path?route_path:"stereo62/hook-test.conf","w");assert(f);
 if(!template_path)fprintf(f,"@hooks [ { func mikeos_stereo_route pcm_lib \"%s\" } ]\nhook_func.mikeos_stereo_route { lib \"%s\" func \"snd_config_hook_mikeos_stereo_route\" }\n",lib,lib);
 fprintf(f,"pcm.!default { type asym playback.pcm %s capture.pcm %s }\nctl.!default { type hw card 1 }\n%s\n",play,cap,extra);
 fclose(f);
 assert(setenv("ALSA_CONFIG_PATH",template_path?template_path:"stereo62/hook-test.conf",1)==0);
 snd_config_update_free_global();int rc=snd_config_update();if(rc<0)fprintf(stderr,"ALSA update %s\n",snd_strerror(rc));assert(rc>=0);snd_config_t*probe=NULL;assert(snd_config_search_definition(snd_config,"pcm","default",&probe)>=0);snd_config_delete(probe);
}
static snd_config_t*node(const char*path){snd_config_t*x=NULL;assert(snd_config_search(snd_config,path,&x)>=0);return x;}
static void capture(void){
 assert(mikeos_route_eq(node("pcm.default.capture.pcm"),"type","plug"));
 assert(mikeos_route_eq(node("pcm.default.capture.pcm"),"route_policy","copy"));
 assert(mikeos_route_eq(node("pcm.default.capture.pcm.slave"),"pcm","hw:0"));
 assert(mikeos_route_int(node("ctl.default"),"card",1));
}
int main(int argc,char**argv){
 assert(argc==2);lib=argv[1];
 assert(setenv("MIKEOS_STEREO_WIDTH_FILE","stereo62/hook-width",1)==0);
 unlink("stereo62/hook-width");
 const char*cap="{ type plug route_policy copy slave { pcm \"hw:0\" format S16_LE channels 2 rate 48000 } }";
 const char*wired="{ type plug slave { pcm \"hw:1\" format S16_LE channels 2 rate 48000 } }";
 const char*bt="{ type plug slave.pcm { type bluealsa device \"AA:BB:CC:DD:EE:FF\" profile \"a2dp\" } }";
 const char*speaker="{ type plug slave { pcm { type banana_eq slave.pcm \"hw:1\" } format S16_LE channels 2 rate 48000 } }";
 char extra[1024];snprintf(extra,sizeof extra,"pcm_type.banana_eq { lib \"%s\" }",lib);
 /* OFF preserves unmodified routes, including negotiated Bluetooth format. */
 load_route(wired,cap,"");assert(mikeos_route_eq(node("pcm.default.playback.pcm.slave"),"pcm","hw:1"));capture();
 load_route(bt,cap,"");assert(mikeos_route_eq(node("pcm.default.playback.pcm.slave.pcm"),"type","bluealsa"));capture();
 FILE*mark=fopen("stereo62/hook-width","w");assert(mark);fputs("1\n",mark);fclose(mark);
 load_route(wired,cap,"");
 snd_config_t*x=node("pcm.default.playback.pcm.slave.pcm");
 assert(mikeos_route_eq(x,"type","banana_eq")&&mikeos_route_eq(x,"file","")&&mikeos_route_int(x,"tap",0));
 assert(mikeos_route_eq(node("pcm.default.playback.pcm.slave.pcm.slave"),"pcm","hw:1"));
 assert(mikeos_route_eq(node("pcm_type.banana_eq"),"lib",lib));capture();
 assert(mikeos_route_wrap(snd_config,lib)==0); /* idempotent */
 load_route(bt,cap,"");x=node("pcm.default.playback.pcm.slave.pcm");
 assert(mikeos_route_eq(x,"type","banana_eq")&&mikeos_route_int(x,"tap",0));
 x=node("pcm.default.playback.pcm.slave.pcm.slave.pcm");assert(mikeos_route_eq(x,"type","plug"));
 x=node("pcm.default.playback.pcm.slave.pcm.slave.pcm.slave.pcm");
 assert(mikeos_route_eq(x,"type","bluealsa")&&mikeos_route_eq(x,"device","AA:BB:CC:DD:EE:FF")&&mikeos_route_eq(x,"profile","a2dp"));capture();
 load_route(speaker,cap,extra);x=node("pcm.default.playback.pcm.slave.pcm");
 assert(mikeos_route_eq(x,"type","banana_eq")&&mikeos_route_eq(node("pcm.default.playback.pcm.slave.pcm.slave"),"pcm","hw:1"));
 snd_config_t*ignored;assert(snd_config_search(x,"tap",&ignored)<0&&snd_config_search(x,"file",&ignored)<0);capture();
 load_route("\"null\"",cap,"");assert(mikeos_route_eq(node("pcm.default"),"playback.pcm","null"));capture();
 load_route("{ type plug slave { pcm \"hw:1\" format S16_LE channels 1 rate 44100 } }",cap,"");assert(mikeos_route_eq(node("pcm.default.playback.pcm.slave"),"pcm","hw:1"));capture();
 load_route("{ type plug slave.pcm { type bluealsa device \"bad\" profile \"a2dp\" } }",cap,"");assert(mikeos_route_eq(node("pcm.default.playback.pcm.slave.pcm"),"type","bluealsa"));capture();
 unlink("stereo62/hook-width");load_route(wired,cap,"");assert(mikeos_route_eq(node("pcm.default.playback.pcm.slave"),"pcm","hw:1"));capture();snd_config_update_free_global();puts("Actual ALSA hook: wired, A2DP, speaker passthrough, null, unknown, route changes, capture/mixer invariance PASS");return 0;
}
