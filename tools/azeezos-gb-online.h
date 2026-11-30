/* A single curl process per cartridge keeps DNS and TLS off the emulation thread.
 * Only the fixed reference URLs below leave the device. The ROM stays local. */
#include <errno.h>
#include <signal.h>
#include <spawn.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 512
#define STB_IMAGE_IMPLEMENTATION
#include "azeezos-stb-image.h"

struct AzCrop { unsigned x, y, w, h; };
struct AzReference {
    const char* url;
    unsigned width, height;
    struct AzCrop layer[3]; /* background, OBJ0, OBJ1 */
};
#define AZ_NES "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Nintendo_Entertainment_System/29607117d7dd3a0d42273dc5599ad5982cf5eb91/Named_Snaps/"
#define AZ_GBC "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Game_Boy_Color/0931985ba8a3a9f38fb87f006611a13dc094260f/Named_Snaps/"
#define AZ_GBA "https://raw.githubusercontent.com/libretro-thumbnails/Nintendo_-_Game_Boy_Advance/23b8665408e767fd3220bfb83fd5ad8dfe1a9aa1/Named_Snaps/"
static const struct AzReference azScreens[] = {
    { AZ_NES "Super%20Mario%20Bros.%20(World).png", 256, 240,
      {{0,30,118,162},{120,138,18,17},{25,189,38,19}} },
    { AZ_GBC "Legend%20of%20Zelda,%20The%20-%20Link%27s%20Awakening%20DX%20(USA,%20Europe)%20(SGB%20Enhanced)%20(GB%20Compatible).png", 160,144,
      {{0,0,160,127},{30,48,18,26},{92,0,20,21}} },
    { AZ_GBC "Pokemon%20-%20Crystal%20Version%20(USA).png", 160,144,
      {{0,0,160,99},{15,51,52,48},{105,16,48,41}} },
    { AZ_NES "Kirby%27s%20Adventure%20(USA).png", 256,240,
      {{0,0,256,177},{115,112,26,26},{155,107,32,31}} },
    { AZ_GBA "Metroid%20-%20Zero%20Mission%20(USA).png", 240,160,
      {{15,30,225,130},{110,57,24,41},{42,135,25,25}} },
    { AZ_GBC "Tetris%20DX%20(World)%20(SGB%20Enhanced)%20(GB%20Compatible).png", 160,144,
      {{0,0,103,144},{15,80,58,57},{70,80,30,56}} }
};

static const struct AzReference* azScreenshot(uint32_t crc) {
    for (size_t i=0; i<sizeof(azGbPaletteDatabase)/sizeof(azGbPaletteDatabase[0]); ++i) {
        if (azGbPaletteDatabase[i].crc != crc) continue;
        const uint32_t* p = azGbPaletteDatabase[i].colors;
        if (p == azMario) return &azScreens[0];
        if (p == azZelda) return &azScreens[1];
        if (p == azPokemon) return &azScreens[2];
    }
    switch (crc) {
    case 0x21035F95: case 0x04342C83: case 0x40F25740: return &azScreens[3]; /* Kirby */
    case 0xDEE05370: return &azScreens[4]; /* Metroid II */
    case 0x63F9407D: case 0x46DF91AD: return &azScreens[5]; /* Tetris */
    default: return NULL;
    }
}

/* Pick a frequent actual pixel color from each quarter of the brightness
 * range. Empty quarters interpolate between the nearest observed shades. */
static bool azExtractRamp(const uint8_t* pixels, unsigned width, struct AzCrop box, uint8_t* out) {
    unsigned counts[4096] = {0};
    uint32_t sample[4096] = {0};
    unsigned lo=255, hi=0;
    for (unsigned y=box.y; y<box.y+box.h; ++y) {
        for (unsigned x=box.x; x<box.x+box.w; ++x) {
            const uint8_t* p = pixels + 4*(y*width+x);
            if (p[3] < 128) continue;
            unsigned lum = (54*p[0]+183*p[1]+19*p[2]) >> 8;
            if (lum<lo) lo=lum;
            if (lum>hi) hi=lum;
            unsigned key = ((p[0]>>4)<<8) | ((p[1]>>4)<<4) | (p[2]>>4);
            ++counts[key];
            sample[key] = (p[0]<<16) | (p[1]<<8) | p[2];
        }
    }
    if (hi < lo+32) return false;
    unsigned best[4] = {0};
    for (unsigned k=0; k<4096; ++k) {
        if (!counts[k]) continue;
        uint32_t c = sample[k];
        unsigned r=c>>16, g=(c>>8)&255, b=c&255;
        unsigned lum=(54*r+183*g+19*b)>>8;
        unsigned slot=3-(lum-lo)*4/(hi-lo+1);
        if (counts[k] > best[slot]) {
            best[slot]=counts[k];
            out[3*slot]=r; out[3*slot+1]=g; out[3*slot+2]=b;
        }
    }
    if (!best[0] || !best[3]) return false;
    for (unsigned k=1; k<3; ++k) {
        if (best[k]) continue;
        unsigned left=k-1, right=k+1;
        while (!best[left]) --left;
        while (!best[right]) ++right;
        for (unsigned j=0; j<3; ++j)
            out[k*3+j]=(out[left*3+j]*(right-k)+out[right*3+j]*(k-left))/(right-left);
    }
    return true;
}

