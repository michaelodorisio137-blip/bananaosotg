/* GameMan shared GLES3 top/bottom scanout. No readback and one guest upload. */
#ifndef GAMEMAN_WATER_H
#define GAMEMAN_WATER_H
#include <GLES3/gl3.h>
#include <math.h>
#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>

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
static const unsigned char lower_glyphs[26][7]={
 {0,0,14,1,15,17,15},
 {16,16,22,25,17,17,30},
 {0,0,14,17,16,17,14},
 {1,1,13,19,17,17,15},
 {0,0,14,17,31,16,14},
 {6,9,8,28,8,8,8},
 {0,0,15,17,15,1,14},
 {16,16,22,25,17,17,17},
 {4,0,12,4,4,4,14},
 {2,0,6,2,2,18,12},
 {16,16,18,20,24,20,18},
 {12,4,4,4,4,4,14},
 {0,0,26,21,21,17,17},
 {0,0,22,25,17,17,17},
 {0,0,14,17,17,17,14},
 {0,0,30,17,30,16,16},
 {0,0,15,17,15,1,1},
 {0,0,22,25,16,16,16},
 {0,0,15,16,14,1,30},
 {8,8,28,8,8,9,6},
 {0,0,17,17,17,19,13},
 {0,0,17,17,17,10,4},
 {0,0,17,17,21,21,10},
 {0,0,17,10,4,10,17},
 {0,0,17,17,15,1,14},
 {0,0,31,2,4,8,31}
};
static const char* water_vs="#version 300 es\n"
"void main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));gl_Position=vec4(p*2.-1.,0,1);}";
static const char* water_fs="#version 300 es\n"
"precision highp float;precision highp int;uniform sampler2D frame,hud;uniform int mode,mirror,overlay;uniform float tm;uniform vec4 waves[4];out vec4 color;\n"
"vec3 sourceAt(vec2 p){if(any(lessThan(p,vec2(0)))||any(greaterThanEqual(p,vec2(640,480))))return vec3(0);"
"ivec2 q;if(mode==144){if(p.x<80.||p.x>=560.||p.y<24.||p.y>=456.)return vec3(0);q=ivec2(floor((p-vec2(80,24))/3.));}"
"else if(mode==240)q=ivec2(floor(p/2.));else q=ivec2(floor(p));return texelFetch(frame,q,0).bgr;}\n"
"void main(){vec2 top=vec2(gl_FragCoord.x,480.-gl_FragCoord.y);vec2 p=top;"
"if(mirror!=0){p.x+=sin(p.y*.024+tm)*1.2;for(int i=0;i<4;i++){vec2 d=p-waves[i].xy;float r=length(d),t=waves[i].z;if(t>=0.&&t<1.2){float a=r-235.*t;p+=d/max(r,1.)*sin(a*.19)*exp(-abs(a)*.035)*(1.2-t)*8.;}}"
"p=clamp(vec2(p.x,480.-p.y),vec2(.5),vec2(639.5,479.5));"
"vec3 c=sourceAt(p)*.40+(sourceAt(clamp(p+vec2(6,0),vec2(.5),vec2(639.5,479.5)))+sourceAt(clamp(p+vec2(-6,0),vec2(.5),vec2(639.5,479.5)))+sourceAt(clamp(p+vec2(0,6),vec2(.5),vec2(639.5,479.5)))+sourceAt(clamp(p+vec2(0,-6),vec2(.5),vec2(639.5,479.5))))*.15;"
"c*=mix(.74,.96,smoothstep(0.,1.,gl_FragCoord.y/480.))*vec3(.96,.995,1.02);"
"if(overlay!=0){vec4 o=texelFetch(hud,ivec2(top),0);c=mix(c,o.rgb,o.a);}color=vec4(c,1);}"
"else color=vec4(sourceAt(top),1);}";
struct water_wave{float x,y;uint64_t when;bool active;};
struct water_ctx{SDL_Window *top,*bottom;SDL_GLContext topctx,bottomctx;GLuint program,frame,hud,topvao,bottomvao;GLsync bottom_done;int width,height,mode;bool shown;uint64_t last_activity,last_tap;bool tapped;unsigned wave_idx;struct water_wave waves[4];uint8_t ui[640*480*4];};
static GLuint water_compile(GLenum type,const char* src){GLuint s=glCreateShader(type);glShaderSource(s,1,&src,NULL);glCompileShader(s);GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);if(!ok){char buf[2048];glGetShaderInfoLog(s,sizeof(buf),NULL,buf);fprintf(stderr,"GameMan shader %s\n",buf);glDeleteShader(s);return 0;}return s;}
static GLuint water_program(void){GLuint v=water_compile(GL_VERTEX_SHADER,water_vs),f=water_compile(GL_FRAGMENT_SHADER,water_fs);if(!v||!f){if(v)glDeleteShader(v);if(f)glDeleteShader(f);return 0;}GLuint p=glCreateProgram();glAttachShader(p,v);glAttachShader(p,f);glLinkProgram(p);glDeleteShader(v);glDeleteShader(f);GLint ok;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(p);return 0;}return p;}
static void water_rect(struct water_ctx *w,int x,int y,int a,int b,uint8_t r,uint8_t g,uint8_t blue,uint8_t alpha){
 for(int yy=y;yy<y+b;yy++)for(int xx=x;xx<x+a;xx++)if(xx>=0&&xx<640&&yy>=0&&yy<480){uint8_t* p=w->ui+4*(yy*640+xx);p[0]=r;p[1]=g;p[2]=blue;p[3]=alpha;}}
