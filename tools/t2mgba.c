/* SPDX-License-Identifier: MPL-2.0
 * Native mGBA mCore frontend: no libretro or RetroArch calls. */
#include <SDL.h>
#include <GLES3/gl3.h>
#include <mgba/core/core.h>
#include <mgba/core/config.h>
#include <mgba/core/cheats.h>
#include <mgba/core/serialize.h>
#include <fcntl.h>
#include <glob.h>
#include <math.h>
#include <ctype.h>
#include <mgba-util/audio-buffer.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int azGbaAffineFilter;
static struct mCore* core;
#include "az-polygon-trace.h"
#include "az-polygon-raster.h"
#include <mgba-util/vfs.h>
#include <mgba/internal/gba/gba.h>

extern GLuint azGbaExteriorTexture(void);
extern void azGbaSetRasterScale(int scale);
extern void azGbaSetDualPanels(int enabled);
extern void azGbaSetPrimaryPanel(int panel);

static int raster_scale=2;
static int panel_dirty=1,fast_forward=0,screen_filter=0,restart_scale=0;

static int panel_tab=0,slot=1,cheat_page=0;
static char panel_status[96]="READY",resume_path[4096];
static struct mCheatDevice* cheat_device;
static mColor software_lcd[240*160];
extern void azGbaSoftwareEnable(int enable,int dual);
extern void azGbaSoftwarePrimary(int panel);
extern mColor* azGbaSoftwareScene(void);
extern unsigned azGbaBatches,azGbaPaletteRows,azGbaVramUploads;
static volatile sig_atomic_t quit;
static void stop(int sig){(void)sig;quit=1;}
static double now(void){return (double)SDL_GetPerformanceCounter()/SDL_GetPerformanceFrequency();}
/* RG DS ICM-42607P via IIO. Use the board mount matrix diag(-1, 1, -1).
 * Read only when a cartridge requests motion, at most once per frame. */
