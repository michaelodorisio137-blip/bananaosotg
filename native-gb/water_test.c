#include "water.h"
#include <assert.h>
static struct water_ctx w;
static void pixel(int x,int y,uint8_t *p){glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);}
int main(void){
 assert(SDL_Init(SDL_INIT_VIDEO)==0);
 SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);
 SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);
 w.top=SDL_CreateWindow("water fixture",0,0,640,480,SDL_WINDOW_OPENGL|SDL_WINDOW_HIDDEN);
 assert(w.top);w.topctx=SDL_GL_CreateContext(w.top);assert(w.topctx);w.program=water_program();assert(w.program);
 water_texture(&w.frame);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,320,240,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 static uint8_t rgb[320*240*4];for(int i=0;i<320*240;i++){rgb[4*i]=68;rgb[4*i+1]=120;rgb[4*i+2]=220;rgb[4*i+3]=255;}glTexSubImage2D(GL_TEXTURE_2D,0,0,0,320,240,GL_RGBA,GL_UNSIGNED_BYTE,rgb);
 water_texture(&w.hud);water_menu(&w,240);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,640,480,0,GL_RGBA,GL_UNSIGNED_BYTE,w.ui);
 glGenVertexArrays(1,&w.topvao);w.bottomvao=w.topvao;
 uint8_t top[4],near[4],far[4],again[4],button[4],under[4];
 water_draw(&w,false,false,240,0);pixel(320,200,top);assert(top[0]==220&&top[1]==120&&top[2]==68);
 water_draw(&w,true,false,240,0);pixel(320,460,near);pixel(320,20,far);assert(near[0]>far[0]+20&&near[0]<top[0]);
 pixel(200,370,under);water_draw(&w,true,true,240,0);pixel(200,370,button);assert(button[2]>under[2]&&button[0]<under[0]);
 water_draw(&w,true,true,240,500);pixel(200,370,again);assert(memcmp(button,again,4)==0);
 assert(w.ui[(16*640+16)*4+3]==0);assert(w.ui[((16+26)*640+30)*4+3]>0);
 for(int i=0;i<26;i++)assert(memcmp(lower_glyphs[i],glyphs[i],7)!=0);
 w.shown=true;w.last_activity=100;assert(water_visible(&w,10099));assert(!water_visible(&w,10100));
 w.bottom=(SDL_Window*)1;int mode=240;bool run=true;water_touch(&w,50,100,11000,&mode,&run);assert(!w.shown);water_touch(&w,50,100,11100,&mode,&run);assert(w.shown);water_touch(&w,50,100,11200,&mode,&run);assert(mode==144);water_touch(&w,450,180,11300,&mode,&run);assert(!run);
 w.bottom=NULL;water_close(&w);SDL_Quit();puts("PASS: same-frame GLES top, water depth, static UI, timer and touch control");return 0;
}
