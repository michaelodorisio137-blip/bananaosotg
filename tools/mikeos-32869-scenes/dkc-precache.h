#ifndef MIKEOS_DKC_PRECACHE_H
#define MIKEOS_DKC_PRECACHE_H
/* Private room membership metadata. Hashes are necessary-condition
 * witnesses only, never positive scene proof. No graphics/audio/ROM bytes. */
#include <stdio.h>
#define DKPC_BYTES 1024
#define DKPC_BITS (DKPC_BYTES*8)
#define DKPC_ROOM_BYTES (DKPC_BYTES+1)
static uint8_t dkpcRoom[256][DKPC_ROOM_BYTES];
static bool dkpcFromFile;
typedef struct{const char *rom,*cache;} DKPCPin;
static const DKPCPin dkpcPins[]={
 {"02d0756f7e95308aec4f44598433e93a9a66bf5eabbf0cec7fd8d5f31a06a2f5","69ae723504e8c2e3670477e3a9a3dfb3139b5ea91fa858254082322e8017ee6f"},
 {"15baff9967ca06b048dfa0bd4e33bb9315115b913b1820e88a18f36e4aeeda61","cedb0474c4d42f70b640c20132f70a8381eb1e3165ac0c55cb5bd73c7a87be37"},
 {"3d624dba4b99aca263e70ddb041e448c9d41ea43b52ffed320198e1e12d8980e","0058b22a96647cf4cd8a89e80a8194ad0e97b17d609cadf13f68268a897b55a2"},
 {"eef5120a58feaf194d3b47c67ba30e249217953e898cdcf5c3297f1c531ba24f","687a5d40034a732bfdf074c3700a9a5b5e753c02c895599bdbf5aae910c1db4b"}
};
static uint32_t dkpcRor(uint32_t x,unsigned n){return (x>>n)|(x<<(32-n));}
static void dkpcSha256(const uint8_t*data,size_t n,uint8_t digest[32]){
 static const uint32_t k[64]={
 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
 0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
 0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
 0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
 0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
 0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
 0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
 0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
 uint32_t h[]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
 size_t blocks=(n+9+63)/64;uint64_t bits=(uint64_t)n*8;
 for(size_t b=0;b<blocks;b++){uint32_t w[64]={0};
  for(unsigned i=0;i<64;i++){size_t p=b*64+i;uint8_t x=p<n?data[p]:p==n?0x80:0;
   if(p>=blocks*64-8)x=(uint8_t)(bits>>(8*(blocks*64-1-p)));w[i/4]|=(uint32_t)x<<(24-8*(i%4));}
  for(unsigned i=16;i<64;i++){uint32_t a=w[i-15],z=w[i-2];w[i]=w[i-16]+(dkpcRor(a,7)^dkpcRor(a,18)^(a>>3))+w[i-7]+(dkpcRor(z,17)^dkpcRor(z,19)^(z>>10));}
  uint32_t a=h[0],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],z=h[7],bb=h[1];
  for(unsigned i=0;i<64;i++){uint32_t t=z+(dkpcRor(e,6)^dkpcRor(e,11)^dkpcRor(e,25))+((e&f)^(~e&g))+k[i]+w[i];
   uint32_t u=(dkpcRor(a,2)^dkpcRor(a,13)^dkpcRor(a,22))+((a&bb)^(a&c)^(bb&c));z=g;g=f;f=e;e=d+t;d=c;c=bb;bb=a;a=t+u;}
  h[0]+=a;h[1]+=bb;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=z;}
 for(unsigned i=0;i<32;i++)digest[i]=(uint8_t)(h[i/4]>>(24-8*(i%4)));
}

