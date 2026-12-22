/* AzeezOS GB/GBC native frontend; SameBoy is the emulation engine.
 * Display modes do not change emulated CPU/PPU timing. */
#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "Core/gb.h"
#include "water.h"
#include "exterior.h"
#include "layer_profile.h"
unsigned azgb_hide_flags;
static struct gb_layers layers;
static struct water_ctx water;

enum { NW=160, NH=144, CW=320, CH=240, PW=640, PH=480, IX=80, IY=48 };
static uint32_t lcd[NW*NH], scene[CW*CH], panel[PW*PH];
static uint32_t exterior[CH][CW], backdrop[NH];
static bool valid[NH];
static bool top_valid,bottom_valid;
static uint8_t first_scy,last_scy,first_scx,last_scx,first_lcdc,last_lcdc;
static SDL_AudioDeviceID audio;
static int16_t samples[8192];
static size_t nsamples;
static const char *bootdir;
static bool boot_failed;

/* Physical Game Boy Camera: hardware already applies the game's exposure and
 * threshold matrix. Return its exact tile bytes, never dither them twice. */
static const char *camera_dir;
static uint8_t camera_tiles[0xe00];
static bool camera_pending, camera_error;
static uint64_t camera_deadline;
static bool camera_path(char *out,size_t n,const char *name) {
    int rc=snprintf(out,n,"%s/%s",camera_dir,name);
    return rc>=0&&(size_t)rc<n;
}
bool azgb_camera_tile(GB_gameboy_t *gb,uint16_t addr,uint8_t *out) {
    (void)gb;
    if(!camera_dir||addr>=sizeof camera_tiles)return false;
    *out=camera_tiles[addr];return true;
}
static void camera_request(GB_gameboy_t *gb) {
    char request[4096],staged[4096];
    if(camera_pending||!camera_path(request,sizeof request,"request")||
       !camera_path(staged,sizeof staged,"request.new")){camera_error=true;return;}
    FILE *f=fopen(staged,"wb");
    if(!f){camera_error=true;return;}
    bool ok=fwrite(gb->camera_registers,1,0x36,f)==0x36;
    if(fclose(f))ok=false;
    if(!ok||rename(staged,request)){camera_error=true;return;}
    camera_pending=true;camera_deadline=SDL_GetTicks64()+30000;
}
static void camera_poll(GB_gameboy_t *gb) {
    if(!camera_dir)return;
    char path[4096];
    if(!camera_path(path,sizeof path,"error")){camera_error=true;return;}
    FILE *f=fopen(path,"rb");
    if(f){fclose(f);camera_error=true;return;}
    if(!camera_pending)return;
    if(!camera_path(path,sizeof path,"response")){camera_error=true;return;}
    f=fopen(path,"rb");
    if(f) {
        bool ok=fread(camera_tiles,1,sizeof camera_tiles,f)==sizeof camera_tiles&&fgetc(f)==EOF;
        fclose(f);remove(path);
        if(!ok){camera_error=true;return;}
        camera_pending=false;GB_camera_updated(gb);
    } else if(SDL_GetTicks64()>=camera_deadline) camera_error=true;
}

static uint32_t rgb(GB_gameboy_t *gb,uint8_t r,uint8_t g,uint8_t b) {
    (void)gb; return 0xff000000u | ((uint32_t)r<<16) | ((uint32_t)g<<8) | b;
}
static void sample(GB_gameboy_t *gb,GB_sample_t *s) {
    (void)gb;
    if(nsamples+2<=sizeof samples/sizeof *samples) {
        samples[nsamples++]=s->left; samples[nsamples++]=s->right;
    }
}
static void boot(GB_gameboy_t *gb,GB_boot_rom_t type) {
    const char *name=type==GB_BOOT_ROM_DMG?"dmg_boot.bin":"cgb_boot.bin";
    char p[4096];
    if(snprintf(p,sizeof p,"%s/%s",bootdir,name)>=(int)sizeof p || GB_load_boot_rom(gb,p)) {
        fprintf(stderr,"Cannot load boot ROM: %s\n",name); boot_failed=true;
    }
}
/* Boundary snapshot is read-only. The native LCD is always the core's
 * exact framebuffer; extended rows are drawn solely from live VRAM/OAM. */
