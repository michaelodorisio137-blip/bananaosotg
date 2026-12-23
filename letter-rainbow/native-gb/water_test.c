#include "water.h"
#include <assert.h>
static struct water_ctx w;
static void pixel(int x,int y,uint8_t *p){glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);assert(glGetError()==GL_NO_ERROR);}
static void create_top(void){
 SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);
 SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);
 SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,0);SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,0);SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE,0);
 w.top=SDL_CreateWindow("water fixture",0,0,640,480,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);assert(w.top);
 w.topctx=SDL_GL_CreateContext(w.top);assert(w.topctx);w.program=water_program(water_fs);assert(w.program);
 water_texture(&w.frame,GL_NEAREST);glGenVertexArrays(1,&w.topvao);
}
static uint32_t rgb[640*480];
static void upload_mode(int mode){
 int wi=mode==144?160:mode==240?320:640,he=mode==144?144:mode==240?240:480;
 for(int y=0;y<he;y++)for(int x=0;x<wi;x++)rgb[y*wi+x]=y<he/2?0xffdc7844:0xff40dcb4;
 glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,w.frame);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,wi,he,0,GL_RGBA,GL_UNSIGNED_BYTE,rgb);
}
int main(int argc,char **argv){
 assert(argc==2&&hud_font_open(&w.font,argv[1]));
 struct hud_label *label=hud_label_get(&w.font,"MichaelGB Controls");assert(label&&w.font.count==1);
 assert(hud_label_get(&w.font,"MichaelGB Controls")==label&&w.font.count==1);
 unsigned red=0,green=0,blue=0,black=0,fractional=0;
 for(int i=0;i<label->w*label->h;i++){const uint8_t *p=label->rgba+i*4;if(p[3]>200){red+=p[0]>180&&p[1]<90&&p[2]<90;green+=p[1]>180&&p[0]<90&&p[2]<90;blue+=p[2]>180&&p[0]<90&&p[1]<90;} black+=p[3]>0&&p[0]==0&&p[1]==0&&p[2]==0;fractional+=p[3]>0&&p[3]<255;}
 assert(red&&green&&blue&&black&&fractional);
 struct hud_label *letters=hud_label_get(&w.font,"IIIIIII");assert(letters);unsigned seen=0;
 for(int y=0;y<letters->h;y++)for(int x=0;x<letters->w;x++){
   const uint8_t *p=letters->rgba+4*(y*letters->w+x);
   if(p[3]==255){unsigned c=(p[0]<<16)|(p[1]<<8)|p[2]; for(unsigned i=0;i<7;i++)if(c==hud_rainbow(i))seen|=1u<<i;}
 }assert(seen==127);
 uint8_t px[4]={22,57,100,143};hud_over(px,255,0,0,128);assert(px[3]>143&&px[0]>100&&px[1]<57&&px[2]<100);
 struct gb_layers layers=layers_default();
 assert(SDL_Init(SDL_INIT_VIDEO)==0);create_top();
 GLuint bottom=water_program(water_bottom_fs),vao=0;assert(bottom);glGenVertexArrays(1,&vao);
 uint8_t top[4],near[4],far[4],button[4],again[4],under[4];
 for(int mode=144;mode<=480;mode=mode==144?240:mode==240?480:481){
   upload_mode(mode);water_top_draw(&w,mode);pixel(320,400,top);assert(top[0]==220&&top[1]==120&&top[2]==68);
   pixel(320,80,top);assert(top[0]==64&&top[1]==220&&top[2]==180);
   if(mode==144){pixel(10,240,top);assert(top[0]==0&&top[1]==0&&top[2]==0);}
 }
 assert(water_slots_open(&w));upload_mode(240);water_top_draw(&w,240);
 /* Exercise the real top publish path. Worker not started yet: mark available for deterministic snapshot fixture. */
 SDL_AtomicSet(&w.running,1);w.shown=false;water_publish(&w,240,0,layers);assert(w.published==1);assert(SDL_AtomicGet(&w.slots[0].state)==WATER_READY);
 struct water_slot*s=&w.slots[0];glFinish();water_bottom_draw(bottom,vao,s);
 pixel(320,479,near);pixel(320,0,far);
 assert(near[1]>190&&near[0]<65&&near[2]>160);assert(far[0]<2&&far[1]<2&&far[2]<2); /* exact mirror & black bottom */
 pixel(320,239,far);assert(far[0]>20&&far[1]>20); /* bilinear softness at boundary */
 pixel(200,370,under);w.shown=true;w.last_activity=0;water_top_draw(&w,240);water_publish(&w,240,1,layers);assert(w.published==2);s=&w.slots[1];glFinish();
 water_bottom_draw(bottom,vao,s);pixel(200,370,button);assert(button[2]>button[0]&&button[0]<under[0]&&memcmp(button,under,4)!=0);
 water_bottom_draw(bottom,vao,s);pixel(200,370,again);assert(memcmp(button,again,4)==0);
 assert(w.ui[(16*640+16)*4+3]==0);assert(w.ui[((16+26)*640+30)*4+3]>0);
 water_top_draw(&w,240);water_publish(&w,240,2,layers);assert(w.published==3);
 /* No slot free: no capture or waiting, regardless of bottom delay. */
 Uint64 before=SDL_GetTicks64();for(int i=0;i<1000;i++)water_publish(&w,240,3,layers);
 assert(w.skipped==1000&&w.published==3&&SDL_GetTicks64()-before<100);
 for(int i=0;i<WATER_SLOTS;i++){glDeleteSync(w.slots[i].fence);w.slots[i].fence=NULL;SDL_AtomicSet(&w.slots[i].state,WATER_FREE);}
 for(int i=0;i<26;i++)assert(memcmp(lower_glyphs[i],glyphs[i],7)!=0);
 w.shown=true;w.last_activity=100;assert(water_visible(&w,5099));assert(!water_visible(&w,5100));
 w.bottom=(SDL_Window*)1;int mode=240;bool run=true;water_touch(&w,50,100,11000,&mode,&run,&layers);assert(!w.shown);water_touch(&w,50,100,11100,&mode,&run,&layers);assert(w.shown&&w.last_activity==11100);water_touch(&w,50,100,11200,&mode,&run,&layers);assert(mode==144&&w.last_activity==11200);assert(water_visible(&w,16199));assert(!water_visible(&w,16200));water_touch(&w,50,100,16300,&mode,&run,&layers);assert(!w.shown);water_touch(&w,50,100,16700,&mode,&run,&layers);assert(!w.shown);water_touch(&w,50,100,16800,&mode,&run,&layers);assert(w.shown&&run&&mode==144);water_touch(&w,50,250,16850,&mode,&run,&layers);assert(layers.state[LAYER_BG]==LAYER_OFF);assert(layers.state[LAYER_WIN]==LAYER_EXTEND);water_touch(&w,450,180,16900,&mode,&run,&layers);assert(!run);w.bottom=NULL;
 glDeleteProgram(bottom);glDeleteVertexArrays(1,&vao);
 SDL_AtomicSet(&w.running,0);
 SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,1);
 w.bottom=SDL_CreateWindow("worker fixture",0,0,640,480,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);assert(w.bottom);
 w.bottomctx=SDL_GL_CreateContext(w.bottom);assert(w.bottomctx);
 SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,0);assert(!SDL_GL_MakeCurrent(w.top,w.topctx));
 w.thread=SDL_CreateThread(water_worker,"worker fixture",&w);assert(w.thread);
 before=SDL_GetTicks64();while(!SDL_AtomicGet(&w.running)&&SDL_GetTicks64()-before<2000)SDL_Delay(1);assert(SDL_AtomicGet(&w.running));
 w.width=0;for(int i=0;i<12;i++){assert(water_present(&w,rgb,320,240,240,layers));SDL_Delay(10);}
 before=SDL_GetTicks64();while(SDL_AtomicGet(&w.presented)==0&&SDL_GetTicks64()-before<2000)SDL_Delay(1);
 assert(SDL_AtomicGet(&w.presented)>0&&!SDL_AtomicGet(&w.failed));
 water_close(&w);SDL_Quit();puts("PASS: sharp original modes, GPU snapshot/cadence, black fade, static HUD, touch/timer, nonblocking occupied slots, real shared-context worker");return 0;
}