static struct {
    int fd[3], sampled;
    double scale[3];
    int32_t value[3];
} motion = {.fd={-1,-1,-1}};
static SDL_GameController* rumble_pad;
static struct mRumbleIntegrator rumble;
static int rumble_active;
static int sensor_number(int fd,double* result){
    char buf[80],*end;
    if(fd<0||lseek(fd,0,SEEK_SET)<0)return 0;
    ssize_t n=read(fd,buf,sizeof(buf)-1);
    if(n<=0)return 0;
    buf[n]=0;
    double v=strtod(buf,&end);
    if(end==buf||!isfinite(v))return 0;
    *result=v;return 1;
}
static int sensor_open(const char* dir,const char* attr){
    char path[512];
    int n=snprintf(path,sizeof(path),"%s/%s",dir,attr);
    return n<0||(size_t)n>=sizeof(path)?-1:open(path,O_RDONLY|O_CLOEXEC);
}
static unsigned motion_open(const char* pattern){
    const char* raw[]={"in_accel_x_raw","in_accel_y_raw","in_anglvel_z_raw"};
    const char* scale[]={"in_accel_scale","in_accel_scale","in_anglvel_scale"};
    unsigned found=0;
    glob_t dev={0};
    if(glob(pattern,0,NULL,&dev)==0)for(size_t j=0;j<dev.gl_pathc;++j){
        const char* dir=dev.gl_pathv[j];
        int name=sensor_open(dir,"name");
        char chip[80]={0};
        if(name<0)continue;
        ssize_t n=read(name,chip,sizeof(chip)-1);close(name);
        if(n<=0||!strstr(chip,"icm42607"))continue;
        for(int i=0;i<3;++i)if(motion.fd[i]<0){
            int sc=sensor_open(dir,scale[i]);double v=0;
            int valid=sensor_number(sc,&v)&&v>0;
            if(sc>=0)close(sc);
            if(valid && (motion.fd[i]=sensor_open(dir,raw[i]))>=0){
                motion.scale[i]=v;found|=1u<<i;
            }
        }
    }
    globfree(&dev);
    return found;
}
static void motion_close(void){
    for(int i=0;i<3;++i){if(motion.fd[i]>=0)close(motion.fd[i]);motion.fd[i]=-1;motion.value[i]=0;}
    motion.sampled=0;
}
static int32_t motion_units(double x){
    if(x>INT32_MAX)return INT32_MAX;
    if(x<INT32_MIN)return INT32_MIN;
    return isfinite(x)?(int32_t)x:0;
}
static void motion_sample(struct mRotationSource* unused){
    (void)unused;
    if(motion.sampled)return;
    motion.sampled=1;
    const double units[]={33554432.0,-33554432.0,110000000.0};
    for(int i=0;i<3;++i){
        double v;
        motion.value[i]=sensor_number(motion.fd[i],&v)?motion_units(v*motion.scale[i]*units[i]):0;
    }
}
static int32_t tilt_x(struct mRotationSource* s){motion_sample(s);return motion.value[0];}
static int32_t tilt_y(struct mRotationSource* s){motion_sample(s);return motion.value[1];}
static int32_t gyro_z(struct mRotationSource* s){motion_sample(s);return motion.value[2];}
static struct mRotationSource rotation={.sample=motion_sample,.readTiltX=tilt_x,.readTiltY=tilt_y,.readGyroZ=gyro_z};
static void gba_rumble(struct mRumbleIntegrator* r,float level){
    (void)r;
    if(!rumble_pad)return;
    const int active=isfinite(level)&&level>0.01f;
    if(!active&&!rumble_active)return;
    Uint16 strength=active?(Uint16)(fminf(level,1.f)*65535.f):0;
    SDL_GameControllerRumble(rumble_pad,strength,strength,67);
    rumble_active=active;
}
static SDL_GameController* pad_open(void){
    for(int i=0;i<SDL_NumJoysticks();i++)if(SDL_IsGameController(i)){SDL_GameController* p=SDL_GameControllerOpen(i);if(p)return p;}
    return NULL;
}
static unsigned keys(SDL_GameController* p){
    const Uint8* k=SDL_GetKeyboardState(NULL);unsigned v=0;
#define K(i,kb,pb) if(k[SDL_SCANCODE_##kb]||(p&&SDL_GameControllerGetButton(p,SDL_CONTROLLER_BUTTON_##pb)))v|=1u<<(i)
    K(0,X,B);K(1,Z,A);K(2,BACKSPACE,BACK);K(3,RETURN,START);
    K(4,RIGHT,DPAD_RIGHT);K(5,LEFT,DPAD_LEFT);K(6,UP,DPAD_UP);K(7,DOWN,DPAD_DOWN);
    K(8,S,RIGHTSHOULDER);K(9,A,LEFTSHOULDER);
#undef K
    return v;
}
/* Single-pass scanout compositor: no intermediate 640x480 framebuffer copy. */
static GLuint scanout_program,scanout_vao;
static GLuint shader(GLenum kind,const char* src){
    GLuint id=glCreateShader(kind);GLint ok=0;glShaderSource(id,1,&src,NULL);glCompileShader(id);glGetShaderiv(id,GL_COMPILE_STATUS,&ok);
    if(!ok){char log[1024];glGetShaderInfoLog(id,sizeof(log),NULL,log);fprintf(stderr,"%s\n",log);glDeleteShader(id);return 0;}return id;
}
static int scanout_init(void){
    const char* vs="#version 300 es\nvoid main(){ vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.0-1.0,0,1);}\n";
    const char* fs="#version 300 es\nprecision highp float;precision highp int;uniform sampler2D lcd;uniform sampler2D ext;uniform int hasExt;uniform int rasterScale;uniform int panelIndex;uniform int primaryPanel;uniform int screenFilter;out vec4 color;void main(){ivec2 p=ivec2(gl_FragCoord.xy)/(3-rasterScale);if(rasterScale==1){color=texelFetch(lcd,ivec2(p.x,240*(panelIndex+1)-1-p.y),0);}else{int margin=40*rasterScale;int right=280*rasterScale;int top=200*rasterScale;if(panelIndex==primaryPanel&&p.x>=margin&&p.x<right&&p.y>=margin&&p.y<top)color=texelFetch(lcd,ivec2(p.x-margin,top-1-p.y),0);else if(hasExt!=0)color=texelFetch(ext,ivec2(p.x,(240*(panelIndex+1))*rasterScale-1-p.y),0);else color=vec4(0,0,0,1);}ivec2 q=ivec2(gl_FragCoord.xy);if(screenFilter==1&&(q.x%4==0||q.y%4==0))color.rgb*=0.65;else if(screenFilter==2&&q.y%2==0)color.rgb*=0.65;}\n";
    GLuint v=shader(GL_VERTEX_SHADER,vs),f=shader(GL_FRAGMENT_SHADER,fs);if(!v||!f)return 0;
    scanout_program=glCreateProgram();glAttachShader(scanout_program,v);glAttachShader(scanout_program,f);glLinkProgram(scanout_program);glDeleteShader(v);glDeleteShader(f);
    GLint ok=0;glGetProgramiv(scanout_program,GL_LINK_STATUS,&ok);if(!ok)return 0;
    glUseProgram(scanout_program);glUniform1i(glGetUniformLocation(scanout_program,"lcd"),0);glUniform1i(glGetUniformLocation(scanout_program,"ext"),1);glUniform1i(glGetUniformLocation(scanout_program,"rasterScale"),raster_scale);
    glGenVertexArrays(1,&scanout_vao);return 1;
}
static void present(GLuint tex,SDL_Window* w,GLuint vao,int panel){
    glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,640,480);
    glDisable(GL_SCISSOR_TEST);glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);glDisable(GL_CULL_FACE);glColorMask(1,1,1,1);
    GLuint ext=raster_scale==1?tex:azGbaExteriorTexture();
    glUseProgram(scanout_program);glBindVertexArray(vao);
    glUniform1i(glGetUniformLocation(scanout_program,"panelIndex"),panel);
    glUniform1i(glGetUniformLocation(scanout_program,"screenFilter"),screen_filter);
    glUniform1i(glGetUniformLocation(scanout_program,"primaryPanel"),0);
    glActiveTexture(GL_TEXTURE0);glBindSampler(0,0);glBindTexture(GL_TEXTURE_2D,tex);
    glActiveTexture(GL_TEXTURE1);glBindSampler(1,0);glBindTexture(GL_TEXTURE_2D,ext?ext:tex);
    glUniform1i(glGetUniformLocation(scanout_program,"hasExt"),ext!=0);
    glDrawArrays(GL_TRIANGLES,0,3);
    glBindVertexArray(0);glActiveTexture(GL_TEXTURE0);
    SDL_GL_SwapWindow(w);
}

/* Exact revision-gated SNES character palette delta; original file untouched.
 * No color changes in any other game, no fullscreen color filter. */
