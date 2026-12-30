#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "wario_color.c"
int main(int argc,char**argv){
 assert(argc==4);
 for(unsigned i=1;i<4;i++){
  assert(!setenv("MIKEOS_WARIO_COLOR_DIR",argv[i],1));
  for(unsigned k=2;k<4;k++){
   const struct wc_tile *base=k==2?wc_tiles2:wc_tiles3;
   unsigned n=k==2?sizeof wc_tiles2/sizeof wc_tiles2[0]:sizeof wc_tiles3/sizeof wc_tiles3[0];
   loaded_count=0;load_profile(k);
   if(i==1){assert(loaded_count==n);for(unsigned j=0;j<n;j++){assert(loaded_profile[j].hash==base[j].hash);assert(!memcmp(loaded_profile[j].material,base[j].material,64));}}
   else assert(loaded_count==0);
   printf("PASS path %u WL%u embedded %u loaded %zu\n",i,k,n,loaded_count);
  }
 }
}
