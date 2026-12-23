/* SPDX-License-Identifier: GPL-3.0-or-later */
#define _GNU_SOURCE
#include "ra-reflection.h"
#include "frame-transport.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <gbm.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <limits.h>
#include <sys/un.h>
#include <time.h>
#include <stdio.h>

/* Reflection owns exactly one independent BO. It never pins, reads back,
 * or changes the top panel's GBM swapchain. If receiver stalls, skip frames.
 * Only the final already-rendered default framebuffer is blitted. */
struct ra_reflection {
    int socket, dma, fence;
    bool stopped,sent_once;
    const char *failure;
    uint64_t serial, pending;
    struct gbm_bo *bo;
    EGLDisplay display;
    EGLContext context;
    EGLImageKHR image;
    GLuint rb, fbo, texture;
    unsigned w,h;
    EGLint gles;
};
#define PROC(t,n) t n=(t)eglGetProcAddress(#n)

static int endpoint(void) {
    const char *s=getenv("BANANA_REFLECTION_FD");
    if(!s||!*s)return -1;
    char *end;
    errno=0;
    long fd=strtol(s,&end,10);
    if(errno||*end||fd<3||fd>INT_MAX)return -1;
    int type=0; socklen_t n=sizeof type;
    struct sockaddr_un addr; socklen_t an=sizeof addr;
    if(getsockopt((int)fd,SOL_SOCKET,SO_TYPE,&type,&n)||type!=SOCK_SEQPACKET||
       getpeername((int)fd,(struct sockaddr*)&addr,&an)||addr.sun_family!=AF_UNIX)return -1;
    int copy=fcntl((int)fd,F_DUPFD_CLOEXEC,3);
    /* N64 retains original inherited endpoint across context recreation. */
    return copy;
}
static void stop(struct ra_reflection *s) {
    s->stopped=true;
    if(s->socket>=0){close(s->socket);s->socket=-1;}
}
static bool idle(struct ra_reflection *s) {
    struct rf_packet p; int fd[2];
    for(unsigned i=0;i<4;i++){
        int n=rf_receive(s->socket,&p,fd);
        if(!n)break;
        if(n<0){s->failure="owner socket closed or invalid";stop(s);return false;}
        if(fd[0]>=0)close(fd[0]);
        if(fd[1]>=0)close(fd[1]);
        if(p.kind==RF_RELEASE&&p.slot==0&&p.serial==s->pending)s->pending=0;
    }
    if(s->pending)return false;
    if(s->fence>=0){
        struct pollfd pfd={s->fence,POLLIN,0};
        int n=poll(&pfd,1,0);
        if(n<0&&errno!=EINTR){stop(s);return false;}
        if(n<=0)return false;
        if(!(pfd.revents&POLLIN)){stop(s);return false;}
        close(s->fence);s->fence=-1;
    }
    return true;
}
static bool setup(struct ra_reflection *s,struct gbm_device *gbm,unsigned w,unsigned h){
    PROC(PFNEGLCREATEIMAGEKHRPROC,eglCreateImageKHR);
    PROC(PFNGLEGLIMAGETARGETRENDERBUFFERSTORAGEOESPROC,glEGLImageTargetRenderbufferStorageOES);
    s->display=eglGetCurrentDisplay();s->context=eglGetCurrentContext();
    EGLint version=0,actual_w=0,actual_h=0;
    EGLSurface surf=eglGetCurrentSurface(EGL_DRAW);
    s->failure="EGL context/surface unavailable or non-GLES";
    if(s->display==EGL_NO_DISPLAY||s->context==EGL_NO_CONTEXT||surf==EGL_NO_SURFACE||
       eglQueryAPI()!=EGL_OPENGL_ES_API||
       !eglQueryContext(s->display,s->context,EGL_CONTEXT_CLIENT_VERSION,&version)||version<2||
       !eglQuerySurface(s->display,surf,EGL_WIDTH,&actual_w)||
       !eglQuerySurface(s->display,surf,EGL_HEIGHT,&actual_h)||
       actual_w!=(EGLint)w||actual_h!=(EGLint)h||!w||!h||w>4096||h>4096||
       !eglCreateImageKHR)return false;
    s->gles=version;
    const char *ext=eglQueryString(s->display,EGL_EXTENSIONS);
    s->failure="missing DMA-BUF import or native fence extension";
    if(!ext||!strstr(ext,"EGL_EXT_image_dma_buf_import")||
       !strstr(ext,"EGL_ANDROID_native_fence_sync"))return false;
    s->failure="linear GBM GPU buffer allocation failed";
    s->bo=gbm_bo_create(gbm,w,h,GBM_FORMAT_XRGB8888,GBM_BO_USE_LINEAR|GBM_BO_USE_RENDERING);
    if(!s->bo||gbm_bo_get_plane_count(s->bo)!=1||gbm_bo_get_modifier(s->bo)!=0)return false;
    s->dma=gbm_bo_get_fd(s->bo);
    if(s->dma<0)return false;
    EGLint attrs[]={EGL_WIDTH,(EGLint)w,EGL_HEIGHT,(EGLint)h,
        EGL_LINUX_DRM_FOURCC_EXT,RF_XRGB8888,EGL_DMA_BUF_PLANE0_FD_EXT,s->dma,
        EGL_DMA_BUF_PLANE0_PITCH_EXT,(EGLint)gbm_bo_get_stride(s->bo),
        EGL_DMA_BUF_PLANE0_OFFSET_EXT,(EGLint)gbm_bo_get_offset(s->bo,0),EGL_NONE};
    s->failure="EGLImage DMA-BUF import failed";
    s->image=eglCreateImageKHR(s->display,EGL_NO_CONTEXT,EGL_LINUX_DMA_BUF_EXT,0,attrs);
    if(s->image==EGL_NO_IMAGE_KHR)return false;
    s->failure="EGLImage GPU framebuffer setup failed";
    if(version==2){
        PROC(PFNGLEGLIMAGETARGETTEXTURE2DOESPROC,glEGLImageTargetTexture2DOES);
        if(!glEGLImageTargetTexture2DOES)return false;
        GLint oldtex,oldfbo;
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&oldtex);
        glGetIntegerv(GL_FRAMEBUFFER_BINDING,&oldfbo);
        glGenTextures(1,&s->texture);
        glBindTexture(GL_TEXTURE_2D,s->texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glEGLImageTargetTexture2DOES(GL_TEXTURE_2D,(GLeglImageOES)s->image);
        glGenFramebuffers(1,&s->fbo);
        glBindFramebuffer(GL_FRAMEBUFFER,s->fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,s->texture,0);
        bool ok=s->texture&&s->fbo&&glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
        glBindFramebuffer(GL_FRAMEBUFFER,(GLuint)oldfbo);
        glBindTexture(GL_TEXTURE_2D,(GLuint)oldtex);
        s->w=w;s->h=h;return ok;
    }
    if(!glEGLImageTargetRenderbufferStorageOES)return false;
    GLint oldrb, olddraw;
    glGetIntegerv(GL_RENDERBUFFER_BINDING,&oldrb);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&olddraw);
    glGenRenderbuffers(1,&s->rb);glBindRenderbuffer(GL_RENDERBUFFER,s->rb);
    glEGLImageTargetRenderbufferStorageOES(GL_RENDERBUFFER,(GLeglImageOES)s->image);
    glGenFramebuffers(1,&s->fbo);glBindFramebuffer(GL_DRAW_FRAMEBUFFER,s->fbo);
    glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_RENDERBUFFER,s->rb);
    bool ok=s->rb&&s->fbo&&glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)olddraw);
    glBindRenderbuffer(GL_RENDERBUFFER,(GLuint)oldrb);
    s->w=w;s->h=h;return ok;
}

