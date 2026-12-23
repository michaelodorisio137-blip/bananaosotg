/* GameMan shared GLES3 top/bottom scanout. No readback and one guest upload. */
#ifndef GAMEMAN_WATER_H
#define GAMEMAN_WATER_H
#include <GLES3/gl3.h>
#include "layers.h"
#include "hud-font.h"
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
/* The top's mode-specific sampling remains exactly integer, without touching the bottom. */
static const char* water_fs="#version 300 es\n"
"precision highp float;precision highp int;uniform sampler2D frame;uniform int mode;out vec4 color;\n"
"void main(){vec2 p=vec2(gl_FragCoord.x,480.-gl_FragCoord.y);ivec2 q;"
"if(mode==144){if(p.x<80.||p.x>=560.||p.y<24.||p.y>=456.){color=vec4(0,0,0,1);return;}q=ivec2(floor((p-vec2(80,24))/3.));}"
"else if(mode==240)q=ivec2(floor(p/2.));else q=ivec2(floor(p));color=vec4(texelFetch(frame,q,0).bgr,1);}";
/* One filtered reflection sample, static depth gradient, one touch-only wave. */
static const char* water_bottom_fs="#version 300 es\n"
"precision highp float;precision highp int;uniform sampler2D frame,hud;uniform int overlay;uniform vec3 ripple;out vec4 color;\n"
"void main(){vec2 uv=gl_FragCoord.xy/vec2(640.,480.);vec2 p=vec2(uv.x,1.-uv.y);"
"if(ripple.z>=0.&&ripple.z<.75){float radius=length(vec2(uv.x,1.-uv.y)-ripple.xy);float ring=radius-ripple.z*.50;"
"p.x+=sin(ring*60.)*max(0.,1.-abs(ring)*24.)*(.75-ripple.z)*.012;}"
"vec3 c=texture(frame,clamp(p,vec2(0),vec2(1))).rgb*smoothstep(0.,.92,uv.y)*vec3(.84,.92,.98);"
"if(overlay!=0){vec4 o=texelFetch(hud,ivec2(gl_FragCoord.x,480.-gl_FragCoord.y),0);c=mix(c,o.rgb,o.a);}color=vec4(c,1);}";
enum { WATER_FREE,WATER_WRITING,WATER_READY,WATER_READING };
enum { WATER_SLOTS=3,WATER_W=160,WATER_H=120 };
struct water_wave{float x,y;uint64_t when;bool active;};
struct water_slot{SDL_atomic_t state;GLuint frame,hud;GLsync fence;unsigned serial;int hudmode,overlay;float ripple[3];};
struct water_ctx{SDL_Window *top,*bottom;SDL_GLContext topctx,bottomctx;GLuint program,frame,topvao,fbo;int width,height,mode;bool shown;uint64_t last_activity,last_tap;bool tapped;unsigned wave_idx,serial,published,skipped;struct water_wave waves[4];struct hud_font font;uint8_t ui[640*480*4];struct water_slot slots[WATER_SLOTS];SDL_atomic_t running,stop,failed,presented;SDL_Thread *thread;SDL_sem *signal;};
static GLuint water_compile(GLenum type,const char* src){GLuint s=glCreateShader(type);glShaderSource(s,1,&src,NULL);glCompileShader(s);GLint ok=0;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);if(!ok){char buf[2048];glGetShaderInfoLog(s,sizeof(buf),NULL,buf);fprintf(stderr,"GameMan shader %s\n",buf);glDeleteShader(s);return 0;}return s;}
static GLuint water_program(const char* source){GLuint v=water_compile(GL_VERTEX_SHADER,water_vs),f=water_compile(GL_FRAGMENT_SHADER,source);if(!v||!f){if(v)glDeleteShader(v);if(f)glDeleteShader(f);return 0;}GLuint p=glCreateProgram();glAttachShader(p,v);glAttachShader(p,f);glLinkProgram(p);glDeleteShader(v);glDeleteShader(f);GLint ok;glGetProgramiv(p,GL_LINK_STATUS,&ok);if(!ok){glDeleteProgram(p);return 0;}return p;}
static void water_rect(struct water_ctx *w,int x,int y,int a,int b,uint8_t r,uint8_t g,uint8_t blue,uint8_t alpha){
 for(int yy=y;yy<y+b;yy++)for(int xx=x;xx<x+a;xx++)if(xx>=0&&xx<640&&yy>=0&&yy<480){uint8_t* p=w->ui+4*(yy*640+xx);p[0]=r;p[1]=g;p[2]=blue;p[3]=alpha;}}