static void water_round(struct water_ctx*w,int x,int y,int a,int b,int rad,uint8_t r,uint8_t g,uint8_t blue,uint8_t alpha){
 for(int yy=0;yy<b;++yy){int edge=yy<rad?rad-1-yy:(yy>=b-rad?yy-(b-rad):0);int inset= rad-(int)sqrt((double)(rad*rad-edge*edge));water_rect(w,x+inset,y+yy,a-2*inset,1,r,g,blue,alpha);}}
static const unsigned char* water_glyph(unsigned char c){
 if(c>='a'&&c<='z') return lower_glyphs[c-'a'];if(c>='A'&&c<='Z')return glyphs[c-'A'];if(c>='0'&&c<='9')return glyphs[26+c-'0'];return NULL;}
static void water_label(struct water_ctx*w,int x,int y,const char*s){
 for(;*s;s++,x+=12){const unsigned char *bits=water_glyph((unsigned char)*s);if(!bits)continue;for(int pass=0;pass<3;pass++)for(int row=0;row<7;row++)for(int col=0;col<5;col++)if(bits[row]&(16>>col)){int xx=x+2*col,yy=y+2*row;if(pass==0)water_rect(w,xx+2,yy+2,3,3,0,0,0,150);else if(pass==1)water_rect(w,xx-1,yy-1,4,4,4,8,14,230);else{float p=xx*.014f;water_rect(w,xx,yy,2,2,(uint8_t)(255*(.70+.30*cosf(p))),(uint8_t)(255*(.70+.30*cosf(p+2.0944f))),(uint8_t)(255*(.70+.30*cosf(p+4.1888f))),255);}}}}
static void water_button(struct water_ctx*w,int x,int y,int a,const char* text,bool active){
 water_round(w,x+2,y+3,a,52,9,0,0,0,115);water_round(w,x,y,a,52,9,6,15,29,235);
 water_round(w,x+2,y+2,a-4,48,7,active?38:22,active?92:57,active?148:100,active?175:143);
 water_label(w,x+10,y+19,text);}
static void water_menu(struct water_ctx*w,int mode){memset(w->ui,0,sizeof(w->ui));water_button(w,16,16,608,"MichaelGB Controls",false);
 water_button(w,16,86,196,"144p",mode==144);water_button(w,222,86,196,"240p",mode==240);water_button(w,428,86,196,"480p",mode==480);
 water_button(w,16,158,298,"Close menu",false);water_button(w,326,158,298,"Save and exit",false);}
static uint64_t water_ms(void){return SDL_GetTicks64();}
static bool water_visible(struct water_ctx*w,uint64_t now){if(w->shown&&now-w->last_activity>=10000)w->shown=false;return w->shown;}
static void water_touch(struct water_ctx*w,int x,int y,uint64_t now,int*mode,bool*run){
 if(!w->bottom)return;struct water_wave* v=&w->waves[w->wave_idx++%4];*v=(struct water_wave){(float)x,(float)y,now,true};
 if(!water_visible(w,now)){if(w->tapped&&now-w->last_tap<=350){w->shown=true;w->last_activity=now;w->tapped=false;}else{w->last_tap=now;w->tapped=true;}return;}
 w->last_activity=now;if(y>=86&&y<138){if(x>=16&&x<212)*mode=144;else if(x>=222&&x<418)*mode=240;else if(x>=428&&x<624)*mode=480;}
 if(y>=158&&y<210){if(x>=16&&x<314)w->shown=false;else if(x>=326&&x<624)*run=false;}}
