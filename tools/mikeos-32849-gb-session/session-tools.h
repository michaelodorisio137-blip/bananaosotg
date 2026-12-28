/* MichaelBoy manual cheats and save states. Host-side, exact ROM key. */
#ifndef MICHAELBOY_SESSION_TOOLS
#define MICHAELBOY_SESSION_TOOLS
#include "Core/gb.h"
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
enum { MB_CHEATS_MAX=64, MB_STATE_SLOTS=5, MB_STATE_MAX=16*1024*1024 };
struct mb_tools {
 char base[4096]; bool ready,enabled;
 unsigned count,slot;
 struct { char code[10]; bool enabled; } code[MB_CHEATS_MAX];
};
static bool mb_path(const struct mb_tools*t,const char*suffix,char path[4096]){
 int n=t->ready?snprintf(path,4096,"%s.%s",t->base,suffix):-1;
 return n>=0&&n<4096;
}
static bool mb_state_path(const struct mb_tools*t,char path[4096]){
 char suffix[16];snprintf(suffix,sizeof suffix,"state%u",t->slot+1);return mb_path(t,suffix,path);
}
static bool mb_regular(const char*path){
 struct stat st;return !lstat(path,&st)&&S_ISREG(st.st_mode);
}
static bool mb_write(const char*path,const void*buf,size_t len){
 char temp[4096];int n=snprintf(temp,sizeof temp,"%s.XXXXXX",path);
 if(n<0||n>=(int)sizeof temp)return false;
 int fd=mkstemp(temp);if(fd<0)return false;
 const uint8_t*p=buf;bool ok=true;
 while(len){ssize_t w=write(fd,p,len);if(w<0&&errno==EINTR)continue;if(w<=0){ok=false;break;}p+=w;len-=w;}
 if(ok&&fsync(fd))ok=false;
 if(close(fd))ok=false;
 if(ok&&!rename(temp,path))return true;unlink(temp);return false;
}
static uint8_t *mb_read(const char*path,size_t max,size_t*len){
 int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
 if(fd<0)return NULL;struct stat st;
 if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size<=0||(uint64_t)st.st_size>max){close(fd);return NULL;}
 *len=(size_t)st.st_size;uint8_t*b=malloc(*len+1);if(!b){close(fd);return NULL;}
 size_t pos=0;while(pos<*len){ssize_t n=read(fd,b+pos,*len-pos);if(n<0&&errno==EINTR)continue;if(n<=0)break;pos+=n;}
 close(fd);if(pos!=*len){free(b);return NULL;}b[*len]=0;return b;
}
static bool mb_code(const char*raw,char out[10]){
 size_t n=0;for(;*raw;raw++){unsigned char c=(unsigned char)*raw;if(c=='-'||c==' ')continue;
 if(!isxdigit(c)||n==9)return false;out[n++]=toupper(c);}
 out[n]=0;
 return n==6||n==8||n==9;
}
static bool mb_apply(struct mb_tools*t,GB_gameboy_t*g){
 GB_remove_all_cheats(g);
 for(unsigned i=0;i<t->count;i++)if(!GB_import_cheat(g,t->code[i].code,t->code[i].code,t->code[i].enabled)){
  GB_remove_all_cheats(g);GB_set_cheats_enabled(g,false);return false;
 }
 GB_set_cheats_enabled(g,t->enabled);return true;
}
static bool mb_persist(const struct mb_tools*t){
 char path[4096],buf[2048];if(!mb_path(t,"cheats",path))return false;
 size_t n=snprintf(buf,sizeof buf,"MichaelBoy-cheats-v1 %u\n",t->enabled?1:0);
 for(unsigned i=0;i<t->count;i++)n+=snprintf(buf+n,sizeof buf-n,"%u %s\n",t->code[i].enabled?1:0,t->code[i].code);
 return mb_write(path,buf,n);
}
static bool mb_init(struct mb_tools*t,GB_gameboy_t*g,const char*profile){
 memset(t,0,sizeof *t);GB_set_cheats_enabled(g,false);
 if(!profile)return false;
 int n=snprintf(t->base,sizeof t->base,"%s",profile);t->ready=n>0&&n<(int)sizeof t->base-32;
 char path[4096];if(!mb_path(t,"cheats",path))return false;
 struct stat st;if(lstat(path,&st))return errno==ENOENT;
 size_t len;uint8_t*buf=mb_read(path,2048,&len);if(!buf)return false;
 char*ctx=NULL,*line=strtok_r((char*)buf,"\n",&ctx);unsigned on=0;char extra;
 bool ok=line&&sscanf(line,"MichaelBoy-cheats-v1 %u%c",&on,&extra)==1&&on<=1;
 t->enabled=on!=0;
 while(ok&&(line=strtok_r(NULL,"\n",&ctx))){
  char raw[20],code[10];unsigned e;
  if(t->count>=MB_CHEATS_MAX||sscanf(line,"%u %19s%c",&e,raw,&extra)!=2||e>1||!mb_code(raw,code)){ok=false;break;}
  strcpy(t->code[t->count].code,code);t->code[t->count++].enabled=e;
 }
 free(buf);if(ok)ok=mb_apply(t,g);
 if(!ok){t->count=0;t->enabled=false;GB_remove_all_cheats(g);GB_set_cheats_enabled(g,false);}
 return ok;
}
static bool mb_commit(struct mb_tools*t,GB_gameboy_t*g,const struct mb_tools*old){
 if(mb_apply(t,g)&&mb_persist(t))return true;
 *t=*old;mb_apply(t,g);return false;
}
static bool mb_add(struct mb_tools*t,GB_gameboy_t*g,const char*raw){
 char code[10];if(!t->ready||t->count>=MB_CHEATS_MAX||!mb_code(raw,code))return false;
 for(unsigned i=0;i<t->count;i++)if(!strcmp(t->code[i].code,code))return false;
 struct mb_tools old=*t;strcpy(t->code[t->count].code,code);t->code[t->count++].enabled=true;t->enabled=true;
 return mb_commit(t,g,&old);
}
static bool mb_toggle(struct mb_tools*t,GB_gameboy_t*g,int i){
 if(!t->ready||i>=(int)t->count||i< -1)return false;
 struct mb_tools old=*t;if(i<0)t->enabled=!t->enabled;else t->code[i].enabled=!t->code[i].enabled;
 return mb_commit(t,g,&old);
}
static bool mb_remove(struct mb_tools*t,GB_gameboy_t*g,unsigned i){
 if(!t->ready||i>=t->count)return false;
 struct mb_tools old=*t;memmove(&t->code[i],&t->code[i+1],(t->count-i-1)*sizeof t->code[0]);t->count--;
 return mb_commit(t,g,&old);
}
static bool mb_save_state(const struct mb_tools*t,GB_gameboy_t*g){
 char path[4096];if(!mb_state_path(t,path))return false;
 size_t n=GB_get_save_state_size(g);if(!n||n>MB_STATE_MAX)return false;
 uint8_t*b=malloc(n);if(!b)return false;GB_save_state_to_buffer(g,b);bool ok=mb_write(path,b,n);free(b);return ok;
}
static bool mb_load_state(const struct mb_tools*t,GB_gameboy_t*g){
 char path[4096];if(!mb_state_path(t,path))return false;
 size_t n;uint8_t*b=mb_read(path,MB_STATE_MAX,&n);if(!b)return false;
 size_t oldn=GB_get_save_state_size(g);uint8_t*old=oldn&&oldn<=MB_STATE_MAX?malloc(oldn):NULL;
 if(!old){free(b);return false;}GB_save_state_to_buffer(g,old);
 bool ok=GB_load_state_from_buffer(g,b,n)==0;
 if(!ok)GB_load_state_from_buffer(g,old,oldn);
 free(old);free(b);GB_set_cheats_enabled(g,t->enabled);return ok;
}
#endif