static void water_round(struct water_ctx*w,int x,int y,int a,int b,int rad,uint8_t r,uint8_t g,uint8_t blue,uint8_t alpha){
 for(int yy=0;yy<b;++yy){int edge=yy<rad?rad-1-yy:(yy>=b-rad?yy-(b-rad):0);int inset= rad-(int)sqrt((double)(rad*rad-edge*edge));water_rect(w,x+inset,y+yy,a-2*inset,1,r,g,blue,alpha);}}
static const unsigned char* water_glyph(unsigned char c){
 if(c>='a'&&c<='z') return lower_glyphs[c-'a'];if(c>='A'&&c<='Z')return glyphs[c-'A'];if(c>='0'&&c<='9')return glyphs[26+c-'0'];return NULL;}
static void water_label(struct water_ctx*w,int x,int y,const char*s){
 struct hud_label *label=hud_label_get(&w->font,s);if(label){hud_label_blit(w->ui,640,480,x,y-8,label);return;}
 for(;*s;s++,x+=12){const unsigned char *bits=water_glyph((unsigned char)*s);if(!bits)continue;for(int pass=0;pass<3;pass++)for(int row=0;row<7;row++)for(int col=0;col<5;col++)if(bits[row]&(16>>col)){int xx=x+2*col,yy=y+2*row;if(pass==0)water_rect(w,xx+2,yy+2,3,3,0,0,0,150);else if(pass==1)water_rect(w,xx-1,yy-1,4,4,4,8,14,230);else{float p=xx*.014f;water_rect(w,xx,yy,2,2,(uint8_t)(255*(.70+.30*cosf(p))),(uint8_t)(255*(.70+.30*cosf(p+2.0944f))),(uint8_t)(255*(.70+.30*cosf(p+4.1888f))),255);}}}}
static void water_button(struct water_ctx*w,int x,int y,int a,const char* text,bool active){
 water_round(w,x+2,y+3,a,52,9,0,0,0,115);water_round(w,x,y,a,52,9,6,15,29,235);
 water_round(w,x+2,y+2,a-4,48,7,active?38:22,active?92:57,active?148:100,active?175:143);
 water_label(w,x+10,y+19,text);}
static void water_menu(struct water_ctx*w,int mode,struct gb_layers layers){memset(w->ui,0,sizeof(w->ui));water_button(w,16,16,608,"MichaelGB Controls",false);
 water_button(w,16,86,196,"144p",mode==144);water_button(w,222,86,196,"240p",mode==240);water_button(w,428,86,196,"480p",mode==480);
 water_button(w,16,158,298,"Close menu",false);water_button(w,326,158,298,"Save and exit",false);
 static const char *names[]={"BG","Window","OBJ"};
 static const char *states[]={"Off","On","Extend"};
 for(int i=0;i<3;i++){int x=16+206*i;water_round(w,x+2,237,196,76,9,0,0,0,115);water_round(w,x,234,196,76,9,6,15,29,235);
   water_round(w,x+2,236,192,72,7,layers.state[i]?38:22,layers.state[i]?92:57,layers.state[i]?148:100,layers.state[i]?175:143);
   water_label(w,x+10,243,names[i]);water_label(w,x+10,277,states[layers.state[i]]);}
 water_label(w,26,326,"Per game layers");}
static uint64_t water_ms(void){return SDL_GetTicks64();}
static bool water_visible(struct water_ctx*w,uint64_t now){if(w->shown&&now-w->last_activity>=10000)w->shown=false;return w->shown;}
static void water_touch(struct water_ctx*w,int x,int y,uint64_t now,int*mode,bool*run,struct gb_layers*layers){
 if(!w->bottom)return;struct water_wave* v=&w->waves[w->wave_idx++%4];*v=(struct water_wave){(float)x,(float)y,now,true};
 if(!water_visible(w,now)){if(w->tapped&&now-w->last_tap<=350){w->shown=true;w->last_activity=now;w->tapped=false;}else{w->last_tap=now;w->tapped=true;}return;}
 w->last_activity=now;if(y>=86&&y<138){if(x>=16&&x<212)*mode=144;else if(x>=222&&x<418)*mode=240;else if(x>=428&&x<624)*mode=480;}
 if(y>=158&&y<210){if(x>=16&&x<314)w->shown=false;else if(x>=326&&x<624)*run=false;}
 if(y>=234&&y<310){for(int i=0;i<3;i++)if(x>=16+206*i&&x<212+206*i)layers_cycle(layers,i);}}
