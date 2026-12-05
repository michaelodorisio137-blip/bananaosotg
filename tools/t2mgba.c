/* SPDX-License-Identifier: MPL-2.0
 * Native mGBA mCore frontend: no libretro or RetroArch calls. */
#include <SDL.h>
#include <GLES3/gl3.h>
#include <mgba/core/core.h>
#include <mgba/core/config.h>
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
static int dual_panels,primary_panel;
static int raster_scale=2;
static mColor software_lcd[240*160];
extern void azGbaSoftwareEnable(int enable,int dual);
extern void azGbaSoftwarePrimary(int panel);
extern mColor* azGbaSoftwareScene(void);
extern unsigned azGbaBatches,azGbaPaletteRows,azGbaVramUploads;
static volatile sig_atomic_t quit;
static void stop(int sig){(void)sig;quit=1;}
static double now(void){return (double)SDL_GetPerformanceCounter()/SDL_GetPerformanceFrequency();}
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
    const char* fs="#version 300 es\nprecision highp float;precision highp int;uniform sampler2D lcd;uniform sampler2D ext;uniform int hasExt;uniform int rasterScale;uniform int panelIndex;uniform int primaryPanel;out vec4 color;void main(){ivec2 p=ivec2(gl_FragCoord.xy)/(3-rasterScale);if(rasterScale==1){color=texelFetch(lcd,ivec2(p.x,240*(panelIndex+1)-1-p.y),0);return;}int margin=40*rasterScale;int right=280*rasterScale;int top=200*rasterScale;if(panelIndex==primaryPanel&&p.x>=margin&&p.x<right&&p.y>=margin&&p.y<top)color=texelFetch(lcd,ivec2(p.x-margin,top-1-p.y),0);else if(hasExt!=0)color=texelFetch(ext,ivec2(p.x,(240*(panelIndex+1))*rasterScale-1-p.y),0);else color=vec4(0,0,0,1);}\n";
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
    glUniform1i(glGetUniformLocation(scanout_program,"primaryPanel"),primary_panel);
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

