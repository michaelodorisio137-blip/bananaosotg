#ifndef MIKEOS_SPEED_PROBE_H
#define MIKEOS_SPEED_PROBE_H
/* Owner-approved runtime only. No game IDs, names, screenshots, guest
 * memory, or audio. One bounded report per roughly one second. */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#ifndef SP_DIR
#define SP_DIR "/run/banana/mikeos-assist"
#endif
enum {SP_CORE,SP_EXTERIOR,SP_COMPOSE,SP_PRESENT,SP_AUDIO,SP_WAIT,SP_TOTAL,SP_N};
struct speed_probe{
 bool enabled;unsigned poll,frames,advanced,late,mode;double start,expected,sum[SP_N],max[SP_N],exterior;
};
static inline double sp_now(void){struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);return t.tv_sec+t.tv_nsec*1e-9;}
static inline bool sp_marker(void){
 struct stat d,s;time_t now=time(NULL);
 return !lstat(SP_DIR,&d)&&S_ISDIR(d.st_mode)&&d.st_uid==geteuid()&&!(d.st_mode&0077)&&
 !lstat(SP_DIR "/speed-probe.enable",&s)&&S_ISREG(s.st_mode)&&s.st_uid==geteuid()&&(s.st_mode&0777)==0600&&!s.st_size&&now>=s.st_mtime-1&&now-s.st_mtime<=5;
}
static inline void sp_reset(struct speed_probe*p,double n){
 p->frames=p->advanced=p->late=0;p->start=n;memset(p->sum,0,sizeof p->sum);memset(p->max,0,sizeof p->max);
}
static inline double sp_begin(struct speed_probe*p){
 if(!p->poll||++p->poll>=30){p->poll=1;bool a=sp_marker();if(a!=p->enabled){p->enabled=a;sp_reset(p,a?sp_now():0);}}
 p->exterior=0;
 return p->enabled?sp_now():0;
}
static inline double sp_stamp(struct speed_probe*p){return p->enabled?sp_now():0;}
static inline void sp_report(struct speed_probe*p,const char *leaf,double end){
 if(!p->enabled||!p->frames||end-p->start<1.0)return;
 if(!sp_marker()){p->enabled=false;sp_reset(p,0);return;}
 char dest[256],tmp[256];int n=snprintf(dest,sizeof dest,"%s/%s",SP_DIR,leaf);
 int m=snprintf(tmp,sizeof tmp,"%s/.speed-%ld-XXXXXX",SP_DIR,(long)getpid());
 if(n<0||m<0||n>=(int)sizeof dest||m>=(int)sizeof tmp){sp_reset(p,end);return;}
 int fd=mkstemp(tmp);if(fd>=0){fchmod(fd,0600);FILE*f=fdopen(fd,"w");if(f){
  fprintf(f,"{\"version\":1,\"epoch_seconds\":%lld,\"pid\":%ld,\"mode\":%u,\"frames\":%u,\"advanced\":%u,\"late_frames\":%u,\"window_ms\":%.3f,\"target_fps\":%.5f,\"avg_ms\":[",(long long)time(NULL),(long)getpid(),p->mode,p->frames,p->advanced,p->late,(end-p->start)*1000,p->expected);
  for(unsigned i=0;i<SP_N;i++)fprintf(f,"%s%.4f",i?",":"",p->sum[i]*1000/p->frames);
  fputs("],\"max_ms\":[",f);for(unsigned i=0;i<SP_N;i++)fprintf(f,"%s%.4f",i?",":"",p->max[i]*1000);fputs("]}\n",f);
  if(!fclose(f)&&sp_marker())rename(tmp,dest);else unlink(tmp);
 }else close(fd);unlink(tmp);}
 sp_reset(p,end);
}
static inline void sp_finish(struct speed_probe*p,const char*leaf,unsigned mode,unsigned advanced,double fps,double core,double exterior,double compose,double present,double audio,double wait,double total,double end){
 if(!p->enabled)return;
 if(p->mode!=mode||p->expected!=fps){sp_reset(p,end-total);p->mode=mode;p->expected=fps;}
 double v[SP_N]={core,exterior,compose,present,audio,wait,total};p->frames++;p->advanced+=advanced;
 if(total-wait>1.0/fps)p->late++;
 for(unsigned i=0;i<SP_N;i++){if(v[i]<0)v[i]=0;p->sum[i]+=v[i];if(v[i]>p->max[i])p->max[i]=v[i];}
 sp_report(p,leaf,end);
}
#endif