static void water_texture(GLuint* t,GLint filter){glGenTextures(1,t);glBindTexture(GL_TEXTURE_2D,*t);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,filter);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,filter);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);}
static void water_top_draw(struct water_ctx*w,int mode){
 glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,640,480);glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);
 glUseProgram(w->program);glBindVertexArray(w->topvao);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,w->frame);
 glUniform1i(glGetUniformLocation(w->program,"frame"),0);glUniform1i(glGetUniformLocation(w->program,"mode"),mode);glDrawArrays(GL_TRIANGLES,0,3);
}
static void water_bottom_draw(GLuint program,GLuint vao,struct water_slot*slot){
 glViewport(0,0,640,480);glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);
 glUseProgram(program);glBindVertexArray(vao);glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,slot->frame);
 glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,slot->hud);glUniform1i(glGetUniformLocation(program,"frame"),0);
 glUniform1i(glGetUniformLocation(program,"hud"),1);glUniform1i(glGetUniformLocation(program,"overlay"),slot->overlay);
 glUniform3fv(glGetUniformLocation(program,"ripple"),1,slot->ripple);glDrawArrays(GL_TRIANGLES,0,3);
}
/* Only the worker touches the bottom window and its context after startup.
 * A slot isn't FREE until the bottom GPU has finished sampling it. */