static const struct {uint32_t offset;uint8_t before[30],after[30];} azDkcPalettes[]={
 {0x9baee,{0x88,0x00,0xcc,0x00,0xf1,0x00,0x57,0x01,0xbb,0x01,0x5f,0x02,0xdf,0x22,0x1f,0x00,0x75,0x00,0x13,0x01,0x3f,0x42,0xbf,0x52,0x1f,0x63,0x9f,0x6f,0xff,0x7f},{0x43,0x00,0x88,0x00,0xcc,0x00,0x11,0x01,0x55,0x01,0x98,0x01,0xda,0x01,0x1f,0x00,0x10,0x00,0xd3,0x00,0x1f,0x3a,0x9f,0x4a,0x1f,0x5f,0x9f,0x6f,0xff,0x7f}},
 {0x9c4ee,{0x6c,0x08,0xd2,0x0c,0x18,0x11,0x3e,0x15,0x5f,0x15,0xbd,0x31,0x1f,0x36,0x5f,0x3a,0xdf,0x46,0x5f,0x53,0x1d,0x00,0x1f,0x00,0xbf,0x35,0x31,0x46,0xff,0x7f},{0x66,0x04,0x8a,0x08,0xcd,0x0c,0x12,0x0d,0x56,0x11,0x52,0x1d,0xd9,0x2d,0x7f,0x3a,0xdf,0x46,0x5f,0x4f,0x55,0x04,0x7a,0x08,0xdf,0x10,0xef,0x3d,0xff,0x7f}},
 {0x9c52e,{0x6c,0x08,0xd2,0x0c,0x18,0x11,0x3e,0x15,0x5f,0x15,0xbd,0x31,0x1f,0x36,0x5f,0x3a,0xdf,0x46,0x5f,0x53,0x39,0x01,0x7f,0x02,0x5f,0x03,0x31,0x46,0xff,0x7f},{0x66,0x04,0x8a,0x08,0xcd,0x0c,0x12,0x0d,0x56,0x11,0x52,0x1d,0xd9,0x2d,0x7f,0x3a,0xdf,0x46,0x5f,0x4f,0xd5,0x01,0xba,0x02,0x9f,0x03,0xef,0x3d,0xff,0x7f}}
};
static const uint8_t azDkcIps[]={0x50,0x41,0x54,0x43,0x48,0x09,0xba,0xee,0x00,0x1e,0x43,0x00,0x88,0x00,0xcc,0x00,0x11,0x01,0x55,0x01,0x98,0x01,0xda,0x01,0x1f,0x00,0x10,0x00,0xd3,0x00,0x1f,0x3a,0x9f,0x4a,0x1f,0x5f,0x9f,0x6f,0xff,0x7f,0x09,0xc4,0xee,0x00,0x1e,0x66,0x04,0x8a,0x08,0xcd,0x0c,0x12,0x0d,0x56,0x11,0x52,0x1d,0xd9,0x2d,0x7f,0x3a,0xdf,0x46,0x5f,0x4f,0x55,0x04,0x7a,0x08,0xdf,0x10,0xef,0x3d,0xff,0x7f,0x09,0xc5,0x2e,0x00,0x1e,0x66,0x04,0x8a,0x08,0xcd,0x0c,0x12,0x0d,0x56,0x11,0x52,0x1d,0xd9,0x2d,0x7f,0x3a,0xdf,0x46,0x5f,0x4f,0xd5,0x01,0xba,0x02,0x9f,0x03,0xef,0x3d,0xff,0x7f,0x45,0x4f,0x46};
static int azDkcRestore(struct mCore* c){
    const char* opt=getenv("T2MGBA_DKC_RESTORE");
    if(!opt||strcmp(opt,"on"))return 1;
    uint32_t crc=0;c->checksum(c,&crc,mCHECKSUM_CRC32);
    if(crc!=0x12f7a968u)return 1;
    for(unsigned i=0;i<sizeof azDkcPalettes/sizeof *azDkcPalettes;i++)
        for(unsigned j=0;j<30;j++)
            if((uint8_t)c->rawRead8(c,0x08000000u+azDkcPalettes[i].offset+j,-1)!=azDkcPalettes[i].before[j]){
                fprintf(stderr,"DKC restoration refused: source palette mismatch\n");return 0;
            }
    struct VFile* patch=VFileFromConstMemory(azDkcIps,sizeof azDkcIps);
    if(!patch)return 0;
    bool ok=c->loadPatch(c,patch);patch->close(patch);
    if(!ok)return 0;
    for(unsigned i=0;i<sizeof azDkcPalettes/sizeof *azDkcPalettes;i++)
        for(unsigned j=0;j<30;j++)
            if((uint8_t)c->rawRead8(c,0x08000000u+azDkcPalettes[i].offset+j,-1)!=azDkcPalettes[i].after[j]){
                fprintf(stderr,"DKC restoration failed: patched palette verification\n");return 0;
            }
    fprintf(stderr,"DKC SNES restoration: three character palette candidates applied, original ROM untouched\n");
    return 1;
}


/* DKC reference capture: dump native decoded tile/map state, not an inferred ROM layout.
 * Eight rolling snapshots every 120 emulated frames, opt-in, no guest state changes.
 * Format AZDKC001, little-endian CRC/frame, IO, VRAM, palette, OAM, EWRAM, IWRAM. */
