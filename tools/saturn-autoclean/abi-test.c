#include <assert.h>
#include <stdio.h>
#include <dlfcn.h>
#include <string.h>
#include "libretro.h"
static int filter_found;
static bool env(unsigned cmd,void *data){
 if(cmd==RETRO_ENVIRONMENT_SET_VARIABLES){
  const struct retro_variable *v=data;
  for(;v->key;v++)if(!strcmp(v->key,"yabasanshiro_texture_filter")){
   assert(!strcmp(v->value,"VDP2 texture filtering; point|bilinear"));filter_found=1;
  }
 }
 return true;
}
static void load(const char *path,struct retro_system_info *info,int patched){
 void *h=dlopen(path,RTLD_NOW|RTLD_LOCAL);
 if(!h){fprintf(stderr,"dlopen: %s\n",dlerror());return;}
 unsigned (*ver)(void)=dlsym(h,"retro_api_version");
 void (*i)(struct retro_system_info*)=dlsym(h,"retro_get_system_info");
 void (*set)(retro_environment_t)=dlsym(h,"retro_set_environment");
 assert(ver&&i&&set&&ver()==RETRO_API_VERSION);
 i(info);assert(info->library_name&&info->library_version);
 // Keep handles live while comparing strings.
 filter_found=0;set(env);assert(filter_found==patched);
}
int main(int argc,char **argv){
 assert(argc==3);
 struct retro_system_info old={0},new={0};
 load(argv[1],&old,0);load(argv[2],&new,1);
 assert(old.library_name&&new.library_name);
 assert(!strcmp(old.library_name,new.library_name));
 fprintf(stderr,"Versions: old=%s new=%s\n",old.library_version,new.library_version);assert(!strcmp(old.library_version,new.library_version));
 assert(old.need_fullpath==new.need_fullpath&&old.block_extract==new.block_extract);
 assert(!strcmp(old.valid_extensions,new.valid_extensions));
 printf("PASS exact firmware loader ABI, core identity %s %s, actual registered Point/Bilinear option\n",new.library_name,new.library_version);
}
