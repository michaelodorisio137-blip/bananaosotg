#include "reflection-pref.h"
#include <assert.h>
int main(void){
 char dir[]="/tmp/reflection-pref.XXXXXX";assert(mkdtemp(dir));char name[256];snprintf(name,sizeof name,"%s/mode",dir);
 assert(reflection_pref_read(name));assert(reflection_pref_write(name,false));assert(!reflection_pref_read(name));assert(reflection_pref_write(name,true));assert(reflection_pref_read(name));assert(!reflection_pref_write("/nonexistent-dir/mode",false));
 FILE*f=fopen(name,"w");assert(f);fputs("off\nextra",f);fclose(f);assert(reflection_pref_read(name));
 unlink(name);rmdir(dir);puts("PASS defaults, atomic toggle persistence, invalid input, write failure");
}