static int azDkcCaptureEnabled;
static unsigned azDkcFrame;
static void azDkcCaptureInit(struct mCore* c){
    uint32_t crc=0;c->checksum(c,&crc,mCHECKSUM_CRC32);
    const char* opt=getenv("T2MGBA_DKC_CAPTURE");
    azDkcCaptureEnabled=crc==0x12f7a968u&&opt&&!strcmp(opt,"on");
    azDkcFrame=0;
    if(azDkcCaptureEnabled)fprintf(stderr,"DKC tile capture: eight rolling native snapshots in launch-logs; diagnostic only\n");
}
static void azDkcCapture(struct mCore* c){
    if(!azDkcCaptureEnabled)return;
    if(++azDkcFrame%120)return;
    struct GBA* g=(struct GBA*)c->board;
    if(!g||!g->video.vram||!g->memory.wram||!g->memory.iwram)return;
    char path[256],tmp[272];
    snprintf(path,sizeof path,"/data/banana/launch-logs/dkc-tiles-%u.bin",(azDkcFrame/120)%8);
    snprintf(tmp,sizeof tmp,"%s.tmp",path);
    FILE* f=fopen(tmp,"wb");if(!f)return;
    uint32_t meta[2]={0x12f7a968u,azDkcFrame};
    int ok=fwrite("AZDKC001",1,8,f)==8&&fwrite(meta,1,sizeof meta,f)==sizeof meta;
#define AZ_CAP(p,n) if(ok)ok=fwrite((p),1,(n),f)==(n)
    AZ_CAP(g->memory.io,0x400);
    AZ_CAP(g->video.vram,0x18000);
    AZ_CAP(g->video.palette,0x400);
    AZ_CAP(&g->video.oam,0x400);
    AZ_CAP(g->memory.wram,0x40000);
    AZ_CAP(g->memory.iwram,0x8000);
#undef AZ_CAP
    if(fclose(f))ok=0;
    if(ok){if(rename(tmp,path))unlink(tmp);}else unlink(tmp);
}


