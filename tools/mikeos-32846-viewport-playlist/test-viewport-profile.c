#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>
#include <assert.h>
#include "layer_profile.h"
int main(void){
 char tmp[]="/tmp/mikeos-viewport-profile-XXXXXX";assert(mkdtemp(tmp));
 char save[4096],normal[4096],qa[4096];snprintf(save,sizeof save,"%s/test.sav",tmp);
 unsetenv("MIKEOS_VIEWPORT_TEST");assert(profile_path(save,"fixture.layers",normal));
 setenv("MIKEOS_VIEWPORT_TEST","1",1);assert(profile_path(save,"fixture.layers",qa));
 assert(strstr(normal,"/.michaelgb-layers/fixture.layers")&&strstr(qa,"/.michaelgb-viewport-test/fixture.layers")&&strcmp(normal,qa));
 struct gb_layers old=layers_auto_default();old.layout=0;assert(profile_save(normal,old));
 struct gb_layers now=layers_auto_default();assert(now.layout);assert(profile_save(qa,now));
 assert(profile_load(normal,&old)&&!old.layout);assert(profile_load(qa,&now)&&now.layout);
 printf("PASS native test profiles isolated; original user preference remains off.\n");
}
