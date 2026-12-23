/* Real GLES3 final framebuffer copy + state preservation, test only readback. */
#define _GNU_SOURCE
#include <assert.h>
#include "ra-reflection.c"
int main(void){
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    assert(d!=EGL_NO_DISPLAY&&eglInitialize(d,NULL,NULL)&&eglBindAPI(EGL_OPENGL_ES_API));
    const EGLint ca[]={EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT,EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_NONE};
    EGLConfig cfg;EGLint n=0;assert(eglChooseConfig(d,ca,&cfg,1,&n)&&n);
    const EGLint sa[]={EGL_WIDTH,32,EGL_HEIGHT,32,EGL_NONE},ctxa[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    for(int loop=0;loop<2;loop++){
        EGLSurface surf=eglCreatePbufferSurface(d,cfg,sa);
        EGLContext ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,ctxa);
        assert(surf!=EGL_NO_SURFACE&&ctx!=EGL_NO_CONTEXT&&eglMakeCurrent(d,surf,surf,ctx));
        glBindFramebuffer(GL_FRAMEBUFFER,0);glClearColor(1,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);glScissor(0,16,32,16);glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);
        GLuint tex,fbo;glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,32,32,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
        glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
        assert(glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE);
        assert(copy_gles3(fbo,32,32));
        GLint read,draw;glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
        assert(read==(GLint)fbo&&draw==(GLint)fbo&&glIsEnabled(GL_SCISSOR_TEST));
        unsigned char bottom[4],top[4];
        glReadPixels(16,2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,bottom);
        glReadPixels(16,29,1,1,GL_RGBA,GL_UNSIGNED_BYTE,top);
        assert(bottom[0]>240&&bottom[1]<10&&top[1]>240&&top[0]<10&&glGetError()==GL_NO_ERROR);
        glDeleteFramebuffers(1,&fbo);glDeleteTextures(1,&tex);
        eglMakeCurrent(d,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        eglDestroyContext(d,ctx);eglDestroySurface(d,surf);
    }
    eglTerminate(d);
    puts("PASS real GLES3 final-frame GPU blit, source orientation and GL state preserved after context recreation");
}
