#!/usr/bin/env python3
"""Instrument the actual GBA present() body, stubbing only GL/window primitives."""
from pathlib import Path
import subprocess, sys, tempfile
source=Path(sys.argv[1]).read_text()
start=source.index("static void present(GLuint tex,SDL_Window* w,GLuint vao,int mirror,int frameScale)")
end=start
depth=0
for j in range(source.index("{",start),len(source)):
    if source[j]=="{": depth+=1
    if source[j]=="}":
        depth-=1
        if depth==0:
            end=j+1
            break
assert end>start
body=source[start:end]
prefix=r'''
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
typedef unsigned GLuint;
typedef float GLfloat;
typedef int SDL_Window;
static int raster_scale=1,scanout_program,control_menu_open,control_tex,screen_filter;
static struct { float x,y; double t; } waves[4];
static unsigned published,swaps,draws;
static int supplied_scale, supplied_origin, origin;
static int glGetUniformLocation(GLuint program,const char* name){
    (void)program;
    return strcmp(name,"rasterScale")==0?1:strcmp(name,"nativeOriginY")==0?2:0;
}
static int azSma4ViewportOrigin(void){return origin;}
static void glUniform1i(int loc,int value){if(loc==1)supplied_scale=value;if(loc==2)supplied_origin=value;}
#define glBindFramebuffer(...) ((void)0)
#define glViewport(...) ((void)0)
#define glDisable(...) ((void)0)
#define glColorMask(...) ((void)0)
#define glUseProgram(...) ((void)0)
#define glBindVertexArray(...) ((void)0)
#define glUniform4fv(...) ((void)0)
#define glUniform1f(...) ((void)0)
#define glActiveTexture(...) ((void)0)
#define glBindSampler(...) ((void)0)
#define glBindTexture(...) ((void)0)
#define glDrawArrays(...) (++draws)
static GLuint azGbaExteriorTexture(void){return 2;}
static double now(void){return 4.0;}
static void water_publish(void){++published;}
static void SDL_GL_SwapWindow(SDL_Window *w){(void)w;++swaps;}
'''
suffix=r'''
int main(void){
 for(unsigned count=0;count<10000;count+=1){
  published=swaps=draws=0;
  for(unsigned i=0;i<count;i++){
   raster_scale=1+i%2;
   control_menu_open=(i%13)<5;
   origin=i%80;
   present(i,NULL,0,0,raster_scale);
   assert(supplied_scale==raster_scale && supplied_origin==origin);
   assert(published==i+1);
   if((i%5)==0){
    unsigned before=published;
    present(i,NULL,0,1,3-raster_scale);
    assert(supplied_scale==3-raster_scale && supplied_origin==origin);
    assert(published==before);
   }
  }
  assert(published==count&&swaps==draws);
  assert(swaps==count+(count+4)/5);
 }
 puts("PASS GBA actual present(): one opportunity per native top frame, none from mirror draws, exact draw/swap parity, frame scale and viewport origin; 49,995,000 top calls");
}
'''
with tempfile.TemporaryDirectory() as d:
    src=Path(d)/'cadence.c'; exe=Path(d)/'cadence'
    src.write_text(prefix+body+suffix)
    subprocess.run(['cc','-O2','-fsanitize=undefined',str(src),'-lm','-o',str(exe)],check=True)
    subprocess.run([str(exe)],check=True)
