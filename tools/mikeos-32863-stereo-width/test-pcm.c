#define _GNU_SOURCE
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <unistd.h>
#include <alsa/asoundlib.h>
#include "stereo-width.h"
#define N 4096
static int16_t input[N*2],normal[N*2],wide[N*2],ref[N*2],tapbuf[N*2];
static const char *mark="stereo62/pcm-width";
static const char *sock="stereo62/pcm-tap.sock";
static void marker(int enabled){
 unlink(mark);if(enabled){FILE*f=fopen(mark,"w");assert(f);fputs("1\n",f);assert(!fclose(f));}
}
static void samples(void){
 uint32_t z=0x1423;
 for(unsigned i=0;i<N;i++){
  z=1664525u*z+1013904223u;int16_t l=z>>16;
  z=1664525u*z+1013904223u;int16_t r=z>>16;
  if(i%11==0)l=r=0;else if(i%11==1)r=l;else if(i%11==2)r=0;else if(i%11==3)l=32767,r=-32768;
  input[2*i]=l;input[2*i+1]=r;mikeos_width_pair(l,r,MIKEOS_WIDTH_Q,&wide[2*i],&wide[2*i+1]);
 }
}
static int open_tap(void){
 unlink(sock);int fd=socket(AF_UNIX,SOCK_DGRAM|SOCK_NONBLOCK,0);if(fd<0&&errno==EPERM&&!getenv("MIKEOS_REQUIRE_TAP"))return -1;assert(fd>=0);
 struct sockaddr_un a={.sun_family=AF_UNIX};snprintf(a.sun_path,sizeof a.sun_path,"%s",sock);
 assert(bind(fd,(struct sockaddr*)&a,sizeof a)==0&&chmod(sock,0600)==0);return fd;
}
static unsigned drain_tap(int fd){
 unsigned n=0;for(;;){ssize_t k=recv(fd,tapbuf+n, sizeof tapbuf -2*n,MSG_DONTWAIT);
  if(k<0){assert(errno==EAGAIN||errno==EWOULDBLOCK);break;}
  assert(k%4==0);n+=k/2;if(n==N*2)break;
 }return n;
}
static snd_pcm_t*open_pcm(const char*lib,const char*eq,int tap,const char*raw,snd_config_t**root){
 char conf[4096];snprintf(conf,sizeof conf,
 "pcm_type.banana_eq { lib \"%s\" }\npcm.null { type null }\npcm.test { type plug slave { pcm { type banana_eq file \"%s\" tap %d slave.pcm { type file slave.pcm \"null\" file \"%s\" format \"raw\" } } format S16_LE channels 2 rate 48000 } }\n",lib,eq,tap,raw);
 unlink(raw);assert(snd_config_load_string(root,conf,strlen(conf))>=0);
 snd_pcm_t*p=NULL;int e=snd_pcm_open_lconf(&p,"test",SND_PCM_STREAM_PLAYBACK,0,*root);
 if(e<0)fprintf(stderr,"open %s\n",snd_strerror(e));assert(e>=0);
 e=snd_pcm_set_params(p,SND_PCM_FORMAT_S16_LE,SND_PCM_ACCESS_RW_INTERLEAVED,2,48000,1,20000);
 if(e<0)fprintf(stderr,"params %s\n",snd_strerror(e));assert(e>=0);return p;
}
static void write_pcm(snd_pcm_t*p,const int16_t*s,unsigned frames){
 while(frames){snd_pcm_sframes_t n=snd_pcm_writei(p,s,frames);if(n<0)fprintf(stderr,"write %s\n",snd_strerror(n));assert(n>0);s+=n*2;frames-=n;}
}
static void read_pcm(const char*raw,int16_t*out,unsigned frames){
 FILE*f=fopen(raw,"rb");assert(f);assert(fread(out,4,frames,f)==frames);assert(fgetc(f)==EOF);fclose(f);
}
static void run(const char*lib,const char*eq,int tap,int enabled,int16_t*out){
 marker(enabled);snd_config_t*root=NULL;const char*raw="stereo62/test-audio.raw";snd_pcm_t*p=open_pcm(lib,eq,tap,raw,&root);write_pcm(p,input,N);assert(snd_pcm_drain(p)==0);snd_pcm_close(p);snd_config_delete(root);read_pcm(raw,out,N);
}
int main(int argc,char**argv){
 assert(argc==3);const char*lib=argv[1],*old=argv[2];
 assert(setenv("MIKEOS_STEREO_WIDTH_FILE",mark,1)==0);samples();
 /* New speaker without EQ: normal bit-exact. */
 run(lib,"",0,0,normal);assert(!memcmp(input,normal,sizeof normal));
 run(lib,"",0,1,ref);assert(!memcmp(wide,ref,sizeof ref));
 for(unsigned i=0;i<N;i++)assert((int)ref[2*i]+ref[2*i+1]==(int)input[2*i]+input[2*i+1]);
 /* Existing EQ off vs baseline old plugin, with real synthetic profile. */
 FILE*f=fopen("stereo62/test-eq.txt","w");assert(f);fputs("Preamp: -8 dB\nFilter 1: ON PK Fc 1550 Hz Gain -4 dB Q 2\n",f);fclose(f);
 /* old plugin lacks tap field; omit it by making an exact legacy config. */
 {
  char conf[4096];const char*raw="stereo62/test-old.raw";
  snprintf(conf,sizeof conf,"pcm_type.banana_eq { lib \"%s\" }\npcm.null { type null }\npcm.test { type plug slave { pcm { type banana_eq file \"stereo62/test-eq.txt\" slave.pcm {type file slave.pcm \"null\" file \"%s\" format \"raw\"} } format S16_LE channels 2 rate 48000 } }\n",old,raw);
  unlink(raw);snd_config_t*root=NULL;snd_pcm_t*p=NULL;assert(snd_config_load_string(&root,conf,strlen(conf))>=0);
  assert(snd_pcm_open_lconf(&p,"test",SND_PCM_STREAM_PLAYBACK,0,root)>=0);
  assert(snd_pcm_set_params(p,SND_PCM_FORMAT_S16_LE,SND_PCM_ACCESS_RW_INTERLEAVED,2,48000,1,20000)>=0);
  write_pcm(p,input,N);assert(!snd_pcm_drain(p));snd_pcm_close(p);snd_config_delete(root);read_pcm(raw,normal,N);
 }
 run(lib,"stereo62/test-eq.txt",0,0,ref);assert(!memcmp(normal,ref,sizeof normal));
 /* TV gets same widened stereo before EQ; tap0 routes send nothing. */
 int fd=open_tap();if(fd>=0){run(lib,"stereo62/test-eq.txt",1,1,ref);
 unsigned n=drain_tap(fd);assert(n>=960&&!(n&1));assert(!memcmp(tapbuf,wide,n*2));
 run(lib,"",0,1,ref);assert(drain_tap(fd)==0);
 run(lib,"stereo62/test-eq.txt",1,0,ref);n=drain_tap(fd);assert(n>=960&&!(n&1));assert(!memcmp(tapbuf,input,n*2));close(fd);unlink(sock);}else puts("AF_UNIX prohibited by host sandbox; actual tap test deferred to ARM CI");
 /* Real live toggle: current PCM remains open. Each stereo sum stays
  * exact and tail settles to original or 130% within 10 ms poll + ramp. */
 marker(0);snd_config_t*root=NULL;const char*raw="stereo62/test-live.raw";snd_pcm_t*p=open_pcm(lib,"",0,raw,&root);
 write_pcm(p,input,N);marker(1);write_pcm(p,input,N);marker(0);write_pcm(p,input,N);assert(!snd_pcm_drain(p));snd_pcm_close(p);snd_config_delete(root);
 static int16_t all[3*N*2];read_pcm(raw,all,3*N);
 assert(!memcmp(all,input,sizeof input));
 assert(!memcmp(all+N*2+2048,wide+2048,(N*2-2048)*2));
 assert(!memcmp(all+2*N*2+2048,input+2048,(N*2-2048)*2));
 for(unsigned i=0;i<3*N;i++)assert((int)all[2*i]+all[2*i+1]==(int)input[(2*i)%(N*2)]+input[(2*i+1)%(N*2)]);
 marker(0);
 puts("Real ALSA PCM: OFF bit-exact, prior EQ bit-exact, Wide exact bounded side, mono sum, live ramps PASS");if(fd>=0)puts("Real pre-EQ AirPlay payload and tap disabled routes PASS");
}
