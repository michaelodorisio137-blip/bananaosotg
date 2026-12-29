#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "wario_color.c"
int main(int argc,char**argv){
 assert(argc==2);setenv("MIKEOS_WARIO_COLOR_DIR",argv[1],1);
 for(unsigned k=2;k<4;k++){
   loaded_count=0;load_profile(k);
   const struct wc_tile*base=k==2?wc_tiles2:wc_tiles3;
   unsigned n=k==2?sizeof wc_tiles2/sizeof wc_tiles2[0]:sizeof wc_tiles3/sizeof wc_tiles3[0];
   assert(loaded_count==n);
   for(unsigned i=0;i<n;i++){assert(loaded_profile[i].hash==base[i].hash);assert(!memcmp(loaded_profile[i].material,base[i].material,64));}
 }
 setenv("MIKEOS_WARIO_COLOR_DIR","/nonexistent",1);loaded_count=0;load_profile(2);assert(!loaded_count);
 puts("PASS both persistent profiles equal embedded fallback; missing pack fails closed.");
}
