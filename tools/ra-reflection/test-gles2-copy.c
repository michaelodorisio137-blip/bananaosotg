/* Exercise real GPU-side GLES2 copy primitive in a headless EGL pbuffer.
 * Test readback is verification only; production never reads pixels. */
#include <assert.h>
#include <stdio.h>
#include "ra-reflection.c"
int main(void){
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    assert(d!=EGL_NO_DISPLAY&&eglInitialize(d,NULL,NULL));
    assert(eglBindAPI(EGL_OPENGL_ES_API));
    EGLint attr[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_NONE};
    EGLConfig cfg;EGLint n;
    assert(eglChooseConfig(d,attr,&cfg,1,&n)&&n);
    const EGLint pa[]={EGL_WIDTH,8,EGL_HEIGHT,8,EGL_NONE},ca[]={EGL_CONTEXT_CLIENT_VERSION,2,EGL_NONE};
    EGLSurface surf=eglCreatePbufferSurface(d,cfg,pa);
    EGLContext ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,ca);
    assert(surf!=EGL_NO_SURFACE&&ctx!=EGL_NO_CONTEXT&&eglMakeCurrent(d,surf,surf,ctx));
    glViewport(0,0,8,8);glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);glScissor(0,4,8,4);glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);
    EGLint version=0;assert(eglQueryContext(d,ctx,EGL_CONTEXT_CLIENT_VERSION,&version)&&version==2);
    GLuint tex[3],fbo;
    glActiveTexture(GL_TEXTURE3);
    glGenTextures(3,tex);
    for(unsigned i=0;i<2;i++){
        glBindTexture(GL_TEXTURE_2D,tex[i]);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,8,8,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    }
    PROC(PFNEGLCREATEIMAGEKHRPROC,eglCreateImageKHR);
    PROC(PFNEGLDESTROYIMAGEKHRPROC,eglDestroyImageKHR);
    PROC(PFNGLEGLIMAGETARGETTEXTURE2DOESPROC,glEGLImageTargetTexture2DOES);
    assert(eglCreateImageKHR&&eglDestroyImageKHR&&glEGLImageTargetTexture2DOES);
    const EGLint I[]={EGL_GL_TEXTURE_LEVEL_KHR,0,EGL_NONE};
    EGLImageKHR image=eglCreateImageKHR(d,ctx,EGL_GL_TEXTURE_2D_KHR,(EGLClientBuffer)(uintptr_t)tex[0],I);
    assert(image!=EGL_NO_IMAGE_KHR);
    glBindTexture(GL_TEXTURE_2D,tex[2]);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
    glEGLImageTargetTexture2DOES(GL_TEXTURE_2D,(GLeglImageOES)image);
    glBindTexture(GL_TEXTURE_2D,tex[1]);
    glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex[1],0);
    assert(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
    assert(copy_gles2(tex[2],8,8));
    GLint active,bound,frame;
    glGetIntegerv(GL_ACTIVE_TEXTURE,&active);glGetIntegerv(GL_TEXTURE_BINDING_2D,&bound);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING,&frame);
    assert(active==GL_TEXTURE3&&bound==(GLint)tex[1]&&frame==(GLint)fbo&&glIsEnabled(GL_SCISSOR_TEST));
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex[0],0);
    unsigned char bottom[4],top[4];
    glReadPixels(3,1,1,1,GL_RGBA,GL_UNSIGNED_BYTE,bottom);
    glReadPixels(3,6,1,1,GL_RGBA,GL_UNSIGNED_BYTE,top);
    assert(bottom[0]>240&&bottom[1]<10&&top[0]<10&&top[1]>240);
    assert(glGetError()==GL_NO_ERROR);
    glDeleteFramebuffers(1,&fbo);glDeleteTextures(3,tex);eglDestroyImageKHR(d,image);
    eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
    eglDestroyContext(d,ctx);eglDestroySurface(d,surf);eglTerminate(d);
    puts("GLES2 EGLImage sibling copy pixel orientation, active unit/binding, FBO and scissor preservation passed");
}