/* Bottom control panel, drawn only on change. No extra framebuffer or font dependency. */
static const unsigned char glyphs[36][7]={
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},
 {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},
 {14,4,4,4,4,4,14},{7,2,2,2,18,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
 {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
 {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
 {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
 {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{30,1,1,14,1,1,30},
 {2,6,10,18,31,2,2},{31,16,16,30,1,1,30},{14,16,16,30,17,17,14},{31,1,2,4,8,8,8},
 {14,17,17,14,17,17,14},{14,17,17,15,1,1,14}
};
static void rect(int x,int y,int w,int h,unsigned rgb){
    if(w<=0||h<=0)return;
    glScissor(x,480-y-h,w,h);
    glClearColor(((rgb>>16)&255)/255.0f,((rgb>>8)&255)/255.0f,(rgb&255)/255.0f,1);
    glClear(GL_COLOR_BUFFER_BIT);
}
static void label(int x,int y,int scale,const char* str,unsigned rgb){
    for(;*str&&x+5*scale<640;str++,x+=6*scale){
        int ch=toupper((unsigned char)*str),i=ch>='A'&&ch<='Z'?ch-'A':ch>='0'&&ch<='9'?ch-'0'+26:-1;
        if(i>=0){for(int r=0;r<7;r++)for(int b=0;b<5;b++)if(glyphs[i][r]&(16>>b))rect(x+b*scale,y+r*scale,scale,scale,rgb);}
        else if(ch=='-')rect(x,y+3*scale,5*scale,scale,rgb);
        else if(ch=='.'||ch==':'){rect(x+2*scale,y+6*scale,scale,scale,rgb);if(ch==':')rect(x+2*scale,y+2*scale,scale,scale,rgb);}
        else if(ch=='/')for(int r=0;r<5;r++)rect(x+(4-r)*scale,y+(r+1)*scale,scale,scale,rgb);
    }
}
static void tile(int x,int y,int w,int h,const char* str,int active){
    rect(x,y,w,h,active?0x285b88:0x243447);
    label(x+12,y+(h-21)/2,3,str,0xffffff);
}
static void status(const char* msg){snprintf(panel_status,sizeof panel_status,"%s",msg);panel_dirty=1;fprintf(stderr,"T2mGBA panel: %s\n",msg);}
static int file_path(char* out,size_t n,const char* save,const char* suffix){
    int v=snprintf(out,n,"%s%s",save,suffix);return v>=0&&(size_t)v<n;
}
static int state_file(struct mCore* c,const char* path,int write,int flags){
    struct VFile* vf=VFileOpen(path,write?(O_WRONLY|O_CREAT|O_TRUNC):O_RDONLY);
    if(!vf)return 0;
    int ok=write?mCoreSaveStateNamed(c,vf,flags):mCoreLoadStateNamed(c,vf,flags);
    return vf->close(vf)&&ok;
}
static int state_atomic(struct mCore* c,const char* path,int flags){
    char tmp[4096];if(!file_path(tmp,sizeof tmp,path,".XXXXXX"))return 0;
    int fd=mkstemp(tmp);if(fd<0)return 0;close(fd);
    int ok=state_file(c,tmp,1,flags)&&rename(tmp,path)==0;
    if(!ok)unlink(tmp);
    return ok;
}
static int cheat_path(char* path,size_t n,const char* save){
    const char* pinned=getenv("T2MGBA_CHEAT_FILE");
    if(pinned&&*pinned){int v=snprintf(path,n,"%s",pinned);return v>=0&&(size_t)v<n;}
    return file_path(path,n,save,".cht");
}
static void cheat_load(struct mCore* c,const char* save){
    cheat_device=c->cheatDevice(c);if(!cheat_device)return;
    char path[4096];if(!cheat_path(path,sizeof path,save))return;
    struct VFile* vf=VFileOpen(path,O_RDONLY);
    int bundled=0;
    if(!vf){
        uint32_t crc=0;
        c->checksum(c,&crc,mCHECKSUM_CRC32);
        snprintf(path,sizeof path,"/usr/share/azeez-gba-cheats/%08X.cht",(unsigned)crc);
        vf=VFileOpen(path,O_RDONLY);
        bundled=1;
    }
    if(!vf)return;
    if(!mCheatParseFile(cheat_device,vf)){
        mCheatDeviceClear(cheat_device);status("CHEAT FILE INVALID");
    }else if(bundled){
        for(size_t i=0;i<mCheatSetsSize(&cheat_device->cheats);i++){
            struct mCheatSet* set=*mCheatSetsGetPointer(&cheat_device->cheats,i);
            set->enabled=false;
            mCheatRefresh(cheat_device,set);
        }
        fprintf(stderr,"GBA: loaded %zu bundled cheats for ROM CRC\n",mCheatSetsSize(&cheat_device->cheats));
    }
    vf->close(vf);
}
static int cheat_save(const char* save){
    char path[4096],tmp[4096];
    if(!cheat_path(path,sizeof path,save)||!file_path(tmp,sizeof tmp,path,".XXXXXX"))return 0;
    int fd=mkstemp(tmp);if(fd<0)return 0;close(fd);
    struct VFile* vf=VFileOpen(tmp,O_WRONLY|O_TRUNC);
    int ok=0;if(vf){ok=mCheatSaveFile(cheat_device,vf);ok=vf->close(vf)&&ok;}
    if(ok)ok=rename(tmp,path)==0;
    if(!ok)unlink(tmp);
    return ok;
}
static size_t cheat_count(void){return cheat_device?mCheatSetsSize(&cheat_device->cheats):0;}
static void control_draw(SDL_Window* win){
    char t[80];
    glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,640,480);glColorMask(1,1,1,1);
    glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glDisable(GL_STENCIL_TEST);glEnable(GL_SCISSOR_TEST);
    rect(0,0,640,480,0x101923);label(16,12,3,"AZEEZ OS / T2MGBA",0xdcecff);
    tile(16,48,196,48,"CONTROLS",panel_tab==0);tile(222,48,196,48,"STATES",panel_tab==1);tile(428,48,196,48,"CHEATS",panel_tab==2);
    if(panel_tab==0){
        tile(16,108,608,58,fast_forward?"FAST FORWARD 2X ON":"FAST FORWARD OFF",fast_forward);
        tile(16,178,298,58,"240P",raster_scale==1);tile(326,178,298,58,"480P",raster_scale==2);
        tile(16,248,608,58,azGbaAffineFilter?"AFFINE BILINEAR":"AFFINE NEAREST",azGbaAffineFilter);
        tile(16,318,196,58,"CLEAN",screen_filter==0);tile(222,318,196,58,"LCD GRID",screen_filter==1);tile(428,318,196,58,"SCANLINES",screen_filter==2);
    }else if(panel_tab==1){
        for(int i=0;i<9;i++){snprintf(t,sizeof t,"SLOT %d",i+1);tile(16+(i%3)*206,108+(i/3)*58,196,50,t,slot==i+1);}
        tile(16,292,298,78,"SAVE STATE",0);tile(326,292,298,78,"LOAD STATE",0);
    }else{
        size_t n=cheat_count();
        if(!n)label(18,130,3,"NO CHEATS INSTALLED",0xdcecff);
        for(int i=0;i<5&&(size_t)(cheat_page*5+i)<n;i++){
            struct mCheatSet* set=*mCheatSetsGetPointer(&cheat_device->cheats,cheat_page*5+i);
            snprintf(t,sizeof t,"%s %.25s",set->enabled?"ON":"OFF",set->name?set->name:"CHEAT");
            tile(16,108+i*55,608,49,t,set->enabled);
        }
        tile(16,388,298,42,"PREVIOUS",0);tile(326,388,298,42,"NEXT",0);
    }
    label(16,450,2,panel_status,0xdcecff);
    glDisable(GL_SCISSOR_TEST);SDL_GL_SwapWindow(win);panel_dirty=0;
}
/* Resolution changes rebuild native display contexts after saving progress. */
static int prepare_display_restart(struct mCore* c,const char* save,int scale){
    if(restart_scale)return 0;
    if(!file_path(resume_path,sizeof resume_path,save,".resume.XXXXXX"))return 0;
    int fd=mkstemp(resume_path);if(fd<0){resume_path[0]=0;return 0;}close(fd);
    if(!state_atomic(c,resume_path,SAVESTATE_SAVEDATA|SAVESTATE_RTC)){
        unlink(resume_path);resume_path[0]=0;return 0;
    }
    restart_scale=scale;return 1;
}
static void control_touch(struct mCore* c,const char* save,int x,int y){
    if(x<16||x>=624||y<48||y>=430)return;
    if(y<96){panel_tab=x<217?0:x<423?1:2;panel_dirty=1;return;}
    if(panel_tab==0){
        if(y>=108&&y<166){fast_forward^=1;status(fast_forward?"FAST FORWARD 2X - AUDIO MUTED":"NORMAL SPEED");}
        else if(y>=178&&y<236){
            int target=x<320?1:2;
            if(target==raster_scale)return;
            if(prepare_display_restart(c,save,target))status("CHANGING RESOLUTION");
            else status("RESOLUTION CHANGE FAILED");
        }else if(y>=248&&y<306){azGbaAffineFilter^=1;status(azGbaAffineFilter?"AFFINE BILINEAR":"AFFINE NEAREST");}
        else if(y>=318&&y<376){screen_filter=x<217?0:x<423?1:2;status("DISPLAY FILTER CHANGED");}
    }else if(panel_tab==1){
        if(y>=108&&y<274){slot=(y-108)/58*3+(x-16)/206+1;panel_dirty=1;}
        else if(y>=292&&y<370){
            char suffix[32],path[4096];snprintf(suffix,sizeof suffix,".state%d",slot);
            if(!file_path(path,sizeof path,save,suffix)){status("STATE PATH TOO LONG");return;}
            int ok=x<320?state_atomic(c,path,SAVESTATE_RTC):state_file(c,path,0,SAVESTATE_RTC);
            status(ok?(x<320?"STATE SAVED":"STATE LOADED"):"STATE OPERATION FAILED");
        }
    }else{
        if(y>=108&&y<383){
            size_t i=(size_t)cheat_page*5+(y-108)/55;
            if(i>=cheat_count())return;
            struct mCheatSet* set=*mCheatSetsGetPointer(&cheat_device->cheats,i);
            set->enabled=!set->enabled;mCheatRefresh(cheat_device,set);
            if(!cheat_save(save)){set->enabled=!set->enabled;mCheatRefresh(cheat_device,set);status("CHEAT SAVE FAILED");}
            else status(set->enabled?"CHEAT ENABLED":"CHEAT DISABLED");
        }else if(y>=388){if(x<320&&cheat_page>0)cheat_page--;else if(x>=320&&(size_t)(cheat_page+1)*5<cheat_count())cheat_page++;panel_dirty=1;}
    }
}

int main(int argc,char** argv){
    if(argc==2&&!strcmp(argv[1],"--polygon-selftest"))return azPolygonSelfTest();
    if(argc==2&&!strcmp(argv[1],"--version")){puts("T2mGBA native GLES3 240p / 480p");return 0;}
    if(argc<3){fprintf(stderr,"Usage: t2mgba ROM SAVE [BIOS]\n");return 2;}
    const char* resolution=getenv("T2MGBA_RESOLUTION");
    raster_scale=resolution&&!strcmp(resolution,"480")?2:1;
    azGbaSetRasterScale(raster_scale);
    /* Single gameplay viewport only. Ignore legacy dual-viewport settings. */
    azGbaSetDualPanels(0);
    azGbaSetPrimaryPanel(0);
    azGbaSoftwarePrimary(0);
    const char* af=getenv("T2MGBA_AFFINE");if(af)azGbaAffineFilter=atoi(af)==1;
    const char* sf=getenv("T2MGBA_FILTER");if(sf&&atoi(sf)>=0&&atoi(sf)<=2)screen_filter=atoi(sf);
    const char* ff=getenv("T2MGBA_FF");if(ff)fast_forward=atoi(ff)==1;
    azGbaSoftwareEnable(raster_scale==1,0);
    signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGHUP,stop);
    int rc=2,init=0,config=0,loaded=0;
    struct mCore* c=NULL;SDL_Window* w=NULL;SDL_GLContext ctx=NULL;
    SDL_Window* second=NULL;SDL_GLContext second_ctx=NULL;
    SDL_GameController* pad=NULL;SDL_AudioDeviceID audio=0;SDL_AudioStream* stream=NULL;
    GLuint tex=0,fbo=0;unsigned rate=0;
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMECONTROLLER))goto done;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,0);SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE,0);
    int count=SDL_GetNumVideoDisplays(),display=count>1?1:0;
    const char* top=getenv("BANANA_TOP");if(!top)top="DSI-2";
    for(int i=0;i<count;i++){const char* n=SDL_GetDisplayName(i);if(n&&strstr(n,top)){display=i;break;}}
    const char* d=getenv("T2MGBA_DISPLAY");if(d&&atoi(d)>=0&&atoi(d)<count)display=atoi(d);
    w=SDL_CreateWindow("T2mGBA",SDL_WINDOWPOS_CENTERED_DISPLAY(display),SDL_WINDOWPOS_CENTERED_DISPLAY(display),640,480,SDL_WINDOW_OPENGL|SDL_WINDOW_FULLSCREEN);
    if(!w)goto done;
    ctx=SDL_GL_CreateContext(w);if(!ctx)goto done;
    int ww,hh;SDL_GL_GetDrawableSize(w,&ww,&hh);if(ww!=640||hh!=480)goto done;
    SDL_GL_SetSwapInterval(0);
    if(count>=2){
        int other=display==0?1:0;
        /* Independent UI context: no game texture sharing, no cross-context fences. */
        SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,0);
        second=SDL_CreateWindow("T2mGBA controls",SDL_WINDOWPOS_CENTERED_DISPLAY(other),SDL_WINDOWPOS_CENTERED_DISPLAY(other),640,480,SDL_WINDOW_OPENGL|SDL_WINDOW_FULLSCREEN);
        if(second)second_ctx=SDL_GL_CreateContext(second);
        if(second_ctx){
            SDL_GL_GetDrawableSize(second,&ww,&hh);
            if(ww!=640||hh!=480){SDL_GL_DeleteContext(second_ctx);second_ctx=NULL;}
            else SDL_GL_SetSwapInterval(0);
        }
        if(!second_ctx){
            fprintf(stderr,"Bottom controls unavailable; continuing top-only: %s\n",SDL_GetError());
            if(second)SDL_DestroyWindow(second);
            second=NULL;
        }
        if(SDL_GL_MakeCurrent(w,ctx))goto done;
    }
    fprintf(stderr,"T2mGBA: %dp internal=%dx%d LCD=%dx%d physical=640x480 %s %s swap=%d\n",240*raster_scale,320*raster_scale,240*raster_scale,240*raster_scale,160*raster_scale,SDL_GetCurrentVideoDriver(),(const char*)glGetString(GL_VERSION),SDL_GL_GetSwapInterval());
    c=mCoreFind(argv[1]);if(!c||c->platform(c)!=mPLATFORM_GBA||!c->init(c))goto done;
    init=1;
    if(!c->supportsFeature(c,mCORE_FEATURE_OPENGL))goto done;
    mCoreInitConfig(c,"t2mgba");config=1;
    struct mCoreOptions opts={0};opts.useBios=true;opts.skipBios=true;opts.volume=256;opts.audioBuffers=4096;
    if(argc>3&&access(argv[3],R_OK)==0)opts.bios=argv[3];
    mCoreConfigLoadDefaults(&c->config,&opts);
    mCoreConfigSetIntValue(&c->config,"hwaccelVideo",raster_scale==2);
    mCoreConfigSetIntValue(&c->config,"videoScale",raster_scale);
    mCoreConfigSetIntValue(&c->config,"frameskip",0);
    mCoreConfigSetIntValue(&c->config,"threadedVideo",0);
    mCoreLoadForeignConfig(c,&c->config);
    if(!mCoreLoadFile(c,argv[1]))goto done;
    loaded=1;
    unsigned sensors=motion_open("/sys/bus/iio/devices/iio:device*");
    if((sensors&3)==3 || (sensors&4))c->setPeripheral(c,mPERIPH_ROTATION,&rotation);
    fprintf(stderr,"T2mGBA motion: tilt=%s gyro=%s\n",(sensors&3)==3?"available":"unavailable",sensors&4?"available":"unavailable");
    mRumbleIntegratorInit(&rumble);
    rumble.setRumble=gba_rumble;
    c->setPeripheral(c,mPERIPH_RUMBLE,&rumble.d);
    azDkcCaptureInit(c);
    if(!azDkcRestore(c))goto done;
    if(!mCoreLoadSaveFile(c,argv[2],false)){fprintf(stderr,"Save open failed\n");goto done;}
    glGenTextures(1,&tex);
    if(raster_scale==1){
        glBindTexture(GL_TEXTURE_2D,tex);
        glTexStorage2D(GL_TEXTURE_2D,1,GL_RGB565,320,240);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        c->setVideoBuffer(c,software_lcd,240);
        c->reset(c);
        fprintf(stderr,"T2mGBA 240p: native software LCD + live VRAM exterior; one RGB565 upload per frame\n");
    }else{
        glGenFramebuffers(1,&fbo);c->setVideoGLTex(c,tex);c->reset(c);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,fbo);glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
        if(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){fprintf(stderr,"GLES output FBO incomplete\n");goto done;}
        glBindFramebuffer(GL_FRAMEBUFFER,0);
    }
    cheat_load(c,argv[2]);
    const char* resume=getenv("T2MGBA_RESUME");
    if(resume){if(!state_file(c,resume,0,SAVESTATE_SAVEDATA|SAVESTATE_RTC)){fprintf(stderr,"Resolution resume failed; state retained at %s\n",resume);goto done;}unlink(resume);unsetenv("T2MGBA_RESUME");}
    core=c;azTraceStart();
    if(!scanout_init())goto done;
    SDL_AudioSpec spec={0};spec.freq=48000;spec.channels=2;spec.format=AUDIO_S16SYS;spec.samples=1024;
    audio=SDL_OpenAudioDevice(NULL,0,&spec,NULL,0);if(!audio)goto done;SDL_PauseAudioDevice(audio,0);
    pad=pad_open();
    double period=(double)c->frameCycles(c)/c->frequency(c);if(period<=0||period>0.1)goto done;
    double deadline=now(),start=deadline,run=0,draw=0,sound=0;unsigned frames=0;rc=0;
    int previous_ff=fast_forward;
    while(!quit){
        SDL_Event e;while(SDL_PollEvent(&e)){
            if(e.type==SDL_QUIT||(e.type==SDL_KEYDOWN&&e.key.keysym.sym==SDLK_ESCAPE))quit=1;
            if(e.type==SDL_CONTROLLERDEVICEADDED&&!pad)pad=pad_open();
            if(e.type==SDL_CONTROLLERDEVICEREMOVED&&pad&&!SDL_GameControllerGetAttached(pad)){gba_rumble(&rumble,0);rumble_pad=NULL;SDL_GameControllerClose(pad);pad=pad_open();}
            if(e.type==SDL_CONTROLLERBUTTONDOWN&&e.cbutton.button==SDL_CONTROLLER_BUTTON_LEFTSTICK){azGbaAffineFilter^=1;panel_dirty=1;fprintf(stderr,"Affine filter: %s\n",azGbaAffineFilter?"bilinear":"nearest");}
            if(second&&e.type==SDL_FINGERDOWN&&(e.tfinger.windowID==SDL_GetWindowID(second)||(!e.tfinger.windowID&&SDL_GetMouseFocus()==second)))control_touch(c,argv[2],(int)(e.tfinger.x*640),(int)(e.tfinger.y*480));
            if(second&&e.type==SDL_MOUSEBUTTONDOWN&&e.button.which!=SDL_TOUCH_MOUSEID&&e.button.windowID==SDL_GetWindowID(second)&&e.button.button==SDL_BUTTON_LEFT)control_touch(c,argv[2],e.button.x,e.button.y);
            if(second&&e.type==SDL_WINDOWEVENT&&e.window.windowID==SDL_GetWindowID(second)&&e.window.event==SDL_WINDOWEVENT_EXPOSED)panel_dirty=1;
            if(restart_scale)break;
        }
        if(restart_scale||quit)break;
        if(previous_ff!=fast_forward){SDL_ClearQueuedAudio(audio);if(stream)SDL_AudioStreamClear(stream);deadline=now();previous_ff=fast_forward;}
        unsigned k=keys(pad);if(quit||(k&12)==12)break;c->setKeys(c,k);
        motion.sampled=0;rumble_pad=pad;
        double a=now();c->runFrame(c);azDkcCapture(c);azTraceTick();double b=now();
        if(raster_scale==1){
            mColor* scene=azGbaSoftwareScene();
            for(int y=0;y<160;++y)memcpy(scene+(40+y)*320+40,software_lcd+y*240,240*sizeof(mColor));
            glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,tex);
            glPixelStorei(GL_UNPACK_ALIGNMENT,2);
            glTexSubImage2D(GL_TEXTURE_2D,0,0,0,320,240,GL_RGB,GL_UNSIGNED_SHORT_5_6_5,scene);
        }
        present(tex,w,scanout_vao,0);
        if(second&&panel_dirty){
            if(SDL_GL_MakeCurrent(second,second_ctx)){
                fprintf(stderr,"Bottom controls context lost; continuing top-only: %s\n",SDL_GetError());
                SDL_GL_DeleteContext(second_ctx);second_ctx=NULL;SDL_DestroyWindow(second);second=NULL;
            }else control_draw(second);
            if(SDL_GL_MakeCurrent(w,ctx)){rc=1;break;}
        }
        double z=now();
        unsigned r=c->audioSampleRate(c);
        if(r!=rate){if(stream)SDL_FreeAudioStream(stream);stream=SDL_NewAudioStream(AUDIO_S16SYS,2,r,AUDIO_S16SYS,2,48000);rate=r;if(!stream){rc=1;break;}}
        int16_t buf[2048];size_t n;int bytes;
        while((n=mAudioBufferRead(c->getAudioBuffer(c),buf,1024))){if(fast_forward)continue;if(SDL_AudioStreamPut(stream,buf,(int)n*4)<0){rc=1;break;}}
        while((bytes=SDL_AudioStreamGet(stream,buf,sizeof buf))>0){
            while(!quit&&SDL_GetQueuedAudioSize(audio)>24000)SDL_Delay(1);
            if(SDL_QueueAudio(audio,buf,bytes)<0){rc=1;break;}
        }
        if(rc||bytes<0){rc=1;break;}
        run+=b-a;draw+=z-b;sound+=now()-z;
        if(++frames==120){
            fprintf(stderr,"T2mGBA fps=%.2f core_ms=%.2f present_ms=%.2f audio_ms=%.2f batches=%.2f palette_rows=%.2f vram_updates=%.2f\n",
                frames/(now()-start),1000*run/frames,1000*draw/frames,1000*sound/frames,
                (double)azGbaBatches/frames,(double)azGbaPaletteRows/frames,(double)azGbaVramUploads/frames);
            frames=azGbaBatches=azGbaPaletteRows=azGbaVramUploads=0;run=draw=sound=0;start=now();
        }
        deadline+=period/(fast_forward?2.0:1.0);double t=now();if(deadline-t>0.001)SDL_Delay((Uint32)((deadline-t)*1000));if(t-deadline>period*3)deadline=t;
    }
