#define _POSIX_C_SOURCE 200809L
#define _OGLES3_ 1
#include <EGL/egl.h>
#include <GLES3/gl32.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <math.h>
#include "mikeos-saturn-contract.h"
typedef unsigned int u32;
enum {AA_BILNEAR_FILTER=1};
static struct {int rotate_screen,aamode;GLuint default_fbo;} ygl,*_Ygl=&ygl;
#define YGLLOG(...) fprintf(stderr,__VA_ARGS__)
static void Ygl_printShaderError(GLuint obj){char b[8192];GLsizei n=0;glGetShaderInfoLog(obj,sizeof b,&n,b);fprintf(stderr,"%.*s\n",n,b);}
#include "real-shaders.h"
static GLuint compile(GLenum t,const char *s){
 GLuint sh=glCreateShader(t);glShaderSource(sh,1,&s,NULL);glCompileShader(sh);int v;glGetShaderiv(sh,GL_COMPILE_STATUS,&v);
 if(!v){Ygl_printShaderError(sh);abort();}return sh;
}
static GLuint program(const char *fs){
 const char *vs="#version 300 es\n precision highp float; uniform vec4 coord; out highp vec4 v_texcoord; void main(){ vec2 p=vec2(gl_VertexID==1?3.0:-1.0,gl_VertexID==2?3.0:-1.0); gl_Position=vec4(p,0,1);v_texcoord=coord;}";
 GLuint p=glCreateProgram(),v=compile(GL_VERTEX_SHADER,vs),f=compile(GL_FRAGMENT_SHADER,fs);
 glAttachShader(p,v);glAttachShader(p,f);glLinkProgram(p);int ok;glGetProgramiv(p,GL_LINK_STATUS,&ok);assert(ok);glDeleteShader(v);glDeleteShader(f);return p;
}
static GLuint texture(int w,int h,const void *data,int unit){
 GLuint t;glGenTextures(1,&t);glActiveTexture(GL_TEXTURE0+unit);glBindTexture(GL_TEXTURE_2D,t);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
 glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
 glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,data);assert(!glGetError());return t;
}
static void sample(GLuint p,float x,float y,float marker,unsigned char *out){
 glUseProgram(p);glUniform1i(glGetUniformLocation(p,"s_texture"),0);glUniform1i(glGetUniformLocation(p,"s_color"),1);
 glUniform4f(glGetUniformLocation(p,"coord"),x,y,marker,1);
 glUniform4f(glGetUniformLocation(p,"u_color_offset"),0,0,0,0);
 glViewport(0,0,1,1);glDisable(GL_BLEND);glDisable(GL_SCISSOR_TEST);glDisable(GL_DEPTH_TEST);
 glClearColor(0,0,0,0);glClear(GL_COLOR_BUFFER_BIT);glDrawArrays(GL_TRIANGLES,0,3);glReadPixels(0,0,1,1,GL_RGBA,GL_UNSIGNED_BYTE,out);assert(!glGetError());
}
static void equal(const unsigned char *p,int r,int g,int b,int a){assert(abs(p[0]-r)<=1&&abs(p[1]-g)<=1&&abs(p[2]-b)<=1&&abs(p[3]-a)<=1);}
static double time_now(void){struct timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);return ts.tv_sec+ts.tv_nsec*1e-9;}
static double bench(GLuint p,float marker){
 glUseProgram(p);glUniform1i(glGetUniformLocation(p,"s_texture"),0);glUniform1i(glGetUniformLocation(p,"s_color"),1);
 glUniform4f(glGetUniformLocation(p,"coord"),1.0f,0.5f,marker,1);
 glUniform4f(glGetUniformLocation(p,"u_color_offset"),0,0,0,0);glViewport(0,0,320,240);
 for(int i=0;i<15;i++)glDrawArrays(GL_TRIANGLES,0,3);
 glFinish();double s=time_now();for(int i=0;i<200;i++)glDrawArrays(GL_TRIANGLES,0,3);glFinish();
 return (time_now()-s)*1000./200;
}
static void raster(const int w,const int h,int high){
 MikeSaturnCanvas c=mike_saturn_canvas(w,h,high);
 unsigned char *src=malloc(w*h*4u),*dst=malloc(c.w*c.h*4u);assert(src&&dst);
 for(int y=0;y<h;y++)for(int x=0;x<w;x++){unsigned char *p=src+(y*w+x)*4;p[0]=x%253;p[1]=y%251;p[2]=(x^y)%247;p[3]=255;}
 GLuint t=texture(w,h,src,0);
 glBindFramebuffer(GL_FRAMEBUFFER,0);glDisable(GL_SCISSOR_TEST);glDisable(GL_BLEND);glDisable(GL_DEPTH_TEST);glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
 glViewport(c.x,c.y,c.dw,c.dh);glEnable(GL_SCISSOR_TEST);glScissor(c.x,c.y,c.dw,c.dh);
 assert(YglBlitFramebuffer(t,0,c.dw,c.dh)==0);
 glReadPixels(0,0,c.w,c.h,GL_RGBA,GL_UNSIGNED_BYTE,dst);assert(!glGetError());
 size_t exact=0;
 for(int y=0;y<c.h;y++)for(int x=0;x<c.w;x++){
  unsigned char *p=dst+(y*c.w+x)*4;
  if(y<c.y||y>=c.y+c.dh){equal(p,0,0,0,255);continue;}
  int sx=(int)(((x+0.5)*w)/c.dw),sy=(int)(((y-c.y+0.5)*h)/c.dh);
  if(!memcmp(p,src+(sy*w+sx)*4,4)){exact++;continue;}
  /* Fractional dot-clock down/up-sampling can tie at exact texel edges.
   * Accept the adjacent tap only at a mathematical tie, never unrelated RGB. */
  double xf=(x+0.5)*w/c.dw,yf=(y-c.y+0.5)*h/c.dh;int ok=0;
  for(int dx=-1;dx<=0;dx++)for(int dy=-1;dy<=0;dy++)
   if((!dx||fabs(xf-sx)<1e-6)&&(!dy||fabs(yf-sy)<1e-6)&&sx+dx>=0&&sy+dy>=0&&
      !memcmp(p,src+((sy+dy)*w+sx+dx)*4,4))ok=1;
  if(!ok){fprintf(stderr,"raster %dx%d to %dx%d mismatch %d,%d expected %d,%d got %d %d %d %d\n",w,h,c.w,c.h,x,y,sx,sy,p[0],p[1],p[2],p[3]);abort();}
 }
 printf("PASS GPU final native %dx%d to canvas %dx%d, %zu exact expected taps\n",w,h,c.w,c.h,exact);
 glDeleteTextures(1,&t);free(src);free(dst);
}
int main(void){
 EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);EGLint maj,min,count;assert(eglInitialize(d,&maj,&min));
 assert(eglBindAPI(EGL_OPENGL_ES_API));
 EGLConfig config;const EGLint ca[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
 assert(eglChooseConfig(d,ca,&config,1,&count)&&count);
 EGLint sa[]={EGL_WIDTH,640,EGL_HEIGHT,480,EGL_NONE},ctx[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
 EGLSurface surf=eglCreatePbufferSurface(d,config,sa);EGLContext c=eglCreateContext(d,config,EGL_NO_CONTEXT,ctx);
 assert(surf!=EGL_NO_SURFACE&&c!=EGL_NO_CONTEXT&&eglMakeCurrent(d,surf,surf,c));
 printf("GPU fixture renderer: %s\n",glGetString(GL_RENDERER));
 unsigned char rgba[]={255,0,0,255,0,0,255,255,0,255,0,255,255,255,0,255};
 GLuint ta=texture(4,1,rgba,0),old=program(rgb_old),new=program(rgb_new);
 unsigned char a[4],b[4];
 for(int i=0;i<16;i++){float x=.125f+i*.25f;sample(old,x,.5,0,a);sample(new,x,.5,0,b);assert(!memcmp(a,b,4));}
 sample(new,.5,.5,-12345,a);equal(a,255,0,0,255);
 sample(new,1.,.5,-12345,a);equal(a,128,0,128,255);
 sample(new,1.5,.5,-12345,a);equal(a,0,0,255,255); /* adjacent atlas green not sampled */
 rgba[3]=0;glBindTexture(GL_TEXTURE_2D,ta);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,4,1,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
 sample(new,1.,.5,-12345,a);equal(a,0,0,255,255); /* transparent neighbor */
 glDeleteTextures(1,&ta);
 unsigned char ix[]={1,0,0,255,2,0,0,255,3,0,0,255,4,0,0,255};
 unsigned char pal[256*4]={0};pal[4]=255;pal[7]=255;pal[10]=255;pal[11]=255;pal[13]=255;pal[15]=255;pal[16]=255;pal[17]=255;pal[19]=255;
 GLuint ti=texture(4,1,ix,0),tp=texture(256,1,pal,1);GLuint po=program(cram_old),pn=program(cram_new);
 for(int i=0;i<16;i++){float x=.125f+i*.25f;sample(po,x,.5,0,a);sample(pn,x,.5,0,b);assert(!memcmp(a,b,4));}
 sample(pn,.5,.5,-12345,a);equal(a,255,0,0,255);
 sample(pn,1.,.5,-12345,a);equal(a,128,0,128,255);
 sample(pn,1.5,.5,-12345,a);equal(a,0,0,255,255);
 ix[2]=1;glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,ti);glTexSubImage2D(GL_TEXTURE_2D,0,0,0,4,1,GL_RGBA,GL_UNSIGNED_BYTE,ix);
 sample(pn,1.,.5,-12345,a);equal(a,0,0,255,255); /* metadata mismatch */
 printf("PASS real VDP2 RGB and CRAM shaders: 32 exact point samples, true RGB mixture, edge and alpha/priority safety\n");
 double before=bench(po,0),after=bench(pn,0),filtered=bench(pn,-12345);
 printf("Host software-GLES 320x240 shader draw baseline %.3f ms, point new %.3f ms, bilinear %.3f ms; not handheld FPS\n",before,after,filtered);
 glDeleteTextures(1,&ti);glDeleteTextures(1,&tp);
 raster(320,240,0);raster(320,240,1);raster(352,240,0);raster(640,240,0);raster(704,240,0);
 raster(640,448,0);raster(704,512,0);raster(320,256,0);
 eglDestroyContext(d,c);eglDestroySurface(d,surf);eglTerminate(d);
 return 0;
}
