#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
static unsigned char pix[480][640][4],src[480][640][4],hud[480][640][4];
static GLuint shader(GLenum type,const char*s){GLuint h=glCreateShader(type);glShaderSource(h,1,&s,0);glCompileShader(h);GLint ok;glGetShaderiv(h,GL_COMPILE_STATUS,&ok);if(!ok){char b[4096];glGetShaderInfoLog(h,sizeof b,0,b);fprintf(stderr,"%s\n",b);abort();}return h;}
static void texture(GLuint t,int unit,const void *data){glActiveTexture(GL_TEXTURE0+unit);glBindTexture(GL_TEXTURE_2D,t);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,640,480,0,GL_RGBA,GL_UNSIGNED_BYTE,data);}
int main(int argc,char**argv){
 assert(argc==2);FILE*f=fopen(argv[1],"rb");assert(f);char frag[8192];size_t n=fread(frag,1,sizeof(frag)-1,f);fclose(f);frag[n]=0;
 EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);assert(eglInitialize(d,0,0));assert(eglBindAPI(EGL_OPENGL_ES_API));
 EGLint a[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT_KHR,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE},pa[]={EGL_WIDTH,640,EGL_HEIGHT,480,EGL_NONE},ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};EGLConfig cfg;EGLint count;assert(eglChooseConfig(d,a,&cfg,1,&count)&&count);EGLSurface s=eglCreatePbufferSurface(d,cfg,pa);EGLContext c=eglCreateContext(d,cfg,EGL_NO_CONTEXT,ca);assert(eglMakeCurrent(d,s,s,c));
 GLuint p=glCreateProgram(),v=shader(GL_VERTEX_SHADER,"#version 300 es\nvoid main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));gl_Position=vec4(p*2.-1.,0,1);}"),h=shader(GL_FRAGMENT_SHADER,frag);glAttachShader(p,v);glAttachShader(p,h);glLinkProgram(p);GLint ok;glGetProgramiv(p,GL_LINK_STATUS,&ok);assert(ok);glUseProgram(p);
 GLuint t[2],vao;glGenTextures(2,t);glGenVertexArrays(1,&vao);glBindVertexArray(vao);
 for(int y=0;y<480;y++)for(int x=0;x<640;x++){src[y][x][x<320?0:1]=255;src[y][x][3]=255;}
 // asymmetric fixed HUD marker for either storage orientation
 hud[100][250][2]=hud[100][250][3]=255;hud[379][250][2]=hud[379][250][3]=255;
 texture(t[0],0,src);texture(t[1],1,hud);
 glUniform1i(glGetUniformLocation(p,"frame"),0);glUniform1i(glGetUniformLocation(p,"game"),0);glUniform1i(glGetUniformLocation(p,"hud"),1);glUniform2f(glGetUniformLocation(p,"output_size"),640,480);
 glUniform3f(glGetUniformLocation(p,"ripple"),0,0,-1);glUniform1i(glGetUniformLocation(p,"overlay"),1);glUniform1i(glGetUniformLocation(p,"show_hud"),1);
 int lo=999,hi=-999,prev[480]={0},moving=0;
 for(int phase=0;phase<8;phase++){
 glUniform1f(glGetUniformLocation(p,"ambient_phase"),phase/8.f);glDrawArrays(GL_TRIANGLES,0,3);glReadPixels(0,0,640,480,GL_RGBA,GL_UNSIGNED_BYTE,pix);assert(glGetError()==GL_NO_ERROR);
 assert(pix[100][250][2]==255);
 int last=0;for(int y=80;y<400;y++){int x;for(x=310;x<330;x++)if(pix[y][x][1]>pix[y][x][0])break;assert(x>=316&&x<=324);if(x<lo)lo=x;if(x>hi)hi=x;if(y&1)assert(x==last);last=x;if(phase&&x!=prev[y])moving++;prev[y]=x;}
 }
 assert(lo==316&&hi==324&&moving>1000);printf("PASS: %s row-locked horizontal raster, range %+d..%+d pixels, %d animated rows, undistorted HUD\n",argv[1],lo-320,hi-320,moving);
 return 0;
}