done:
    azTraceStop();core=NULL;
    if(ctx&&w)SDL_GL_MakeCurrent(w,ctx);
    if(rc)fprintf(stderr,"T2mGBA exit %d: %s\n",rc,SDL_GetError());
    gba_rumble(&rumble,0);rumble_pad=NULL;motion_close();
    if(stream)SDL_FreeAudioStream(stream);if(audio)SDL_CloseAudioDevice(audio);if(pad)SDL_GameControllerClose(pad);
    if(init){if(loaded)c->unloadROM(c);if(config)mCoreConfigDeinit(&c->config);c->deinit(c);}else if(c)free(c);
    if(scanout_program)glDeleteProgram(scanout_program);if(scanout_vao)glDeleteVertexArrays(1,&scanout_vao);
    if(fbo)glDeleteFramebuffers(1,&fbo);if(tex)glDeleteTextures(1,&tex);
    if(second_ctx)SDL_GL_DeleteContext(second_ctx);if(second)SDL_DestroyWindow(second);
    if(ctx)SDL_GL_DeleteContext(ctx);if(w)SDL_DestroyWindow(w);SDL_Quit();
    if(restart_scale&&!quit&&rc==0){
        if(setenv("T2MGBA_RESUME",resume_path,1)||setenv("T2MGBA_RESOLUTION",restart_scale==2?"480":"240",1)||
           setenv("T2MGBA_AFFINE",azGbaAffineFilter?"1":"0",1)||setenv("T2MGBA_FF",fast_forward?"1":"0",1)||
           setenv("T2MGBA_FILTER",screen_filter==1?"1":screen_filter==2?"2":"0",1)){fprintf(stderr,"Resolution environment failed; state retained at %s\n",resume_path);return 1;}
        execv(argv[0],argv);perror("Display restart");fprintf(stderr,"Resume state retained at %s\n",resume_path);return 1;
    }
    if(restart_scale&&resume_path[0])unlink(resume_path);
    return rc;
}