static char azStateDir[PATH_MAX], azDownload[PATH_MAX];
static pid_t azCurl;
static const struct AzReference* azPendingRef;
static bool azAttempted, azOriginal, azL3Down, azChord;
static unsigned azPollDelay;
static const uint32_t azGray[12] = {
    0xFFFFFF,0xADADAD,0x525252,0, 0xFFFFFF,0xADADAD,0x525252,0, 0xFFFFFF,0xADADAD,0x525252,0
};
static bool azGamePath(char* dst, uint32_t crc, const char* suffix) {
    if (!*azStateDir) return false;
    int n=snprintf(dst, PATH_MAX, "%s/%08x.%s", azStateDir, (unsigned)crc, suffix);
    return n>0 && n<PATH_MAX;
}
static void azPrepareDir(void) {
    if (*azStateDir) return;
    const unsigned locations[] = {RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY, RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY};
    for (size_t i=0;i<2;++i) {
        const char* parent=NULL;
        if (!environCallback(locations[i], &parent) || !parent || !*parent) continue;
        int n=snprintf(azStateDir,sizeof(azStateDir),"%s/azeezos-gb-colors",parent);
        if (n>0 && n<PATH_MAX && (mkdir(azStateDir,0755)==0 || errno==EEXIST) &&
            access(azStateDir,W_OK|X_OK)==0) return;
    }
    azStateDir[0]=0;
}
static bool azReadRgb(const char* path, uint32_t* colors) {
    FILE* f=fopen(path,"rb");
    if (!f) return false;
    uint8_t b[36];
    bool ok=fread(b,1,sizeof(b),f)==sizeof(b) && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    if (ok) for (size_t i=0;i<12;++i) colors[i]=(b[i*3]<<16)|(b[i*3+1]<<8)|b[i*3+2];
    return ok;
}
static void azStopFetch(void) {
    if (azCurl>0) {
        int status;
        pid_t r;
        do { r=waitpid(azCurl,&status,WNOHANG); } while (r<0 && errno==EINTR);
        if (!r) {
            kill(azCurl,SIGKILL);
            while (waitpid(azCurl,&status,0)<0 && errno==EINTR) {}
        }
    }
    azCurl=0;
    if (*azDownload) unlink(azDownload);
    azDownload[0]=0;
}
static void azStartFetch(const struct AzReference* ref) {
    if (azAttempted || !ref || !*azStateDir) return;
    azAttempted=true;
    int n=snprintf(azDownload,sizeof(azDownload),"%s/shot-XXXXXX",azStateDir);
    if (n<0 || n>=PATH_MAX) { azDownload[0]=0; return; }
    int fd=mkstemp(azDownload);
    if (fd<0) { azDownload[0]=0; return; }
    close(fd);
    char* const args[]={"curl","-q","-fsS","--proto","=https","--connect-timeout","12","--max-time","25",
                        "--retry","1","--retry-delay","2",
                        "--max-filesize","1048576","--output",azDownload,(char*)ref->url,NULL};
    extern char** environ;
    pid_t child=0;
    if (posix_spawn(&child,"/usr/bin/curl",NULL,NULL,args,environ)!=0) { azStopFetch(); return; }
    azPendingRef=ref;
    azCurl=child;
    azPollDelay=0;
}
static bool azFinishFetch(uint32_t crc) {
    if (!azCurl) return false;
    if (azPollDelay) { --azPollDelay; return false; }
    azPollDelay=15;
    int status;
    pid_t r=waitpid(azCurl,&status,WNOHANG);
    if (!r || (r<0 && errno==EINTR)) return false;
    azCurl=0;
    bool ok=false;
    uint8_t rgb[36];
    if (r>0 && WIFEXITED(status) && !WEXITSTATUS(status)) {
        int w,h,channels;
        const struct AzReference* ref=azPendingRef;
        uint8_t* pixels=stbi_load(azDownload,&w,&h,&channels,4);
        if (pixels && w==(int)ref->width && h==(int)ref->height) {
            ok=true;
            for (unsigned k=0;k<3;++k)
                if (!azExtractRamp(pixels,ref->width,ref->layer[k],rgb+k*12)) ok=false;
        }
        stbi_image_free(pixels);
    }
    /* Reuse the private, unique temporary path for an atomic cache install. */
    char path[PATH_MAX];
    if (ok && azGamePath(path,crc,"rgb")) {
        FILE* f=fopen(azDownload,"wb");
        ok=false;
        if (f) {
            bool written=fwrite(rgb,1,sizeof(rgb),f)==sizeof(rgb);
            ok=fclose(f)==0 && written && rename(azDownload,path)==0;
        }
    } else ok=false;
    azStopFetch();
    return ok;
}
