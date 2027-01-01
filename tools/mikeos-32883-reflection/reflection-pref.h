#ifndef MIKEOS_REFLECTION_PREF_H
#define MIKEOS_REFLECTION_PREF_H
/* Shared cosmetic option. Only the dedicated preference is written; never
 * rewrite settings.conf, game profiles, save states or other user data. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
static inline const char* reflection_pref_path(void){
 const char*p=getenv("MIKEOS_REFLECTION_PREF");return p&&*p?p:"/data/banana/reflection.mode";
}
static inline bool reflection_pref_read(const char*path){
 FILE*f=fopen(path,"r");if(!f)return true;
 char b[8]={0};size_t n=fread(b,1,sizeof b-1,f);int extra=fgetc(f);fclose(f);
 return !(n==4&&extra==EOF&&!memcmp(b,"off\n",4));
}
static inline bool reflection_pref_write(const char*path,bool on){
 char tmp[4096];int n=snprintf(tmp,sizeof tmp,"%s.XXXXXX",path);
 if(n<0||(size_t)n>=sizeof tmp)return false;
 int fd=mkstemp(tmp);if(fd<0)return false;
 const char*data=on?"on\n":"off\n";size_t len=on?3:4;
 bool ok=write(fd,data,len)==(ssize_t)len&&fsync(fd)==0;
 if(close(fd))ok=false;
 if(ok)ok=rename(tmp,path)==0;
 if(!ok)unlink(tmp);return ok;
}
#endif
