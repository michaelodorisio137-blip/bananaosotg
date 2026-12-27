#ifndef GAMEMAN_LAYER_PROFILE_H
#define GAMEMAN_LAYER_PROFILE_H
#include "layers.h"
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <errno.h>
/* SHA-256, FIPS 180-4. Profiles key on exact ROM contents, not its filename. */
struct layer_sha { uint32_t h[8]; uint8_t block[64]; unsigned used; uint64_t len; };
static const uint32_t sha_k[64]={0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static inline uint32_t sha_rotr(uint32_t x,unsigned n){return (x>>n)|(x<<(32-n));}
static void sha_block(struct layer_sha*s){
    uint32_t w[64],a,b,c,d,e,f,g,h;
    for(unsigned i=0;i<16;i++)w[i]=(uint32_t)s->block[4*i]<<24|(uint32_t)s->block[4*i+1]<<16|(uint32_t)s->block[4*i+2]<<8|s->block[4*i+3];
    for(unsigned i=16;i<64;i++){uint32_t x=w[i-15],y=w[i-2];w[i]=w[i-16]+(sha_rotr(x,7)^sha_rotr(x,18)^(x>>3))+w[i-7]+(sha_rotr(y,17)^sha_rotr(y,19)^(y>>10));}
    a=s->h[0];b=s->h[1];c=s->h[2];d=s->h[3];e=s->h[4];f=s->h[5];g=s->h[6];h=s->h[7];
    for(unsigned i=0;i<64;i++){uint32_t t=h+(sha_rotr(e,6)^sha_rotr(e,11)^sha_rotr(e,25))+((e&f)^(~e&g))+sha_k[i]+w[i],u=(sha_rotr(a,2)^sha_rotr(a,13)^sha_rotr(a,22))+((a&b)^(a&c)^(b&c));h=g;g=f;f=e;e=d+t;d=c;c=b;b=a;a=t+u;}
    s->h[0]+=a;s->h[1]+=b;s->h[2]+=c;s->h[3]+=d;s->h[4]+=e;s->h[5]+=f;s->h[6]+=g;s->h[7]+=h;
}
static void sha_update(struct layer_sha*s,const uint8_t*p,size_t n){s->len+=n;while(n){size_t z=64-s->used;if(z>n)z=n;memcpy(s->block+s->used,p,z);s->used+=z;p+=z;n-=z;if(s->used==64){sha_block(s);s->used=0;}}}
static void sha_finish(struct layer_sha*s,char hex[65]){
    uint64_t bits=s->len*8;uint8_t pad[64]={0x80},last[8];unsigned n=s->used<56?56-s->used:120-s->used;
    sha_update(s,pad,n);for(unsigned i=0;i<8;i++)last[i]=(uint8_t)(bits>>(56-8*i));sha_update(s,last,8);
    for(unsigned i=0;i<8;i++)snprintf(hex+8*i,9,"%08x",s->h[i]);
}
static bool profile_key(FILE*f,char key[128]){
    uint8_t header[0x150],buf[32768];char title[17],hex[65]; 
    if(fseek(f,0,SEEK_SET)||fread(header,1,sizeof header,f)!=sizeof header||fseek(f,0,SEEK_SET))return false;
    unsigned max=(header[0x143]&0x80)?15:16,n=0;
    for(unsigned i=0;i<max;i++){uint8_t c=header[0x134+i];if(!c)break;title[n++]=((c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z'))?c:'_';}
    title[n]=0;
    struct layer_sha s={{0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19},{0},0,0};
    size_t z;while((z=fread(buf,1,sizeof buf,f))!=0)sha_update(&s,buf,z);
    if(ferror(f))return false;sha_finish(&s,hex);
    snprintf(key,128,"%s-%02X-%s.layers",n?title:"GB",header[0x14c],hex);return true;
}
static bool profile_path(const char*save,const char*key,char out[4096]){
    /* Keep metadata with saves but keyed independently of their filename. */
    char dir[4096];const char*slash=strrchr(save,'/');
    size_t parent=slash?(size_t)(slash-save):0;
    if(parent>=sizeof dir-32)return false;
    const char*testing=getenv("MIKEOS_VIEWPORT_TEST");
    const char*subdir=testing&&!strcmp(testing,"1")?".michaelgb-viewport-test":".michaelgb-layers";
    int n=slash?snprintf(dir,sizeof dir,"%.*s/%s",(int)parent,save,subdir):snprintf(dir,sizeof dir,"./%s",subdir);
    if(n<0||(size_t)n>=sizeof dir)return false;
    if(mkdir(dir,0700)&&errno!=EEXIST)return false;
    struct stat st;if(lstat(dir,&st)||!S_ISDIR(st.st_mode))return false;
    n=snprintf(out,4096,"%s/%s",dir,key);return n>=0&&n<4096;
}
static bool profile_load(const char*path,struct gb_layers*l){
    int fd=open(path,O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);if(fd<0)return false;
    struct stat st;if(fstat(fd,&st)||!S_ISREG(st.st_mode)||st.st_size>63){close(fd);return false;}
    char buf[64]={0};ssize_t n=read(fd,buf,sizeof buf-1);close(fd);
    return n>0&&layers_parse(l,buf);
}
static bool profile_save(const char*path,struct gb_layers l){
    char tmp[4096],buf[64];int n=snprintf(tmp,sizeof tmp,"%s.XXXXXX",path);
    if(n<0||(size_t)n>=sizeof tmp)return false;
    int fd=mkstemp(tmp);if(fd<0)return false;
    n=snprintf(buf,sizeof buf,"MichaelGB-layers-v2 %u %u %u %u\n",l.state[0],l.state[1],l.state[2],l.layout);
    bool ok=write(fd,buf,n)==n&&fsync(fd)==0; if(close(fd))ok=false;
    if(ok&&rename(tmp,path)==0)return true;unlink(tmp);return false;
}
#endif