/* GLES2 can copy the completed GPU framebuffer directly into the existing
 * EGLImage texture; no map, CPU readback, texture allocation per frame or
 * context change. Preserve the active unit, binding and bound framebuffer. */
static bool copy_gles2(GLuint tex,unsigned w,unsigned h){
    GLint oldfbo,oldtex,samples;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING,&oldfbo);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&oldtex);
    glBindFramebuffer(GL_FRAMEBUFFER,0);
    glGetIntegerv(GL_SAMPLES,&samples);
    bool ok=!samples&&glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    if(ok){
        glBindTexture(GL_TEXTURE_2D,tex);
        glCopyTexSubImage2D(GL_TEXTURE_2D,0,0,0,0,0,(GLsizei)w,(GLsizei)h);
        glBindTexture(GL_TEXTURE_2D,(GLuint)oldtex);
    }
    glBindFramebuffer(GL_FRAMEBUFFER,(GLuint)oldfbo);
    return ok;
}

/* The exact GLES3 default-framebuffer capture path, reusable in host
 * tests against a real GLideN64 framebuffer. Never CPU-read or wait. */
static bool copy_gles3(GLuint fbo,unsigned w,unsigned h){
    GLint read,draw,readbuf,samples;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&read);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING,&draw);
    GLboolean scissor=glIsEnabled(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER,0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,0);
    glGetIntegerv(GL_READ_BUFFER,&readbuf);
    glGetIntegerv(GL_SAMPLES,&samples);
    bool ok=readbuf==GL_BACK && !samples;
    if(ok){
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,fbo);
        if(scissor)glDisable(GL_SCISSOR_TEST);
        glBlitFramebuffer(0,0,(GLint)w,(GLint)h,0,0,(GLint)w,(GLint)h,GL_COLOR_BUFFER_BIT,GL_NEAREST);
        if(scissor)glEnable(GL_SCISSOR_TEST);
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER,(GLuint)draw);
    return ok;
}
static uint64_t mirror_now_ns(void){
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t))return 0;
    return (uint64_t)t.tv_sec*1000000000ull+(uint64_t)t.tv_nsec;
}
static uint64_t mirror_next_serial(uint64_t prev){
    uint64_t now=mirror_now_ns();
    return now>prev?now:prev+1;
}