int main(int argc,char** argv){
    if(argc==2&&!strcmp(argv[1],"--polygon-selftest"))return azPolygonSelfTest();
    if(argc==2&&!strcmp(argv[1],"--version")){puts("T2mGBA native GLES3 240p / 480p");return 0;}
    if(argc<3){fprintf(stderr,"Usage: t2mgba ROM SAVE [BIOS]\n");return 2;}
    const char* resolution=getenv("T2MGBA_RESOLUTION");
    raster_scale=resolution&&!strcmp(resolution,"480")?2:1;
    azGbaSetRasterScale(raster_scale);
    const char* dual=getenv("T2MGBA_DUAL_VIEWPORT");
    dual_panels=dual&&!strcmp(dual,"on");
    azGbaSetDualPanels(dual_panels);
    azGbaSoftwareEnable(raster_scale==1,dual_panels);
    signal(SIGTERM,stop);signal(SIGINT,stop);signal(SIGHUP,stop);
    int rc=2,init=0,config=0,loaded=0;
    struct mCore* c=NULL;SDL_Window* w=NULL;SDL_GLContext ctx=NULL;
    SDL_Window* second=NULL;SDL_GLContext second_ctx=NULL;GLuint second_vao=0;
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
    if(dual_panels){
        if(count<2){fprintf(stderr,"Dual viewport requires two displays\n");goto done;}
        int other=display==0?1:0;
        SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,1);
        second=SDL_CreateWindow("T2mGBA extension",SDL_WINDOWPOS_CENTERED_DISPLAY(other),SDL_WINDOWPOS_CENTERED_DISPLAY(other),640,480,SDL_WINDOW_OPENGL|SDL_WINDOW_FULLSCREEN);
        if(!second)goto done;
        second_ctx=SDL_GL_CreateContext(second);if(!second_ctx)goto done;
        SDL_GL_GetDrawableSize(second,&ww,&hh);if(ww!=640||hh!=480)goto done;
        SDL_GL_SetSwapInterval(0);glGenVertexArrays(1,&second_vao);
        if(SDL_GL_MakeCurrent(w,ctx))goto done;
        SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,0);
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
    azDkcCaptureInit(c);
    if(!azDkcRestore(c))goto done;
    if(!mCoreLoadSaveFile(c,argv[2],false)){fprintf(stderr,"Save open failed\n");goto done;}
    glGenTextures(1,&tex);
    if(raster_scale==1){
        glBindTexture(GL_TEXTURE_2D,tex);
        glTexStorage2D(GL_TEXTURE_2D,1,GL_RGB565,320,240*(1+dual_panels));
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
    core=c;azTraceStart();
    if(!scanout_init())goto done;
    if(dual_panels){
        if(raster_scale==2&&!azGbaExteriorTexture()){fprintf(stderr,"Dual viewport exterior texture unavailable\n");goto done;}
        if(SDL_GL_MakeCurrent(second,second_ctx))goto done;
        if(!glIsProgram(scanout_program)||!glIsTexture(tex)||(raster_scale==2&&!glIsTexture(azGbaExteriorTexture()))){fprintf(stderr,"Dual viewport contexts do not share renderer resources\n");goto done;}
        if(SDL_GL_MakeCurrent(w,ctx))goto done;
        fprintf(stderr,"Dual viewport: native %dx%d combined; R3 changes anchor\n",320*raster_scale,480*raster_scale);
    }
    SDL_AudioSpec spec={0};spec.freq=48000;spec.channels=2;spec.format=AUDIO_S16SYS;spec.samples=1024;
    audio=SDL_OpenAudioDevice(NULL,0,&spec,NULL,0);if(!audio)goto done;SDL_PauseAudioDevice(audio,0);
    pad=pad_open();
    double period=(double)c->frameCycles(c)/c->frequency(c);if(period<=0||period>0.1)goto done;
    double deadline=now(),start=deadline,run=0,draw=0,sound=0;unsigned frames=0;rc=0;
    while(!quit){
        SDL_Event e;while(SDL_PollEvent(&e)){
            if(e.type==SDL_QUIT||(e.type==SDL_KEYDOWN&&e.key.keysym.sym==SDLK_ESCAPE))quit=1;
            if(e.type==SDL_CONTROLLERDEVICEADDED&&!pad)pad=pad_open();
            if(e.type==SDL_CONTROLLERDEVICEREMOVED&&pad&&!SDL_GameControllerGetAttached(pad)){SDL_GameControllerClose(pad);pad=pad_open();}
            if(e.type==SDL_CONTROLLERBUTTONDOWN&&e.cbutton.button==SDL_CONTROLLER_BUTTON_LEFTSTICK){azGbaAffineFilter^=1;fprintf(stderr,"Affine filter: %s\n",azGbaAffineFilter?"bilinear":"nearest");}
            if(dual_panels&&((e.type==SDL_CONTROLLERBUTTONDOWN&&e.cbutton.button==SDL_CONTROLLER_BUTTON_RIGHTSTICK)||(e.type==SDL_KEYDOWN&&!e.key.repeat&&e.key.keysym.sym==SDLK_F4))){primary_panel^=1;azGbaSetPrimaryPanel(primary_panel);azGbaSoftwarePrimary(primary_panel);fprintf(stderr,"Primary panel: %s\n",primary_panel?"bottom":"top");}
        }
        unsigned k=keys(pad);if(quit||(k&12)==12)break;c->setKeys(c,k);
        double a=now();c->runFrame(c);azDkcCapture(c);azTraceTick();double b=now();
        if(raster_scale==1){
            mColor* scene=azGbaSoftwareScene();
            for(int y=0;y<160;++y)memcpy(scene+(240*primary_panel+40+y)*320+40,software_lcd+y*240,240*sizeof(mColor));
            glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,tex);
            glPixelStorei(GL_UNPACK_ALIGNMENT,2);
            glTexSubImage2D(GL_TEXTURE_2D,0,0,0,320,240*(1+dual_panels),GL_RGB,GL_UNSIGNED_SHORT_5_6_5,scene);
        }
        present(tex,w,scanout_vao,0);
        if(dual_panels){
            GLsync ready=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);glFlush();
            if(SDL_GL_MakeCurrent(second,second_ctx)){if(ready)glDeleteSync(ready);rc=1;break;}
            if(ready){glWaitSync(ready,0,GL_TIMEOUT_IGNORED);glDeleteSync(ready);}
            present(tex,second,second_vao,1);
            GLsync consumed=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);glFlush();
            if(SDL_GL_MakeCurrent(w,ctx)){if(consumed)glDeleteSync(consumed);rc=1;break;}
            if(consumed){glWaitSync(consumed,0,GL_TIMEOUT_IGNORED);glDeleteSync(consumed);}
        }
        double z=now();
        unsigned r=c->audioSampleRate(c);
        if(r!=rate){if(stream)SDL_FreeAudioStream(stream);stream=SDL_NewAudioStream(AUDIO_S16SYS,2,r,AUDIO_S16SYS,2,48000);rate=r;if(!stream){rc=1;break;}}
        int16_t buf[2048];size_t n;int bytes;
        while((n=mAudioBufferRead(c->getAudioBuffer(c),buf,1024))){if(SDL_AudioStreamPut(stream,buf,(int)n*4)<0){rc=1;break;}}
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
        deadline+=period;double t=now();if(deadline-t>0.001)SDL_Delay((Uint32)((deadline-t)*1000));if(t-deadline>period*3)deadline=t;
    }
done:
    azTraceStop();core=NULL;
    if(second_ctx&&second&&SDL_GL_MakeCurrent(second,second_ctx)==0&&second_vao)glDeleteVertexArrays(1,&second_vao);
    if(ctx&&w)SDL_GL_MakeCurrent(w,ctx);
    if(rc)fprintf(stderr,"T2mGBA exit %d: %s\n",rc,SDL_GetError());
    if(stream)SDL_FreeAudioStream(stream);if(audio)SDL_CloseAudioDevice(audio);if(pad)SDL_GameControllerClose(pad);
    if(init){if(loaded)c->unloadROM(c);if(config)mCoreConfigDeinit(&c->config);c->deinit(c);}else if(c)free(c);
    if(scanout_program)glDeleteProgram(scanout_program);if(scanout_vao)glDeleteVertexArrays(1,&scanout_vao);
    if(fbo)glDeleteFramebuffers(1,&fbo);if(tex)glDeleteTextures(1,&tex);
    if(second_ctx)SDL_GL_DeleteContext(second_ctx);if(second)SDL_DestroyWindow(second);
    if(ctx)SDL_GL_DeleteContext(ctx);if(w)SDL_DestroyWindow(w);SDL_Quit();return rc;
}