void azgb_capture_line(GB_gameboy_t *gb,unsigned y) {
    if(y>=NH || !gb->vram || !(gb->io_registers[GB_IO_LCDC]&GB_LCDC_ENABLE)) return;
    backdrop[y]=azgb_backdrop(gb).rgb;
    azgb_exterior_row(gb,layers,y,y,exterior[IY+y]);
    valid[y]=true;
    if(y==0) {
        first_scx=gb->io_registers[GB_IO_SCX]; first_scy=gb->io_registers[GB_IO_SCY];
        first_lcdc=gb->io_registers[GB_IO_LCDC];
        top_valid=true;
        for(int yy=0;yy<IY;yy++) azgb_exterior_row(gb,layers,yy-IY,0,exterior[yy]);
    }
    if(y==NH-1) {
        last_scx=gb->io_registers[GB_IO_SCX]; last_scy=gb->io_registers[GB_IO_SCY];
        last_lcdc=gb->io_registers[GB_IO_LCDC];
        bottom_valid=true;
        for(int yy=0;yy<IY;yy++) azgb_exterior_row(gb,layers,NH+yy,NH-1,exterior[IY+NH+yy]);
    }
}
static void compose(void) {
    bool vertical=top_valid&&bottom_valid&&first_scx==last_scx&&first_scy==last_scy&&first_lcdc==last_lcdc;
    for(int y=0;y<CH;y++) {
        int ly=y-IY, sy=ly<0?0:ly>=NH?NH-1:ly;
        uint32_t fill=valid[sy]?backdrop[sy]:0xff000000;
        if(ly>=0&&ly<NH) {
            if(valid[ly]) {
                memcpy(scene+y*CW,exterior[y],IX*sizeof(uint32_t));
                memcpy(scene+y*CW+IX+NW,exterior[y]+IX+NW,IX*sizeof(uint32_t));
            } else {
                for(int x=0;x<IX;x++)scene[y*CW+x]=scene[y*CW+IX+NW+x]=fill;
            }
            memcpy(scene+y*CW+IX,lcd+ly*NW,NW*sizeof(uint32_t));
        } else if(vertical) memcpy(scene+y*CW,exterior[y],CW*sizeof(uint32_t));
        else for(int x=0;x<CW;x++)scene[y*CW+x]=fill;
    }
}
static void draw480(void) {
    for(int y=0;y<CH;y++) for(int x=0;x<CW;x++) {
        uint32_t p=scene[y*CW+x];
        panel[(2*y)*PW+2*x]=panel[(2*y)*PW+2*x+1]=p;
        panel[(2*y+1)*PW+2*x]=panel[(2*y+1)*PW+2*x+1]=p;
    }
}
static void keys(GB_gameboy_t *gb,SDL_GameController *pad) {
    const Uint8 *k=SDL_GetKeyboardState(NULL);
#define SET(g,s,b) GB_set_key_state(gb,GB_KEY_##g,k[SDL_SCANCODE_##s] || (pad && SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_##b)))
    SET(RIGHT,RIGHT,DPAD_RIGHT); SET(LEFT,LEFT,DPAD_LEFT); SET(UP,UP,DPAD_UP); SET(DOWN,DOWN,DPAD_DOWN);
    SET(A,X,B); SET(B,Z,A); SET(START,RETURN,START); SET(SELECT,BACKSPACE,BACK);
#undef SET
}
int main(int argc,char **argv) {
    if(argc<2) { fprintf(stderr,"Usage: gameman ROM [144|240|480] [boot-dir] [save-path]\n"); return 2; }
    int mode=argc>2?atoi(argv[2]):240;
    if(mode!=144&&mode!=240&&mode!=480) return 2;
    FILE *f=fopen(argv[1],"rb"); if(!f) {perror(argv[1]);return 1;}
    if(fseek(f,0x143,SEEK_SET)) {fclose(f);return 1;}
    int flag=fgetc(f); if(flag==EOF){fclose(f);return 1;}
    char layer_key[128];bool keyed=profile_key(f,layer_key);fclose(f);
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_AUDIO|SDL_INIT_GAMECONTROLLER)) {fprintf(stderr,"%s\n",SDL_GetError());return 1;}
    char *base=SDL_GetBasePath();
    bootdir=argc>3?argv[3]:(base?base:".");
    char save[4096];
    if(argc>4) {if(snprintf(save,sizeof save,"%s",argv[4])>=(int)sizeof save)return 1;}
    else if(snprintf(save,sizeof save,"%s.azgb.sav",argv[1])>=(int)sizeof save)return 1;
    layers=layers_default();
    char layer_path[4096];bool profile=keyed&&profile_path(save,layer_key,layer_path);
    if(profile)profile_load(layer_path,&layers);
    azgb_hide_flags=layers_hidden(layers);
    GB_gameboy_t gb;
    GB_init(&gb,(flag&0x80)?GB_MODEL_CGB_E:GB_MODEL_DMG_B);
    GB_set_boot_rom_load_callback(&gb,boot);
    if(GB_load_rom(&gb,argv[1])) {fprintf(stderr,"ROM load failed\n");return 1;}
    GB_reset(&gb); if(boot_failed)return 1;
    GB_set_pixels_output(&gb,lcd); GB_set_rgb_encode_callback(&gb,rgb);
    GB_load_battery(&gb,save);
    camera_dir=getenv("AZ_GB_CAMERA_DIR");
    if(camera_dir) {
        if(gb.mbc_ram && gb.mbc_ram_size>=0xf00)memcpy(camera_tiles,gb.mbc_ram+0x100,sizeof camera_tiles);
        GB_set_camera_update_request_callback(&gb,camera_request);
    }
    GB_set_sample_rate(&gb,48000); GB_apu_set_sample_callback(&gb,sample);
    SDL_AudioSpec want={0},have={0}; want.freq=48000;want.format=AUDIO_S16SYS;want.channels=2;want.samples=1024;
    audio=SDL_OpenAudioDevice(NULL,0,&want,&have,0); if(audio)SDL_PauseAudioDevice(audio,0);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY,"0");
    int display=0;
    const char *top=getenv("BANANA_TOP"); if(!top)top="DSI-2";
    const char *index=getenv("GAMEMAN_DISPLAY");
    if(index) { int n=atoi(index); if(n>=0&&n<SDL_GetNumVideoDisplays())display=n; }
    else for(int i=0;i<SDL_GetNumVideoDisplays();i++) {
        const char *name=SDL_GetDisplayName(i);
        if(name&&strstr(name,top)){display=i;break;}
    }
    /* Only the scoped launcher with the tested private SDL may enable the
     * two-window KMSDRM worker; stock SDL's shared DRM event wait is unsafe. */
    const char *safe_dual=getenv("MIKEOS_SAFE_DUAL_SDL");
    bool use_water=safe_dual&&!strcmp(safe_dual,"1")&&water_open(&water,display);
    SDL_Window *w=NULL;SDL_Renderer *r=NULL;SDL_Texture *t144=NULL,*t240=NULL,*t480=NULL;
    if(!use_water){
        fprintf(stderr,"GameMan private dual-display SDL unavailable or GLES3 init failed; keeping original SDL renderer: %s\n",SDL_GetError());
    w=SDL_CreateWindow("GameMan",SDL_WINDOWPOS_CENTERED_DISPLAY(display),SDL_WINDOWPOS_CENTERED_DISPLAY(display),PW,PH,SDL_WINDOW_FULLSCREEN);
    if(!w){fprintf(stderr,"%s\n",SDL_GetError());return 1;}
    r=SDL_CreateRenderer(w,-1,SDL_RENDERER_ACCELERATED);
    if(!r)r=SDL_CreateRenderer(w,-1,SDL_RENDERER_SOFTWARE);
    if(!r){fprintf(stderr,"%s\n",SDL_GetError());return 1;}
    int rw,rh; SDL_GetRendererOutputSize(r,&rw,&rh);
    if(rw!=PW||rh!=PH){fprintf(stderr,"Expected exact 640x480 output, got %dx%d\n",rw,rh);return 1;}
    t144=SDL_CreateTexture(r,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,NW,NH);
    t240=SDL_CreateTexture(r,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,CW,CH);
    t480=SDL_CreateTexture(r,SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,PW,PH);
    if(!t144||!t240||!t480)return 1;
    }
    SDL_GameController *pad=NULL;
    for(int i=0;i<SDL_NumJoysticks();i++)if(SDL_IsGameController(i)){pad=SDL_GameControllerOpen(i);if(pad)break;}
    bool run=true; uint64_t freq=SDL_GetPerformanceFrequency();
    double next=SDL_GetPerformanceCounter(), step=freq/GB_get_usual_frame_rate(&gb);
    while(run) {
        unsigned old_layers=layers_signature(layers);
        SDL_Event e; while(SDL_PollEvent(&e)) {
            if(e.type==SDL_QUIT)run=false;
            if(use_water&&water.bottom){
                Uint32 wid=SDL_GetWindowID(water.bottom);
                if(e.type==SDL_FINGERDOWN&&(e.tfinger.windowID==wid||(!e.tfinger.windowID&&SDL_GetMouseFocus()==water.bottom)))
                    water_touch(&water,(int)(e.tfinger.x*640),(int)(e.tfinger.y*480),water_ms(),&mode,&run,&layers);
                if(e.type==SDL_MOUSEBUTTONDOWN&&e.button.which!=SDL_TOUCH_MOUSEID&&e.button.windowID==wid&&e.button.button==SDL_BUTTON_LEFT)
                    water_touch(&water,e.button.x,e.button.y,water_ms(),&mode,&run,&layers);
            }
            if(e.type==SDL_KEYDOWN&&!e.key.repeat) {
                if(e.key.keysym.sym==SDLK_ESCAPE)run=false;
                if(e.key.keysym.sym==SDLK_F1)mode=144;
                if(e.key.keysym.sym==SDLK_F2)mode=240;
                if(e.key.keysym.sym==SDLK_F3)mode=480;
                if(e.key.keysym.sym>=SDLK_F4&&e.key.keysym.sym<=SDLK_F6)
                    layers_cycle(&layers,e.key.keysym.sym-SDLK_F4);
            }
            if(e.type==SDL_CONTROLLERBUTTONDOWN&&pad&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_START)&&SDL_GameControllerGetButton(pad,SDL_CONTROLLER_BUTTON_BACK))run=false;
            if(e.type==SDL_CONTROLLERBUTTONDOWN&&e.cbutton.button==SDL_CONTROLLER_BUTTON_RIGHTSTICK)
                mode=mode==144?240:mode==240?480:144;
        }
        if(old_layers!=layers_signature(layers)){
            azgb_hide_flags=layers_hidden(layers);
            if(!profile||!profile_save(layer_path,layers))fprintf(stderr,"MichaelGB layer profile could not be saved\n");
        }
        if(!run)break;
        keys(&gb,pad); memset(valid,0,sizeof valid);top_valid=bottom_valid=false; nsamples=0;
        camera_poll(&gb);
        if(camera_error){fprintf(stderr,"Physical camera disconnected or capture failed\n");break;}
        GB_run_frame(&gb);
        if(audio&&nsamples) {
            if(SDL_GetQueuedAudioSize(audio)>48000*4/5)SDL_ClearQueuedAudio(audio);
            SDL_QueueAudio(audio,samples,(Uint32)(nsamples*sizeof *samples));
        }
        if(use_water){
            const uint32_t *pixels=lcd;int width=NW,height=NH;
            if(mode!=144){compose();pixels=scene;width=CW;height=CH;if(mode==480){draw480();pixels=panel;width=PW;height=PH;}}
            if(!water_present(&water,pixels,width,height,mode,layers)){fprintf(stderr,"GameMan top GLES context lost\n");run=false;break;}
        }else{
        SDL_SetRenderDrawColor(r,0,0,0,255);SDL_RenderClear(r);
        if(mode==144) {
            SDL_Rect d={80,24,480,432};
            SDL_UpdateTexture(t144,NULL,lcd,NW*4);SDL_RenderCopy(r,t144,NULL,&d);
        } else {
            compose();
            if(mode==240){SDL_UpdateTexture(t240,NULL,scene,CW*4);SDL_RenderCopy(r,t240,NULL,NULL);}
            else{draw480();SDL_UpdateTexture(t480,NULL,panel,PW*4);SDL_RenderCopy(r,t480,NULL,NULL);}
        }
        SDL_RenderPresent(r);
        }
        next+=step;
        double now=SDL_GetPerformanceCounter();
        if(next>now)SDL_Delay((Uint32)((next-now)*1000/freq));
        else if(now-next>step*4)next=now;
    }
    int exit_code=camera_error?1:0;
    if(GB_save_battery_size(&gb)>0 && GB_save_battery(&gb,save)){fprintf(stderr,"Battery save failed: %s\n",save);exit_code=1;}
    if(pad)SDL_GameControllerClose(pad);if(audio)SDL_CloseAudioDevice(audio);
    if(use_water)water_close(&water);else{SDL_DestroyTexture(t144);SDL_DestroyTexture(t240);SDL_DestroyTexture(t480);SDL_DestroyRenderer(r);SDL_DestroyWindow(w);}
    GB_free(&gb);SDL_free(base);SDL_Quit();return exit_code;
}

