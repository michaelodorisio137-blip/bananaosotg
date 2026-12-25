/* MikeOS scoped, read-only software renderer probe. No raw code or memory leaves.
 * This header is included once in t2mgba.c, after core/stdio declarations. */
#ifndef MFB3D_GBA_PROBE_H
#define MFB3D_GBA_PROBE_H
#include <mgba/internal/gba/gba.h>
#include <mgba/internal/arm/arm.h>
#include <sys/stat.h>
#include <unistd.h>
#include <time.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stdio.h>

#define MP_MAX 24
#define MP_SITES 64
#define MP_A 0x03000000u
#define MP_B 0x03008000u
#define MP_V 0x06000000u
#define MP_VE 0x06018000u

extern void (*azRendererLzHook)(struct GBA*,uint32_t,uint32_t,unsigned);
extern void (*azRendererBranchHook)(struct ARMCore*,uint32_t);
extern void (*azRendererDmaHook)(struct GBA*,unsigned,unsigned,unsigned);
extern void (*azPolygonStoreHook)(struct ARMCore*,uint32_t,unsigned);

static struct {
    uint32_t src,dst,len,pc,write_calls,write_bytes,last_hash_frame;
    uint8_t digest[32],shape[32];
    uint16_t cfg[6];
    unsigned provenance;
    bool active;
} mp_overlay[MP_MAX];
static struct {
    uint32_t pc,min,max,calls,bytes;
} mp_site[MP_SITES];
static struct {
    unsigned frame,overlay_count,site_count,dropped,branch_budget,store_budget;
    unsigned dma_calls,dma_words,mode,pa,pb,pc,pd,lz_budget;
    uint32_t crc;
    bool enabled,sample,fixture;
    char output[160];
} mp;
static struct mCore* mp_core;
static uint32_t mp_rr(uint32_t v,unsigned n){return (v>>n)|(v<<(32-n));}
static void mp_sha(const uint8_t *p,unsigned n,uint8_t out[32]){
    const uint32_t k[64]={
      0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
      0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
      0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
      0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
      0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
      0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
      0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
      0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
    uint32_t h[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
    uint8_t b[64]; unsigned total=((n+9+63)/64)*64;
    for(unsigned off=0;off<total;off+=64){
        for(unsigned i=0;i<64;i++){
            unsigned j=off+i;
            b[i]=j<n?p[j]:j==n?0x80:j>=total-4?(uint8_t)((n*8u)>>(8*(total-1-j))):0;
        }
        uint32_t w[64];for(unsigned i=0;i<16;i++)w[i]=((uint32_t)b[i*4]<<24)|((uint32_t)b[i*4+1]<<16)|((uint32_t)b[i*4+2]<<8)|b[i*4+3];
        for(unsigned i=16;i<64;i++){uint32_t a=w[i-15],z=w[i-2];w[i]=w[i-16]+(mp_rr(a,7)^mp_rr(a,18)^(a>>3))+w[i-7]+(mp_rr(z,17)^mp_rr(z,19)^(z>>10));}
        uint32_t a=h[0],c=h[2],d=h[3],e=h[4],f=h[5],g=h[6],j=h[7],bb=h[1];
        for(unsigned i=0;i<64;i++){uint32_t t=j+(mp_rr(e,6)^mp_rr(e,11)^mp_rr(e,25))+((e&f)^(~e&g))+k[i]+w[i];uint32_t u=(mp_rr(a,2)^mp_rr(a,13)^mp_rr(a,22))+((a&bb)^(a&c)^(bb&c));j=g;g=f;f=e;e=d+t;d=c;c=bb;bb=a;a=t+u;}
        h[0]+=a;h[1]+=bb;h[2]+=c;h[3]+=d;h[4]+=e;h[5]+=f;h[6]+=g;h[7]+=j;
    }
    for(unsigned i=0;i<32;i++)out[i]=(uint8_t)(h[i/4]>>(24-8*(i%4)));
}
static unsigned mp_word(const uint8_t* p){return (unsigned)p[0]|((unsigned)p[1]<<8)|((unsigned)p[2]<<16)|((unsigned)p[3]<<24);}
/* Normalized ARM CFG: no instruction bytes are retained after fingerprinting.
   Counts are conservative direct reachable instructions from observed PC,
   stop unknown indirect control flow, and bound to 1024. */
static uint32_t mp_imm(uint32_t w){
    unsigned v=w&255,r=(w>>8&15)*2;
    return r?((v>>r)|(v<<(32-r))):v;
}
static bool mp_dimension(uint32_t x){return x==80||x==120||x==144||x==160||x==240||x==256||x==320;}
static void mp_shape(unsigned index,const uint8_t *data,unsigned len,unsigned entry){
    uint8_t seen[0x8000/4]={0};
    uint16_t todo[1024];unsigned top=0;
    uint32_t tokens[1024];unsigned count=0;
    uint16_t *cfg=mp_overlay[index].cfg;
    memset(cfg,0,6*sizeof(uint16_t));todo[top++]=(uint16_t)entry;
    while(top&&count<1024){
        unsigned off=todo[--top];
        if(off>len||len-off<4||off%4||seen[off/4])continue;
        seen[off/4]=1;
        uint32_t w=mp_word(data+off),norm=w;
        unsigned cond=w>>28,op=(w>>21)&15;
        if(cond==15)continue;
        bool next=true;
        if((w&0x0e000000u)==0x0a000000u){
            cfg[1]++;norm=w&0xff000000u;
            int32_t imm=(int32_t)(w<<8)>>8;
            int64_t target=(int64_t)off+8+(int64_t)imm*4;
            if(target>=0&&target<len&&top<1024)todo[top++]=(uint16_t)target;
            next=cond!=14||(w&0x01000000u);
        }else if((w&0x0ffffff0u)==0x012fff10u||(w&0x0ffffff0u)==0x01a0f000u||
                 ((w&0x0e100000u)==0x08100000u&&(w&0x8000u))){
            next=cond!=14;
        }else if((w&0x0e000090u)==0x00000090u&&!(w&0x60u)){
            cfg[4]++;
        }else if((w&0x0c000000u)==0x04000000u||(w&0x0e000000u)==0x08000000u||
                 ((w&0x0e000090u)==0x00000090u&&(w&0x60u))){
            if(w&0x00100000u)cfg[2]++;else cfg[3]++;
            if((w&0x0c000000u)==0x04000000u&&((w>>16)&15)==15&&!(w&0x02000000u))norm=w&0xfffff000u;
            if((w&0x00100000u)&&((w>>12)&15)==15)next=cond!=14;
        }else if((w&0x0e000000u)==0x02000000u){
            uint32_t imm=mp_imm(w);
            norm=(w&0xfffff000u)|(mp_dimension(imm)?imm:0);
            if(op>=8&&op<=11&&mp_dimension(imm))cfg[5]++;
        }
        if((w&0x0c000000u)==0&&op!=8&&op!=9&&op!=10&&op!=11&&((w>>12)&15)==15)next=cond!=14;
        tokens[count++]=norm;
        if(next&&off+4<len&&top<1024)todo[top++]=(uint16_t)(off+4);
    }
    cfg[0]=(uint16_t)count;
    if(count)mp_sha((const uint8_t*)tokens,count*sizeof(uint32_t),mp_overlay[index].shape);else memset(mp_overlay[index].shape,0,32);
    memset(tokens,0,sizeof tokens);
}
static void mp_branch(struct ARMCore* cpu,uint32_t pc){
    if(cpu->executionMode!=MODE_ARM||pc<MP_A||pc>=MP_B||pc%4)return;
    if(!mp.branch_budget){azRendererBranchHook=NULL;return;}
    mp.branch_budget--;
    for(unsigned i=0;i<mp.overlay_count;i++){
        uint32_t d=mp_overlay[i].dst,n=mp_overlay[i].len;
        if(mp_overlay[i].active&&pc>=d&&pc<d+n&&!mp_overlay[i].pc){
            uint8_t hash[32];
            struct GBA* g=(struct GBA*)cpu->master;
            mp_sha((uint8_t*)g->memory.iwram+d-MP_A,n,hash);
            if(!memcmp(hash,mp_overlay[i].digest,32)){
                mp_overlay[i].pc=pc;
                mp_shape(i,(const uint8_t*)g->memory.iwram+d-MP_A,n,pc-d);
            }
        }
    }
    bool pending=false;
    for(unsigned i=0;i<mp.overlay_count;i++)if(mp_overlay[i].active&&!mp_overlay[i].pc)pending=true;
    if(!pending)azRendererBranchHook=NULL;
}
static void mp_lz(struct GBA* g,uint32_t src,uint32_t dst,unsigned len){
    if(src<0x08000000u||src>=0x0e000000u||dst<MP_A||dst>=MP_B||dst%4||len<32||len>MP_B-dst)return;
    uint32_t off=src&0x01ffffffu;
    if(off>g->memory.romSize||g->memory.romSize-off<4)return;
    const uint8_t* rom=(const uint8_t*)g->memory.rom;
    if((mp_word(rom+off)&255)!=0x10||mp_word(rom+off)>>8!=len)return;
    if(!mp.lz_budget||mp.overlay_count>=MP_MAX){mp.dropped++;return;}
    mp.lz_budget--;
    for(unsigned i=0;i<mp.overlay_count;i++)if(dst<mp_overlay[i].dst+mp_overlay[i].len&&mp_overlay[i].dst<dst+len)mp_overlay[i].active=false;
    /* One full digest per bounded overlay event, never per video frame. */
    uint8_t h[32];mp_sha((uint8_t*)g->memory.iwram+dst-MP_A,len,h);
    for(unsigned i=0;i<mp.overlay_count;i++)if(mp_overlay[i].src==src&&mp_overlay[i].dst==dst&&mp_overlay[i].len==len&&!memcmp(h,mp_overlay[i].digest,32)){
        mp_overlay[i].provenance=1;mp_overlay[i].active=true;if(!mp_overlay[i].pc){mp.branch_budget=8192;azRendererBranchHook=mp_branch;}return;
    }
    unsigned i=mp.overlay_count++;
    mp_overlay[i].provenance=1;mp_overlay[i].active=true;mp_overlay[i].src=src;mp_overlay[i].dst=dst;mp_overlay[i].len=len;memcpy(mp_overlay[i].digest,h,32);
    mp.branch_budget=8192;azRendererBranchHook=mp_branch;
}
/* Bounded non-invasive recovery of an already-loaded software renderer.
   A compressed source is attributed only when the *entire* decompressed
   stream matches a canonical IWRAM range containing an observed store PC.
   The source is a content-identical ROM candidate, not historical proof
   of which LZ call loaded it. No bytes are exported. */
static uint8_t mp_recovery_tmp[0x8000];
static uint32_t mp_recovery_pc,mp_recovery_pos,mp_recovery_seen[256];
static unsigned mp_recovery_n,mp_recovery_known,mp_recovery_matches,mp_recovery_write_size,mp_recovery_write_calls,mp_recovery_attempts;
static uint32_t mp_recovery_src,mp_recovery_dst,mp_recovery_len;
static bool mp_recovery_active;
static void mp_recovery_reset(void){
    mp_recovery_pc=mp_recovery_pos=0;mp_recovery_n=mp_recovery_known=mp_recovery_matches=0;
    mp_recovery_src=mp_recovery_dst=mp_recovery_len=mp_recovery_write_size=mp_recovery_write_calls=0;mp_recovery_active=false;
}
static unsigned mp_decode_lz(const uint8_t* rom,unsigned n,unsigned off){
    if(off>n||n-off<4||rom[off]!=0x10)return 0;
    unsigned size=mp_word(rom+off)>>8;
    if(size<32||size>sizeof mp_recovery_tmp)return 0;
    off+=4;unsigned i=0;
    while(i<size){
        if(off>=n)return 0;
        unsigned flags=rom[off++];
        for(unsigned bit=0x80;bit&&i<size;bit>>=1){
            if(flags&bit){
                if(off>n||n-off<2)return 0;
                unsigned a=rom[off++],b=rom[off++],length=(a>>4)+3,distance=((a&15)<<8|b)+1;
                if(distance>i||length>size-i)return 0;
                for(unsigned j=0;j<length;j++,i++)mp_recovery_tmp[i]=mp_recovery_tmp[i-distance];
            }else{
                if(off>=n)return 0;
                mp_recovery_tmp[i++]=rom[off++];
            }
        }
    }
    return size;
}
static void mp_recovery_candidate(struct GBA* g,uint32_t source){
    const uint8_t *rom=(const uint8_t*)g->memory.rom,*ram=(const uint8_t*)g->memory.iwram;
    unsigned n=g->memory.romSize,off=source&0x01ffffffu;
    if(source<0x08000000u||source>=0x0e000000u||off>n||n-off<4||rom[off]!=0x10)return;
    for(unsigned j=0;j<mp_recovery_n;j++)if(mp_recovery_seen[j]==off)return;
    if(mp_recovery_n==256)return;
    mp_recovery_seen[mp_recovery_n++]=off;
    unsigned length=mp_decode_lz(rom,n,off);
    if(!length||mp_recovery_pc<MP_A||mp_recovery_pc>MP_B-8)return;
    unsigned writer=mp_recovery_pc-MP_A;
    uint32_t anchor=mp_word(ram+writer),anchor2=mp_word(ram+writer+4);
    /* Match exactly two live words, then verify every byte before attribution. */
    for(unsigned p=0;p+8<=length;p+=4){
        if(p>writer||writer-p>0x8000-length)continue;
        if(mp_word(mp_recovery_tmp+p)!=anchor||mp_word(mp_recovery_tmp+p+4)!=anchor2)continue;
        unsigned d=writer-p;
        if(memcmp(ram+d,mp_recovery_tmp,length))continue;
        if(mp_recovery_matches&&mp_recovery_dst==MP_A+d&&mp_recovery_len==length&&mp_recovery_src==0x08000000u+off)continue;
        if(mp_recovery_matches<2)mp_recovery_matches++;
        mp_recovery_src=0x08000000u+off;mp_recovery_dst=MP_A+d;mp_recovery_len=length;
    }
}
static void mp_recovery_tick(struct GBA* g){
    if(!mp_recovery_active||!mp_recovery_pc)return;
    const uint8_t* rom=(const uint8_t*)g->memory.rom;unsigned n=g->memory.romSize;
    /* Published USA addresses are hints only, not a hardcoded revision gate. */
    static const uint32_t hints[]={0x08332e98,0x0807465c,0x080749e4};
    if(mp.crc==0x0a8031f0u&&mp_recovery_known<3){
        mp_recovery_candidate(g,hints[mp_recovery_known++]);
        if(mp_recovery_known<3)return;
        if(mp_recovery_matches==1)goto finish;
    }
    /* Scan only referenced stream addresses, 16KiB of ROM literals/frame,
       two fully decoded eligible streams/frame. 256 unique streams total;
       no repeating decoded candidates. */
    unsigned stop=mp_recovery_pos+16384;if(stop>n)stop=n;
    unsigned before=mp_recovery_n;
    while(mp_recovery_pos+4<=stop&&mp_recovery_n-before<2&&mp_recovery_n<256){
        unsigned word=mp_word(rom+mp_recovery_pos);mp_recovery_pos+=4;
        if(word<0x08000000u||word>=0x0e000000u)continue;
        unsigned off=word&0x01ffffffu;
        if(off<0xc0||off>n||n-off<4||rom[off]!=0x10)continue;
        unsigned len=mp_word(rom+off)>>8;if(len<32||len>0x8000)continue;
        mp_recovery_candidate(g,word);
        if(mp_recovery_matches>=2)break;
    }
    if(mp_recovery_pos+4<=n&&mp_recovery_n<256&&mp_recovery_matches<2&&mp_recovery_matches==0)return;
    /* For an exact complete live match, stop the scan. Subsequent capture
       can report another source only if a different writer appears. */
finish:
    if(mp_recovery_matches==1){
        unsigned length=mp_decode_lz(rom,n,mp_recovery_src&0x01ffffffu);
        unsigned d=mp_recovery_dst-MP_A;
        if(length==mp_recovery_len&&d<0x8000&&length<=0x8000-d&&
           !memcmp((const uint8_t*)g->memory.iwram+d,mp_recovery_tmp,length)){
            mp_lz(g,mp_recovery_src,mp_recovery_dst,length);
            for(unsigned j=0;j<mp.overlay_count;j++)if(mp_overlay[j].src==mp_recovery_src&&mp_overlay[j].dst==mp_recovery_dst&&mp_overlay[j].len==length){
                mp_overlay[j].pc=mp_recovery_pc;
                mp_overlay[j].provenance=2;
                mp_overlay[j].write_calls+=mp_recovery_write_calls;mp_overlay[j].write_bytes+=mp_recovery_write_size;
                mp_shape(j,(const uint8_t*)g->memory.iwram+d,length,mp_recovery_pc-mp_recovery_dst);
            }
        }
    }
    mp_recovery_active=false;
    memset(mp_recovery_tmp,0,sizeof mp_recovery_tmp);
}
static void mp_recovery_writer(uint32_t pc,unsigned size){
    if(mp_recovery_active&&pc==mp_recovery_pc){mp_recovery_write_calls++;mp_recovery_write_size+=size;return;}
    if(pc<MP_A||pc>MP_B-8||pc%4||mp_recovery_active||mp_recovery_attempts>=8)return;
    for(unsigned i=0;i<mp.overlay_count;i++)if(mp_overlay[i].active&&pc>=mp_overlay[i].dst&&pc<mp_overlay[i].dst+mp_overlay[i].len&&mp_overlay[i].pc){
        if(mp_overlay[i].last_hash_frame==mp.frame/120+1)return;
        struct GBA* g=(struct GBA*)mp_core->board;
        uint8_t digest[32];mp_sha((uint8_t*)g->memory.iwram+mp_overlay[i].dst-MP_A,mp_overlay[i].len,digest);
        mp_overlay[i].last_hash_frame=mp.frame/120+1;
        if(!memcmp(digest,mp_overlay[i].digest,32))return;
        mp_overlay[i].active=false;mp_recovery_pc=0;
    }
    if(mp_recovery_pc==pc)return;
    mp_recovery_reset();mp_recovery_attempts++;mp_recovery_pc=pc;mp_recovery_write_size=size;mp_recovery_write_calls=1;mp_recovery_active=true;
}

static void mp_store(struct ARMCore* cpu,uint32_t address,unsigned size){
    if(!mp.store_budget){azPolygonStoreHook=NULL;return;}mp.store_budget--;
    /* Only CPU-origin stores to canonical framebuffer VRAM; no contents. */
    if(cpu->memory.accessSource!=mACCESS_PROGRAM||address<MP_V||address>=MP_VE||size>MP_VE-address||!size)return;
    uint32_t pc=cpu->gprs[ARM_PC]-(cpu->executionMode==MODE_THUMB?2u:4u);
    if(!((pc>=MP_A&&pc<MP_B)||(pc>=0x08000000u&&pc<0x0e000000u)))return;
    if(cpu->executionMode==MODE_ARM)mp_recovery_writer(pc,size);
    unsigned i;
    for(i=0;i<mp.site_count&&mp_site[i].pc!=pc;i++);
    if(i==mp.site_count){
        if(i==MP_SITES){mp.dropped++;return;}mp.site_count++;
        mp_site[i].pc=pc;mp_site[i].min=address;mp_site[i].max=address;
    }
    if(address<mp_site[i].min)mp_site[i].min=address;
    if(address+size-1>mp_site[i].max)mp_site[i].max=address+size-1;
    mp_site[i].calls++;mp_site[i].bytes+=size;
    for(i=0;i<mp.overlay_count;i++)if(mp_overlay[i].active&&mp_overlay[i].pc&&pc>=mp_overlay[i].dst&&pc<mp_overlay[i].dst+mp_overlay[i].len){mp_overlay[i].write_calls++;mp_overlay[i].write_bytes+=size;}
}
static void mp_dma(struct GBA* g,unsigned dst,unsigned width,unsigned count){
    (void)g;
    if(dst>=MP_V&&dst<MP_VE&&width<=4&&count<=65536){mp.dma_calls++;mp.dma_words+=count;}
}
static void mp_emit(void){
    if(!mp.enabled||!mp.output[0])return;
    char tmp[192];snprintf(tmp,sizeof tmp,"%s.tmp.%ld",mp.output,(long)getpid());
    int fd=open(tmp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);if(fd<0)return;
    FILE *f=fdopen(fd,"w");if(!f){close(fd);unlink(tmp);return;}
    fprintf(f,"{\"version\":2,\"rom_crc32\":\"%08X\",\"epoch_seconds\":%lld,\"pid\":%ld,\"frame\":%u,\"dropped\":%u,\"display_mode\":%u,\"bg2pa\":%u,\"bg2pb\":%u,\"bg2pc\":%u,\"bg2pd\":%u,\"dma_calls\":%u,\"dma_words\":%u,\"overlays\":[",(unsigned)mp.crc,(long long)time(NULL),(long)getpid(),mp.frame,mp.dropped,mp.mode,mp.pa,mp.pb,mp.pc,mp.pd,mp.dma_calls,mp.dma_words);
    for(unsigned i=0;i<mp.overlay_count;i++){
        fprintf(f,"%s{\"source\":%u,\"destination\":%u,\"length\":%u,\"executed_pc\":%u,\"write_calls\":%u,\"write_bytes\":%u,\"sha256\":\"",i?",":"",mp_overlay[i].src,mp_overlay[i].dst,mp_overlay[i].len,mp_overlay[i].pc,mp_overlay[i].write_calls,mp_overlay[i].write_bytes);
        for(unsigned j=0;j<32;j++)fprintf(f,"%02x",mp_overlay[i].digest[j]);
        fprintf(f,"\",\"provenance\":%u,\"shape_sha256\":\"",mp_overlay[i].provenance);
        for(unsigned j=0;j<32;j++)fprintf(f,"%02x",mp_overlay[i].shape[j]);
        fprintf(f,"\",\"cfg_instructions\":%u,\"cfg_branches\":%u,\"cfg_loads\":%u,\"cfg_stores\":%u,\"cfg_multiplies\":%u,\"cfg_dim_compares\":%u}",mp_overlay[i].cfg[0],mp_overlay[i].cfg[1],mp_overlay[i].cfg[2],mp_overlay[i].cfg[3],mp_overlay[i].cfg[4],mp_overlay[i].cfg[5]);
    }
    fputs("],\"stores\":[",f);
    for(unsigned i=0;i<mp.site_count;i++)fprintf(f,"%s{\"pc\":%u,\"min\":%u,\"max\":%u,\"calls\":%u,\"bytes\":%u}",i?",":"",mp_site[i].pc,mp_site[i].min,mp_site[i].max,mp_site[i].calls,mp_site[i].bytes);
    fputs("]}\n",f);
    bool ok=!ferror(f);if(fclose(f)||!ok){unlink(tmp);return;}if(rename(tmp,mp.output))unlink(tmp);
}
static void mp_stop(void){
    if(!mp.enabled)return;
    azRendererLzHook=NULL;azRendererBranchHook=NULL;azRendererDmaHook=NULL;azPolygonStoreHook=NULL;
    if(!mp.fixture)unlink(mp.output);
    mp.enabled=false;mp_core=NULL;mp_recovery_reset();memset(mp_recovery_tmp,0,sizeof mp_recovery_tmp);
}
static bool mp_marker(void){
    struct stat st;
    time_t now=time(NULL);
    return !lstat("/run/banana/gba-render-probe.enable",&st)&&S_ISREG(st.st_mode)&&st.st_uid==0&&(st.st_mode&0777)==0600&&st.st_size==0&&st.st_mtime<=now&&now-st.st_mtime<=5;
}
static void mp_start(struct mCore* c,const char* fixture_output){
    if(mp.enabled)mp_stop();
    if(!fixture_output&&!mp_marker())return;
    if(azPolygonStoreHook)return; /* never collide with earlier full tracer */
    if(c->platform(c)!=mPLATFORM_GBA)return;
    memset(&mp,0,sizeof mp);memset(mp_overlay,0,sizeof mp_overlay);memset(mp_site,0,sizeof mp_site);
    mp_recovery_reset();mp_recovery_attempts=0;mp.enabled=true;mp.lz_budget=MP_MAX;mp.fixture=fixture_output!=NULL;mp_core=c;
    snprintf(mp.output,sizeof mp.output,"%s",fixture_output?fixture_output:"/run/banana/gba-render-probe.json");
    c->checksum(c,&mp.crc,mCHECKSUM_CRC32);
    azRendererLzHook=mp_lz;mp.store_budget=32768;azPolygonStoreHook=mp_store;azRendererDmaHook=mp_dma;mp.sample=true;
}
static void mp_tick(struct mCore* c){
    static unsigned poll;
    if(!mp.enabled){if(++poll%60==0)mp_start(c,NULL);return;}
    ++mp.frame;
    if(!mp.fixture&&mp.frame%60==0&&!mp_marker()){mp_stop();return;}
    struct GBA* g=(struct GBA*)mp_core->board;
    mp_recovery_tick(g);
    if(mp.frame%120==0||mp.frame==1||mp.fixture){
        mp.mode=g->memory.io[0]&7;mp.pa=g->memory.io[0x20/2];mp.pb=g->memory.io[0x22/2];mp.pc=g->memory.io[0x24/2];mp.pd=g->memory.io[0x26/2];
        mp_emit();
    }
    if(mp.frame%120==0){mp.lz_budget=MP_MAX;mp.store_budget=32768;azPolygonStoreHook=mp_store;azRendererDmaHook=mp_dma;mp.sample=true;}
    if(mp.frame%120==2){azPolygonStoreHook=NULL;azRendererDmaHook=NULL;mp.sample=false;}
}
#endif