static int water_worker(void* opaque){
 struct water_ctx*w=opaque;
 if(SDL_GL_MakeCurrent(w->bottom,w->bottomctx)){SDL_AtomicSet(&w->failed,1);return 1;}
 GLuint program=water_program(water_bottom_fs),vao=0;
 if(!program){SDL_GL_MakeCurrent(w->bottom,NULL);SDL_AtomicSet(&w->failed,1);return 1;}
 glGenVertexArrays(1,&vao);SDL_GL_SetSwapInterval(0);SDL_SetThreadPriority(SDL_THREAD_PRIORITY_LOW);
 SDL_AtomicSet(&w->running,1);
 while(!SDL_AtomicGet(&w->stop)){
   int best=-1;
   for(int i=0;i<WATER_SLOTS;i++)if(SDL_AtomicGet(&w->slots[i].state)==WATER_READY&&(best<0||w->slots[i].serial>w->slots[best].serial))best=i;
   if(best<0){SDL_SemWaitTimeout(w->signal,8);continue;}
   SDL_SemTryWait(w->signal);
   struct water_slot*s=&w->slots[best];
   if(!SDL_AtomicCAS(&s->state,WATER_READY,WATER_READING))continue;
   /* A discarded producer's writes still execute in order in the top context. */
   for(int i=0;i<WATER_SLOTS;i++)if(i!=best&&SDL_AtomicGet(&w->slots[i].state)==WATER_READY&&w->slots[i].serial<s->serial&&SDL_AtomicCAS(&w->slots[i].state,WATER_READY,WATER_READING)){
     glDeleteSync(w->slots[i].fence);w->slots[i].fence=NULL;SDL_AtomicSet(&w->slots[i].state,WATER_FREE);
   }
   GLenum ready;do{ready=glClientWaitSync(s->fence,0,0);if(ready==GL_TIMEOUT_EXPIRED)SDL_Delay(1);}while(ready==GL_TIMEOUT_EXPIRED&&!SDL_AtomicGet(&w->stop));
   glDeleteSync(s->fence);s->fence=NULL;
   if(SDL_AtomicGet(&w->stop)||ready==GL_WAIT_FAILED){SDL_AtomicSet(&s->state,WATER_FREE);break;}
   water_bottom_draw(program,vao,s);
   GLsync done=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);glFlush();
   SDL_GL_SwapWindow(w->bottom);
   GLenum completed=GL_WAIT_FAILED;
   if(done){do{completed=glClientWaitSync(done,0,0);if(completed==GL_TIMEOUT_EXPIRED)SDL_Delay(1);}while(completed==GL_TIMEOUT_EXPIRED&&!SDL_AtomicGet(&w->stop));glDeleteSync(done);}
   if(completed==GL_WAIT_FAILED||completed==GL_TIMEOUT_EXPIRED){glFinish();SDL_AtomicSet(&w->stop,1);}
   SDL_AtomicSet(&s->state,WATER_FREE);SDL_AtomicIncRef(&w->presented);
 }
 SDL_AtomicSet(&w->running,0);glFinish();glDeleteVertexArrays(1,&vao);glDeleteProgram(program);SDL_GL_MakeCurrent(w->bottom,NULL);SDL_AtomicSet(&w->failed,1);return 0;
}
static bool water_slots_open(struct water_ctx*w){
 w->signal=SDL_CreateSemaphore(0);if(!w->signal)return false;
 glGenFramebuffers(1,&w->fbo);
 for(int i=0;i<WATER_SLOTS;i++){struct water_slot*s=&w->slots[i];water_texture(&s->frame,GL_LINEAR);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,WATER_W,WATER_H,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
 glBindFramebuffer(GL_FRAMEBUFFER,w->fbo);glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,s->frame,0);
 if(glCheckFramebufferStatus(GL_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE){glBindFramebuffer(GL_FRAMEBUFFER,0);return false;}
 water_texture(&s->hud,GL_NEAREST);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,640,480,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);}
 glBindFramebuffer(GL_FRAMEBUFFER,0);glFlush();return true;
}
static void water_close(struct water_ctx*w){
 SDL_AtomicSet(&w->stop,1);if(w->signal)SDL_SemPost(w->signal);
 if(w->thread){SDL_WaitThread(w->thread,NULL);w->thread=NULL;}
 if(w->topctx&&SDL_GL_MakeCurrent(w->top,w->topctx)==0){
   for(int i=0;i<WATER_SLOTS;i++){struct water_slot*s=&w->slots[i];if(s->fence)glDeleteSync(s->fence);if(s->frame)glDeleteTextures(1,&s->frame);if(s->hud)glDeleteTextures(1,&s->hud);}
   if(w->fbo)glDeleteFramebuffers(1,&w->fbo);if(w->frame)glDeleteTextures(1,&w->frame);if(w->topvao)glDeleteVertexArrays(1,&w->topvao);if(w->program)glDeleteProgram(w->program);
 }
 if(w->signal)SDL_DestroySemaphore(w->signal);if(w->bottomctx)SDL_GL_DeleteContext(w->bottomctx);if(w->bottom)SDL_DestroyWindow(w->bottom);
 if(w->topctx)SDL_GL_DeleteContext(w->topctx);if(w->top)SDL_DestroyWindow(w->top);
 hud_font_close(&w->font);
 fprintf(stderr,"GameMan bottom snapshots published=%u skipped_busy=%u shown=%d\n",w->published,w->skipped,SDL_AtomicGet(&w->presented));memset(w,0,sizeof(*w));
}
static bool water_open(struct water_ctx*w,int display){
 SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK,SDL_GL_CONTEXT_PROFILE_ES);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION,3);SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION,0);
 SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER,1);SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE,0);SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE,0);SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,0);
 w->top=SDL_CreateWindow("GameMan",SDL_WINDOWPOS_CENTERED_DISPLAY(display),SDL_WINDOWPOS_CENTERED_DISPLAY(display),640,480,SDL_WINDOW_OPENGL|SDL_WINDOW_FULLSCREEN);
 if(!w->top||!(w->topctx=SDL_GL_CreateContext(w->top)))goto fail;int x,y;SDL_GL_GetDrawableSize(w->top,&x,&y);if(x!=640||y!=480)goto fail;SDL_GL_SetSwapInterval(0);
 if(!(w->program=water_program(water_fs)))goto fail;water_texture(&w->frame,GL_NEAREST);glGenVertexArrays(1,&w->topvao);
 if(SDL_GetNumVideoDisplays()<2)goto fail;
 int other=display==0?1:0;SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,1);
 w->bottom=SDL_CreateWindow("GameMan Controls",SDL_WINDOWPOS_CENTERED_DISPLAY(other),SDL_WINDOWPOS_CENTERED_DISPLAY(other),640,480,SDL_WINDOW_OPENGL|SDL_WINDOW_FULLSCREEN);
 if(w->bottom)w->bottomctx=SDL_GL_CreateContext(w->bottom);
 SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,0);
 if(!w->bottomctx)goto fail;SDL_GL_GetDrawableSize(w->bottom,&x,&y);if(x!=640||y!=480)goto fail;
 if(SDL_GL_MakeCurrent(w->top,w->topctx))goto fail;
 if(!water_slots_open(w))goto fail;
 w->thread=SDL_CreateThread(water_worker,"GameMan water",w);if(!w->thread)goto fail;
 /* One-time startup qualification; no frame waits on the bottom worker. */
 uint64_t start=water_ms();while(!SDL_AtomicGet(&w->running)&&!SDL_AtomicGet(&w->failed)&&water_ms()-start<2000)SDL_Delay(1);
 if(!SDL_AtomicGet(&w->running))goto fail;
 if(hud_font_open(&w->font,"/usr/share/banana/banana/fonts/Inter-Medium.ttf")){
  static const char *labels[]={"MichaelGB Controls","144p","240p","480p","Close menu","Save and exit","BG","Window","OBJ","Off","On","Extend","Per game layers"};
  for(unsigned i=0;i<sizeof(labels)/sizeof(*labels);i++)hud_label_get(&w->font,labels[i]);
 }else fprintf(stderr,"GameMan Inter font unavailable, using original HUD fallback\n");
 w->shown=true;w->last_activity=water_ms();return true;
 fail:SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT,0);water_close(w);return false;
}
/* No wait, readback, bottom swap, or second guest upload on the top path.
 * Copy the composed screen into a tiny GPU-only snapshot if a slot is free. */
