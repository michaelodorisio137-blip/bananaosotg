/* SPDX-License-Identifier: MPL-2.0
 * Startup-only, exact cartridge SNES color restoration. No runtime shader
 * or frame sampling, no changes to the on-disk ROM or battery saves.
 * Palette authors, sources and coverage: SMA-SNES-COLORS.md. */
#ifndef MIKEOS_SMA_SNES_COLORS_H
#define MIKEOS_SMA_SNES_COLORS_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mgba/core/core.h>
#include <mgba/internal/gba/gba.h>
#include <mgba-util/vfs.h>
#include <mgba-util/sha1.h>
#include <mgba-util/md5.h>
#include "sma-snes-color-data.h"

struct azSmaColorProfile {
    const char *code, *sourceSha1, *targetMd5, *description;
    uint32_t sourceCRC,targetCRC,size;
    unsigned revision;
    const uint8_t *patch;
    size_t patchSize;
};
#define SMA_COLOR(code,sha1,md5,name,src,dst,size,rev,patch) \
  {code,sha1,md5,name,src,dst,size,rev,patch,sizeof patch}
static const struct azSmaColorProfile azSmaColors[]={
 SMA_COLOR("AMAE","f071d45d8f5cb05b48d7d2b804c6cb6a79ad96fb","e8ce5b31db9e9862f9dacfe87723a658","SMA1 Mister Man v1.2",0x1e4c6d6a,0x21f4b076,4194304,0,sma1_us_bps),
 SMA_COLOR("AA2E","5101ddf223d1d918928fe1f306b63a42ada14a5e","2fb77ed3dbb0a17745aab8c180e9fe82","SMA2 Asaki v0.91 USA",0x5206880a,0x18301d3b,4194304,0,sma2_us_bps),
 SMA_COLOR("AA2P","199a5a01bd3f56fba9a701062edbcf57e1528a0c","db39788465999f269354d0b605f511be","SMA2 Asaki v0.91 Europe",0xfcfef343,0xdf232c46,4194304,0,sma2_eu_bps),
 SMA_COLOR("A3AE","7352d2bd064d9ebaec579e264228aa21c7345b80","6cacd13da2006f351fe14a421c9757ef","SMA3 ShadowOne333 v2.0 USA",0x40a48276,0x954c2cfe,4194304,0,sma3_us_bps),
 SMA_COLOR("A3AP","bd52eb4b4ebe438e9b9ecaac792bd389725cde41","1ae72dd57f41903769cbeef614c9bb9b","SMA3 ShadowOne333/mangaman3000 v2.0 Europe",0x639e9d3b,0x7323e988,8388608,0,sma3_eu_bps),
 SMA_COLOR("AX4E","532f3307021637474b6dd37da059ca360f612337","c2b61c6b8311d5ae2f445bb3eba5b90b","SMA4 native GBP/SNES palette (Vague Rant)",0x88dab27f,0xf898e0c9,4194304,1,sma4_r1_bps),
};
#undef SMA_COLOR

static bool azSmaHexMatch(const uint8_t*bytes,size_t size,const char*hex){
    static const char table[]="0123456789abcdef";
    for(size_t i=0;i<size;i++)
        if(hex[i*2]!=table[bytes[i]>>4]||hex[i*2+1]!=table[bytes[i]&15])return false;
    return hex[size*2]=='\0';
}
/* Other published v1.2 appearance choices are already SNES-color
 * restorations. Never replace the user's preferred palette variant. */
static const struct { uint32_t crc; const char *md5; } azSma1OtherRestored[]={
 {0x37f01824,"eeabd329880932373bdd3a958e0bbfe5"},
 {0x4a094420,"2152cd61760a0e2472a437b5c2a29d79"},
 {0x5c0dec72,"73cf2958cdb8137b8ccae53092570df8"},
};
enum azSmaColorResult {SMA_COLOR_SKIPPED, SMA_COLOR_ALREADY, SMA_COLOR_APPLIED, SMA_COLOR_ERROR};
static enum azSmaColorResult azSmaColorResult;
static uint32_t azSmaColorOriginalCRC;