void ra_reflection_capture(struct ra_reflection **state,struct gbm_device *gbm,unsigned w,unsigned h){
    if(!*state){
        /* Fast path when disabled: only getenv, no allocation/GL/external IO. */
        if(!getenv("BANANA_REFLECTION_FD"))return;
        struct ra_reflection *s=calloc(1,sizeof *s);
        if(!s)return;
        *state=s;s->socket=endpoint();s->dma=s->fence=-1;
        s->image=EGL_NO_IMAGE_KHR;
        s->failure="invalid inherited reflection socket";
        if(s->socket<0||!setup(s,gbm,w,h)){stop(s);return;}
    }
    struct ra_reflection *s=*state;
    if(s->stopped||!idle(s))return;
    s->failure="EGL context changed";
    if(s->context!=eglGetCurrentContext()||s->display!=eglGetCurrentDisplay()||s->w!=w||s->h!=h||
       s->serial==UINT64_MAX){stop(s);return;}
    PROC(PFNEGLCREATESYNCKHRPROC,eglCreateSyncKHR);
    PROC(PFNEGLDESTROYSYNCKHRPROC,eglDestroySyncKHR);
    PROC(PFNEGLDUPNATIVEFENCEFDANDROIDPROC,eglDupNativeFenceFDANDROID);
    s->failure="native fence procedures unavailable";
    if(!eglCreateSyncKHR||!eglDestroySyncKHR||!eglDupNativeFenceFDANDROID){stop(s);return;}

    bool copied=s->gles==2?copy_gles2(s->texture,w,h):copy_gles3(s->fbo,w,h);
    s->failure="unsupported default GLES framebuffer copy";
    if(!copied){stop(s);return;}
    const EGLint attrs[]={EGL_NONE};
    EGLSyncKHR sync=eglCreateSyncKHR(s->display,EGL_SYNC_NATIVE_FENCE_ANDROID,attrs);
    s->failure="native fence creation failed";
    if(sync==EGL_NO_SYNC_KHR){stop(s);return;}
    glFlush();
    s->fence=eglDupNativeFenceFDANDROID(s->display,sync);
    eglDestroySyncKHR(s->display,sync);
    if(s->fence<0){stop(s);return;}
    s->serial=mirror_next_serial(s->serial);
    struct rf_packet p={.magic=RF_MAGIC,.kind=RF_FRAME,.slot=0,.width=w,.height=h,
      .stride=gbm_bo_get_stride(s->bo),.offset=gbm_bo_get_offset(s->bo,0),.fourcc=RF_XRGB8888,
      .serial=s->serial,.modifier=0};
    int sent=rf_send(s->socket,&p,s->dma,s->fence);
    if(sent==1){s->pending=p.serial; if(!s->sent_once){s->sent_once=true;fprintf(stderr,"MikeOS N64 mirror: fenced frame %ux%u GLES%d\n",w,h,s->gles);}}
    else if(sent<0){s->failure="owner socket closed or invalid";stop(s);}
}

void ra_reflection_destroy(struct ra_reflection **state){
    struct ra_reflection *s=*state;if(!s)return;*state=NULL;
    /* Keep the inherited endpoint; a new EGL context or DD cartridge process can reconnect. */
    /* No writes after teardown; receiver's duplicated DMA-BUF keeps its
     * allocation alive until its own import and GPU commands finish. */
    if(s->socket>=0)close(s->socket);
    if(s->fence>=0)close(s->fence);
    if(s->context==eglGetCurrentContext()&&s->context!=EGL_NO_CONTEXT){
        if(s->fbo)glDeleteFramebuffers(1,&s->fbo);
        if(s->rb)glDeleteRenderbuffers(1,&s->rb);
        if(s->texture)glDeleteTextures(1,&s->texture);
    }
    PROC(PFNEGLDESTROYIMAGEKHRPROC,eglDestroyImageKHR);
    if(s->image!=EGL_NO_IMAGE_KHR&&eglDestroyImageKHR)eglDestroyImageKHR(s->display,s->image);
    if(s->dma>=0)close(s->dma);
    if(s->bo)gbm_bo_destroy(s->bo);
    free(s);
}