static void dkpcHex(char h[65],const uint8_t*p,size_t n){
 uint8_t d[32];dkpcSha256(p,n,d);for(unsigned i=0;i<32;i++)snprintf(h+i*2,3,"%02x",d[i]);
}
static uint32_t dkpcHash(const uint8_t*a){uint32_t h=2166136261u;for(unsigned j=0;j<32;j++)h=(h^a[j])*16777619u;return h;}
static unsigned dkpcBit(uint32_t h,unsigned j){h^=h>>16;h*=0x7feb352du;h^=h>>15;return (h+j*((h>>13)|1u))&(DKPC_BITS-1);}
static void dkpcAdd(uint8_t*b,uint32_t h){for(unsigned j=0;j<3;j++){unsigned i=dkpcBit(h,j);b[1+i/8]|=1u<<(i&7);}}
static bool dkpcMay(const uint8_t*b,uint32_t h){if(!b[0])return true;for(unsigned j=0;j<3;j++){unsigned i=dkpcBit(h,j);if(!(b[1+i/8]&(1u<<(i&7))))return false;}return true;}
static void dkpcReset(void){memset(dkpcRoom,0,sizeof dkpcRoom);dkpcFromFile=false;}
static void dkpcBuild(void){
 dkpcReset();
 for(unsigned i=0;i<dkNRoom;i++){
  if(!dkr[i].map)continue;const DKDecodedRoom*d=&dkr[i];const DKDecodedArc*a=&dka[dkRooms[i].arc];bool valid=true;
  /* Compute each distinct character hash once, then walk exact room cells. */
  unsigned nt=a->pn/32;uint32_t*hash=malloc((size_t)nt*sizeof *hash);if(!hash)continue;
  for(unsigned j=0;j<nt;j++)hash[j]=dkpcHash(a->pixels+32*j);
  for(int y=0;y<(int)d->h*24&&valid;y+=8)for(int x=0;x<(int)d->w*24;x+=8){
   unsigned tile,attr;if(!dkMeta(i,x,y,&tile,&attr)||tile>=nt){valid=false;break;}dkpcAdd(dkpcRoom[i],hash[tile]);
  }
  free(hash);dkpcRoom[i][0]=valid;
 }
}
static bool dkpcLoad(void){
 if(!dkOwner||!dkNRoom)return false;
 const char*dir=getenv("T2MGBA_SCENE_CACHE_DIR");if(!dir||!*dir)dir="/data/banana/scene-precache/gba";
 const uint8_t*r=(const uint8_t*)dkOwner->memory.rom;size_t z=dkOwner->memory.romSize;
 char hex[65],file[4096],hash[65];dkpcHex(hex,r,z);
 const DKPCPin*pin=NULL;for(unsigned i=0;i<sizeof dkpcPins/sizeof *dkpcPins;i++)if(!strcmp(hex,dkpcPins[i].rom)){pin=&dkpcPins[i];break;}
 if(!pin)return false;
 int n=snprintf(file,sizeof file,"%s/%s.dkpc",dir,hex);if(n<0||(size_t)n>=sizeof file)return false;
 FILE*f=fopen(file,"rb");if(!f)return false;size_t size=44+(size_t)dkNRoom*DKPC_ROOM_BYTES;uint8_t*b=malloc(size);
 if(!b){fclose(f);return false;}bool ok=fread(b,1,size,f)==size&&fgetc(f)==EOF&&!ferror(f);fclose(f);
 if(ok){dkpcHex(hash,b,size);ok=!strcmp(hash,pin->cache)&&!memcmp(b,"DKPC0001",8)&&dk16(b+40)==dkNRoom&&b[42]==dkTitle&&b[43]==0;}
 if(ok)for(unsigned i=0;i<dkNRoom;i++){
   const uint8_t*q=b+44+i*DKPC_ROOM_BYTES;
   if(q[0]>1||(q[0]&&!dkr[i].map)){ok=false;break;}
 }
 if(ok)memcpy(dkpcRoom,b+44,(size_t)dkNRoom*DKPC_ROOM_BYTES);
 free(b);return ok;
}
static void dkpcInit(void){dkpcReset();if(!dkOwner)return;dkpcFromFile=dkpcLoad();if(!dkpcFromFile)dkpcBuild();}
static bool dkpcAnchors(DKProof p,int sx,int sy,uint32_t h[3]){
 const uint8_t*v=(const uint8_t*)dkOwner->video.vram;
 const int x[]={0,47,141},y[]={0,39,78};
 for(unsigned j=0;j<3;j++){
  unsigned word=dkVRWord(p,sx+x[j],sy+y[j]),o=((p.bc>>2)&3)*0x4000+(word&1023)*32;
  if(!dkBound(0x10000,o,32))return false;h[j]=dkpcHash(v+o);
 }
 return true;
}
static bool dkpcRoomMay(unsigned room,const uint32_t h[3]){for(unsigned j=0;j<3;j++)if(!dkpcMay(dkpcRoom[room],h[j]))return false;return true;}
#endif