static void water_publish(struct water_ctx*w,int mode,uint64_t now,struct gb_layers layers){
 if(!SDL_AtomicGet(&w->running))return;
 struct water_slot*s=NULL;for(int i=0;i<WATER_SLOTS;i++)if(SDL_AtomicCAS(&w->slots[i].state,WATER_FREE,WATER_WRITING)){s=&w->slots[i];break;}
 if(!s){w->skipped++;return;}
 glBindFramebuffer(GL_READ_FRAMEBUFFER,0);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,w->fbo);glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,s->frame,0);
 glBlitFramebuffer(0,0,640,480,0,0,WATER_W,WATER_H,GL_COLOR_BUFFER_BIT,GL_LINEAR);glBindFramebuffer(GL_FRAMEBUFFER,0);
 s->overlay=water_visible(w,now);
 int hudkey=mode|(layers_signature(layers)<<10);
 if(s->overlay&&s->hudmode!=hudkey){
   if(w->mode!=hudkey){water_menu(w,mode,layers);w->mode=hudkey;}
   glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,s->hud);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,640,480,GL_RGBA,GL_UNSIGNED_BYTE,w->ui);s->hudmode=hudkey;
 }
 s->ripple[2]=-1.f;if(w->wave_idx){struct water_wave*v=&w->waves[(w->wave_idx-1)%4];float age=(now-v->when)/1000.f;if(v->active&&age<.75){s->ripple[0]=v->x/640.f;s->ripple[1]=v->y/480.f;s->ripple[2]=age;}}
 s->fence=glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE,0);if(!s->fence){SDL_AtomicSet(&w->stop,1);SDL_AtomicSet(&s->state,WATER_FREE);return;}
 glFlush();s->serial=++w->serial;w->published++;SDL_AtomicSet(&s->state,WATER_READY);SDL_SemPost(w->signal);
}
static bool water_present(struct water_ctx*w,const uint32_t*data,int width,int height,int mode,struct gb_layers layers){
 glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,w->frame);
 if(w->width!=width||w->height!=height){glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,width,height,0,GL_RGBA,GL_UNSIGNED_BYTE,data);w->width=width;w->height=height;}
 else glTexSubImage2D(GL_TEXTURE_2D,0,0,0,width,height,GL_RGBA,GL_UNSIGNED_BYTE,data);
 water_top_draw(w,mode);water_publish(w,mode,water_ms(),layers);SDL_GL_SwapWindow(w->top);
 /* The old SDL path remains available on startup failure. Runtime bottom
  * failure must not masquerade as successful reflection or break gameplay. */
 if(SDL_AtomicGet(&w->failed)&&w->bottom){fprintf(stderr,"GameMan bottom worker failed; top gameplay remains independent\n");
 if(w->thread){SDL_WaitThread(w->thread,NULL);w->thread=NULL;}
 SDL_GL_DeleteContext(w->bottomctx);w->bottomctx=NULL;SDL_DestroyWindow(w->bottom);w->bottom=NULL;w->shown=false;
 if(SDL_GL_MakeCurrent(w->top,w->topctx))return false;}
 return true;
}
#endif