/* Call immediately after mCoreLoadFile; before scene cache pointers or reset.
 * A disabled mode does not even hash the file. Unknown/modded revisions
 * stay exactly as loaded. Prepatched files are never patched twice.
 */
static int azSmaRestore(struct mCore*c){
    azSmaColorResult=SMA_COLOR_SKIPPED;
    azSmaColorOriginalCRC=0;
    const char*opt=getenv("MIKEOS_SNES_COLORS");
    if(opt&&(!strcmp(opt,"0")||!strcmp(opt,"off")))return 1;
    if(!c||!c->board)return 1;
    struct GBA*g=c->board;
    const uint8_t*r=(const uint8_t*)g->memory.rom;
    if(!r||g->memory.romSize<0xc0)return 1;
    uint32_t crc=g->romCrc32;
    if(g->memory.romSize==4194304&&!memcmp(r+0xac,"AMAE",4)&&r[0xbc]==0)
        for(size_t i=0;i<sizeof azSma1OtherRestored/sizeof azSma1OtherRestored[0];i++){
            if(crc!=azSma1OtherRestored[i].crc)continue;
            uint8_t md5[16];md5Buffer(r,4194304,md5);
            if(azSmaHexMatch(md5,sizeof md5,azSma1OtherRestored[i].md5)){
                azSmaColorResult=SMA_COLOR_ALREADY;
                fprintf(stderr,"SNES colors: SMA1 alternate color restoration already present; source unchanged\n");
                return 1;
            }
        }
    for(size_t i=0;i<sizeof(azSmaColors)/sizeof(azSmaColors[0]);i++){
        const struct azSmaColorProfile*p=&azSmaColors[i];
        if(g->memory.romSize!=p->size||memcmp(r+0xac,p->code,4)||r[0xbc]!=p->revision)continue;
        if(crc==p->targetCRC){
            uint8_t md5[16];md5Buffer(r,p->size,md5);
            if(!azSmaHexMatch(md5,sizeof md5,p->targetMd5))continue;
            fprintf(stderr,"SNES colors: %s already present; source unchanged\n",p->description);
            azSmaColorResult=SMA_COLOR_ALREADY;
            return 1;
        }
        if(crc!=p->sourceCRC)continue;
        uint8_t sha1[20];sha1Buffer(r,p->size,sha1);
        if(!azSmaHexMatch(sha1,sizeof sha1,p->sourceSha1))continue;
        /* Cartridge header and size cannot change; BPS checks both CRCs. */
        uint8_t header[0xc0];memcpy(header,r,sizeof header);
        struct VFile*vf=VFileFromConstMemory(p->patch,p->patchSize);
        if(!vf){azSmaColorResult=SMA_COLOR_ERROR;return 0;}
        bool ok=c->loadPatch(c,vf);vf->close(vf);
        r=(const uint8_t*)g->memory.rom;
        uint8_t md5[16];
        if(ok&&r&&g->memory.romSize==p->size)md5Buffer(r,p->size,md5);
        if(!ok||!r||g->memory.romSize!=p->size||g->romCrc32!=p->targetCRC||
           memcmp(r,header,sizeof header)||!azSmaHexMatch(md5,sizeof md5,p->targetMd5)){
            fprintf(stderr,"SNES color startup patch verification failed: %s\n",p->description);
            azSmaColorResult=SMA_COLOR_ERROR;return 0;
        }
        azSmaColorOriginalCRC=crc;
        azSmaColorResult=SMA_COLOR_APPLIED;
        fprintf(stderr,"SNES colors: %s applied before reset; original file retained\n",p->description);
        return 1;
    }
    if(!memcmp(r+0xac,"AMA",3)||!memcmp(r+0xac,"AA2",3)||
       !memcmp(r+0xac,"A3A",3)||!memcmp(r+0xac,"AX4",3))
        fprintf(stderr,"SNES colors: unverified SMA revision %08X kept as supplied\n",crc);
    return 1;
}
#endif
