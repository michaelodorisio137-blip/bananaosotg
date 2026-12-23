#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
static GLuint compile(GLenum kind,const char* path){
 char text[8192];FILE *f=fopen(path,"r");assert(f);size_t n=fread(text,1,sizeof(text)-1,f);fclose(f);text[n]=0;const char* src=text;
 GLuint s=glCreateShader(kind);glShaderSource(s,1,&src,NULL);glCompileShader(s);GLint ok;glGetShaderiv(s,GL_COMPILE_STATUS,&ok);if(!ok){char l[4096];glGetShaderInfoLog(s,sizeof l,NULL,l);fprintf(stderr,"%s\n",l);}assert(ok);return s;
}
static void readpx(int x,int y,unsigned char *p){glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);assert(!glGetError());}
int main(void){
 setvbuf(stdout,NULL,_IONBF,0);
 EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);assert(eglInitialize(d,NULL,NULL));assert(eglBindAPI(EGL_OPENGL_ES_API));
 EGLint ca[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,0x40,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE},n;EGLConfig cfg;assert(eglChooseConfig(d,ca,&cfg,1,&n)&&n);
 EGLint pa[]={EGL_WIDTH,640,EGL_HEIGHT,480,EGL_NONE};EGLSurface surface=eglCreatePbufferSurface(d,cfg,pa);assert(surface);EGLint aa[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
 EGLContext ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,aa);assert(ctx);assert(eglMakeCurrent(d,surface,surface,ctx));puts("Fast water EGL initialized");
 GLuint p=glCreateProgram();glAttachShader(p,compile(GL_VERTEX_SHADER,"/tmp/fast.vert"));glAttachShader(p,compile(GL_FRAGMENT_SHADER,"/tmp/fast.frag"));glLinkProgram(p);GLint ok;glGetProgramiv(p,GL_LINK_STATUS,&ok);assert(ok);glUseProgram(p);puts("Fast water shader linked");
 static unsigned char frame[120][160][4],hud[480][640][4];
 for(int y=0;y<120;y++)for(int x=0;x<160;x++){frame[y][x][y<60?0:1]=240;frame[y][x][3]=255;}
 hud[3][111][0]=235;hud[3][111][1]=31;hud[3][111][2]=100;hud[3][111][3]=255;hud[3][112][0]=22;hud[3][112][1]=64;hud[3][112][2]=115;hud[3][112][3]=255;
 GLuint tex[2],vao;glGenVertexArrays(1,&vao);glBindVertexArray(vao);glGenTextures(2,tex);
 for(int i=0;i<2;i++){glActiveTexture(GL_TEXTURE0+i);glBindTexture(GL_TEXTURE_2D,tex[i]);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,i?GL_NEAREST:GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,i?GL_NEAREST:GL_LINEAR);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,i?640:160,i?480:120,0,GL_RGBA,GL_UNSIGNED_BYTE,i?(void*)hud:(void*)frame);}
 glUniform1i(glGetUniformLocation(p,"frame"),0);glUniform1i(glGetUniformLocation(p,"hud"),1);GLint overlay=glGetUniformLocation(p,"overlay");glUniform1i(overlay,0);glUniform3f(glGetUniformLocation(p,"ripple"),0,0,-1);glViewport(0,0,640,480);glDrawArrays(GL_TRIANGLES,0,3);puts("Fast water reflection drawn");
 unsigned char a[4],b[4],c[4];readpx(300,0,a);readpx(300,80,b);readpx(300,479,c);
 assert(a[0]<2&&a[1]<2&&a[2]<2);assert(b[1]>0&&b[1]<30&&b[0]==0);assert(c[0]>195&&c[0]<210&&c[1]==0);
 readpx(300,239,a);readpx(300,240,b);assert(a[0]>20&&a[1]>20&&b[0]>20&&b[1]>20);
 glUniform1i(overlay,1);glDrawArrays(GL_TRIANGLES,0,3);readpx(111,3,a);assert(a[0]==235&&a[1]==31&&a[2]==100);readpx(112,3,a);assert(a[0]==22&&a[1]==64&&a[2]==115);
 glFinish();glDeleteVertexArrays(1,&vao);glDeleteTextures(2,tex);glDeleteProgram(p);eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);eglDestroyContext(d,ctx);eglDestroySurface(d,surface);eglTerminate(d);
 puts("PASS: actual fast water shader, 160x120 bilinear mirror, full fade to black, crisp opaque HUD");
 return 0;
}