static void water_texture(GLuint* t){glGenTextures(1,t);glBindTexture(GL_TEXTURE_2D,*t);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);}
static void water_drop_bottom(struct water_ctx*w){if(w->bottomctx){SDL_GL_DeleteContext(w->bottomctx);w->bottomctx=NULL;}if(w->bottom){SDL_DestroyWindow(w->bottom);w->bottom=NULL;}w->shown=false;if(w->topctx)SDL_GL_MakeCurrent(w->top,w->topctx);}
static void water_close(struct water_ctx*w){if(w->topctx){SDL_GL_MakeCurrent(w->top,w->topctx);if(w->bottom_done)glDeleteSync(w->bottom_done);if(w->frame)glDeleteTextures(1,&w->frame);if(w->hud)glDeleteTextures(1,&w->hud);if(w->topvao)glDeleteVertexArrays(1,&w->topvao);if(w->program)glDeleteProgram(w->program);}water_drop_bottom(w);if(w->topctx)SDL_GL_DeleteContext(w->topctx);if(w->top)SDL_DestroyWindow(w->top);memset(w,0,sizeof(*w));}
static bool water_open(struct water_ctx*w,int display){
 SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);
 SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,0);SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE,0);SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,0);
 w->top=SDL_CreateWindow("GameMan",SDL_WINDOWPOS_CENTERED_DISPLAY(display),SDL_WINDOWPOS_CENTERED_DISPLAY(display),640,480,SDL_WINDOW_OPENGL|SDL_WINDOW_FULLSCREEN);
 if(!w->top||!(w->topctx=SDL_GL_CreateContext(w->top)))goto fail;int x,y;SDL_GL_GetDrawableSize(w->top,&x,&y);if(x!=640||y!=480)goto fail;SDL_GL_SetSwapInterval(0);
 if(!(w->program=water_program()))goto fail;water_texture(&w->frame);water_texture(&w->hud);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,640,480,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);glGenVertexArrays(1,&w->topvao);
 if(SDL_GetNumVideoDisplays()>1){int other=display==0?1:0;SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,1);
 w->bottom=SDL_CreateWindow("GameMan Controls",SDL_WINDOWPOS_CENTERED_DISPLAY(other),SDL_WINDOWPOS_CENTERED_DISPLAY(other),640,480,SDL_WINDOW_OPENGL|SDL_WINDOW_FULLSCREEN);
 if(w->bottom)w->bottomctx=SDL_GL_CreateContext(w->bottom);if(w->bottomctx){SDL_GL_GetDrawableSize(w->bottom,&x,&y);if(x!=640||y!=480)water_drop_bottom(w);else{SDL_GL_SetSwapInterval(0);glGenVertexArrays(1,&w->bottomvao);w->shown=true;w->last_activity=water_ms();}}
 else water_drop_bottom(w);SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,0);if(SDL_GL_MakeCurrent(w->top,w->topctx))goto fail;}
 if(!w->bottom||!w->bottomctx)goto fail;
 return true;
 fail:water_close(w);return false;}
static void water_draw(struct water_ctx*w,bool mirror,bool overlay,int mode,uint64_t now){glViewport(0,0,640,480);glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);glUseProgram(w->program);glBindVertexArray(mirror?w->bottomvao:w->topvao);
 glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,w->frame);glUniform1i(glGetUniformLocation(w->program,"frame"),0);glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,w->hud);glUniform1i(glGetUniformLocation(w->program,"hud"),1);
 glUniform1i(glGetUniformLocation(w->program,"mode"),mode);glUniform1i(glGetUniformLocation(w->program,"mirror"),mirror);glUniform1i(glGetUniformLocation(w->program,"overlay"),overlay);
 if(mirror){float a[16];for(unsigned i=0;i<4;i++){struct water_wave*v=&w->waves[i];a[4*i]=v->x;a[4*i+1]=v->y;a[4*i+2]=v->active?(now-v->when)/1000.f:-1;a[4*i+3]=0;}glUniform4fv(glGetUniformLocation(w->program,"waves"),4,a);glUniform1f(glGetUniformLocation(w->program,"tm"),(float)fmod(now*.0017,6.283185307));}
 glDrawArrays(GL_TRIANGLES,0,3);}
static bool water_present(struct water_ctx*w,const uint32_t*data,int width,int height,int mode){
 uint64_t now=water_ms();if(w->bottom_done){glWaitSync(w->bottom_done,0,GL_TIMEOUT_IGNORED);glDeleteSync(w->bottom_done);w->bottom_done=NULL;}
 glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,w->frame);
 if(w->width!=width||w->height!=height){glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,data);w->width=width;w->height=height;}
 else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,data);
 if(w->bottom&&w->mode!=mode){water_menu(w,mode);glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,w->hud);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,640,480,GL_RGBA,GL_UNSIGNED_BYTE,w->ui);w->mode=mode;}
 water_draw(w,false,false,mode,now);GLsync top_ready=NULL;if(w->bottom){top_ready=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);glFlush();}
 SDL_GL_SwapWindow(w->top);if(w->bottom&&!top_ready)water_drop_bottom(w);if(w->bottom){if(SDL_GL_MakeCurrent(w->bottom,w->bottomctx)){if(top_ready)glDeleteSync(top_ready);water_drop_bottom(w);}
 else{glWaitSync(top_ready,0,GL_TIMEOUT_IGNORED);glDeleteSync(top_ready);water_draw(w,true,water_visible(w,now),mode,now);w->bottom_done=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);glFlush();SDL_GL_SwapWindow(w->bottom);if(!w->bottom_done){glFinish();water_drop_bottom(w);}if(SDL_GL_MakeCurrent(w->top,w->topctx))return false;}}
 return true;}
#endif
