/* Host-only surfaceless Mesa exercise of the production GPU snapshot helper
 * and shader. Pixel readback occurs exclusively here, not in firmware. */
#include <assert.h>
#include <stdlib.h>
#include "native-session.c"

static char *read_shader(const char *path){
    FILE *f=fopen(path,"rb");assert(f);
    assert(fseek(f,0,SEEK_END)==0);long len=ftell(f);assert(len>0&&len<8192);
    rewind(f);char *s=calloc((size_t)len+1,1);assert(s);
    assert(fread(s,1,(size_t)len,f)==(size_t)len);fclose(f);return s;
}
static void pixel(int x,int y,unsigned char out[4]){
    glReadPixels(x,y,1,1,GL_RGBA,GL_UNSIGNED_BYTE,out);
    assert(glGetError()==GL_NO_ERROR);
}
int main(int argc,char **argv){
    assert(argc==2||(argc==3&&(!strcmp(argv[2],"bottom-up")||!strcmp(argv[2],"bottom-up-blit"))));
    /* Logical game top red, logical game bottom green; import orientation
     * alternates with producer. Both corrected paths must reflect green
     * nearest the hinge and retain the exact fade and native HUD. */
    bool source_bottom_up=argc==3;
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    assert(d!=EGL_NO_DISPLAY&&eglInitialize(d,NULL,NULL));
    assert(eglBindAPI(EGL_OPENGL_ES_API));
    EGLint attrs[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT_KHR,
                  EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    EGLConfig cfg;EGLint n=0;assert(eglChooseConfig(d,attrs,&cfg,1,&n)&&n);
    EGLint pa[]={EGL_WIDTH,640,EGL_HEIGHT,480,EGL_NONE};
    EGLSurface surf=eglCreatePbufferSurface(d,cfg,pa);assert(surf!=EGL_NO_SURFACE);
    EGLint ca[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    EGLContext ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,ca);assert(ctx!=EGL_NO_CONTEXT);
    assert(eglMakeCurrent(d,surf,surf,ctx));
    struct rf_session s={.w=640,.h=480};
    s.loan.kind=source_bottom_up?RF_FRAME:RF_FRAME_READY;
    char *frag=read_shader(argv[1]);s.program=link_program(frag);free(frag);assert(s.program);
    glGenVertexArrays(1,&s.vao);glGenTextures(1,&s.game);glGenTextures(1,&s.hud);
    static unsigned char image[480][640][4],hud[480][640][4];
    for(int y=0;y<480;++y)for(int x=0;x<640;++x){
    bool logical_top=(y<240)!=source_bottom_up;
    image[y][x][logical_top?0:1]=240;image[y][x][3]=255;
    if(x<160){image[y][x][0]=logical_top?0:240;image[y][x][1]=logical_top?0:240;image[y][x][2]=logical_top?240:0;}
    }
    // Independently uploaded already-colored HUD remains crisp even at the
    // black end of the gradient, with no hue animation in shader.
    /* Two asymmetric CPU top-down menu markers: header at scanout row 3,
     * footer at row 476. Exercise the real staging index from the owner. */
    unsigned char *scanout=(unsigned char *)hud;
    size_t top=rf_hud_scanout_index(3*640+111)*4;
    size_t bottom=rf_hud_scanout_index(476*640+111)*4;
    scanout[top]=255;scanout[top+1]=180;scanout[top+2]=90;scanout[top+3]=255;
    scanout[bottom]=19;scanout[bottom+1]=201;scanout[bottom+2]=240;scanout[bottom+3]=255;
    hud[476][112][0]=22;hud[476][112][1]=64;hud[476][112][2]=115;hud[476][112][3]=168;
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,s.game);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,640,480,0,GL_RGBA,GL_UNSIGNED_BYTE,image);
    if(source_bottom_up){
        glBindFramebuffer(GL_FRAMEBUFFER,0);glViewport(0,0,640,480);
        glDisable(GL_SCISSOR_TEST);glClearColor(0,240.f/255,0,1);glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);glScissor(0,240,640,240);glClearColor(240.f/255,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
        glScissor(0,0,160,240);glClearColor(240.f/255,240.f/255,0,1);glClear(GL_COLOR_BUFFER_BIT);
        glScissor(0,240,160,240);glClearColor(0,0,240.f/255,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
        if(!strcmp(argv[2],"bottom-up")) glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,640,480);
        else {
            GLuint fbo;glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
            glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,s.game,0);
            assert(glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
            glBlitFramebuffer(0,0,640,480,0,0,640,480,GL_COLOR_BUFFER_BIT,GL_NEAREST);
            glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteFramebuffers(1,&fbo);
        }
        assert(glGetError()==GL_NO_ERROR);
    }
    assert(rf_snapshot_init(&s));assert(rf_snapshot_draw(&s,0));
    glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,s.hud);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,640,480,0,GL_RGBA,GL_UNSIGNED_BYTE,hud);
    glUseProgram(s.program);glBindVertexArray(s.vao);
    glUniform1i(glGetUniformLocation(s.program,"game"),0);
    glUniform1i(glGetUniformLocation(s.program,"hud"),1);
    glUniform1i(glGetUniformLocation(s.program,"show_hud"),0);
    glUniform2f(glGetUniformLocation(s.program,"output_size"),640,480);
    glUniform3f(glGetUniformLocation(s.program,"ripple"),0,0,-1);
    glDrawArrays(GL_TRIANGLES,0,3);
    unsigned char a[4],b[4],c[4];pixel(300,0,a);pixel(300,80,b);pixel(300,479,c);
    assert(a[0]==0&&a[1]>210&&a[1]<225);
    assert(b[0]==0&&b[1]>190&&b[1]<a[1]);
    assert(c[0]<2&&c[1]<2&&c[2]<2);
    pixel(20,0,c);assert(c[0]>190&&c[1]>210&&c[2]<2);
    pixel(20,400,c);assert(c[0]<2&&c[1]<2&&c[2]>10&&c[2]<40);
    pixel(620,0,c);assert(c[0]<2&&c[1]>210&&c[2]<2);
    pixel(300,400,a);assert(a[0]>10&&a[0]<35&&a[1]==0);
    pixel(300,239,a);pixel(300,240,b);
    assert(a[0]>15&&a[1]>15&&b[0]>15&&b[1]>15);
    glUniform1i(glGetUniformLocation(s.program,"show_hud"),1);
    glDrawArrays(GL_TRIANGLES,0,3);
    pixel(111,3,a);assert(a[0]==255&&a[1]==180&&a[2]==90);
    pixel(111,476,a);assert(a[0]==19&&a[1]==201&&a[2]==240);
    pixel(112,476,a);assert(a[0]>=13&&a[0]<=16&&a[1]>=40&&a[1]<=44&&a[2]>=74&&a[2]<=78);
    pixel(110,476,a);assert(a[0]<2&&a[1]<2&&a[2]<2);
    glDrawArrays(GL_TRIANGLES,0,3);pixel(111,3,a);assert(a[0]==255&&a[1]==180&&a[2]==90);
    // Drop the dedicated GL context; no scanout/DRM hardware was involved.
    glDeleteFramebuffers(1,&s.snapshot_fbo);glDeleteTextures(1,&s.snapshot);
    glDeleteTextures(1,&s.game);glDeleteTextures(1,&s.hud);
    glDeleteVertexArrays(1,&s.vao);glDeleteProgram(s.program);glDeleteProgram(s.snapshot_program);
    eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroyContext(d,ctx);eglDestroySurface(d,surf);eglTerminate(d);
    puts("PASS: actual 160x120 GPU snapshot and one bilinear reflection sampler, flipped image, bright hinge/black bottom fade, native crisp static HUD, top-down DRM header/footer");
    return 0;
}

