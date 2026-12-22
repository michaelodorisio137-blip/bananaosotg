/* SPDX-License-Identifier: GPL-3.0-or-later
 * Same-owner scanout helper. The menu keeps its existing DRM master and
 * leased top screen. This adapter only creates buffer objects, never a
 * new lease or modeset. The display owner must gate its CPU present on
 * this adapter's state, and restore its own framebuffer before destroy.
 */
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <poll.h>
#include <gbm.h>
#include <xf86drmMode.h>
#include <drm_fourcc.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>

struct rf_output {
    struct gbm_bo *bo;
    EGLImageKHR image;
    GLuint tex, fbo;
    uint32_t fb;
};
struct rf_display {
    int drm; /* borrowed; must outlive this struct */
    int ready;
    uint32_t crtc;
    struct gbm_device* gbm;
    EGLDisplay egl;
    EGLContext ctx;
    struct rf_output pair[2];
    int showing, pending, rendering;
};

static void rf_output_drop(struct rf_display* d,struct rf_output* b){
    if(b->fb)drmModeRmFB(d->drm,b->fb);
    if(b->fbo)glDeleteFramebuffers(1,&b->fbo);
    if(b->tex)glDeleteTextures(1,&b->tex);
    if(b->image!=EGL_NO_IMAGE_KHR){
        PFNEGLDESTROYIMAGEKHRPROC rm=(PFNEGLDESTROYIMAGEKHRPROC)eglGetProcAddress("eglDestroyImageKHR");
        if(rm)rm(d->egl,b->image);
    }
    if(b->bo)gbm_bo_destroy(b->bo);
    memset(b,0,sizeof *b);
}
static bool rf_output_make(struct rf_display* d,struct rf_output* b,uint32_t w,uint32_t h){
    PFNEGLCREATEIMAGEKHRPROC img=(PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
    PFNGLEGLIMAGETARGETTEXTURE2DOESPROC target=(PFNGLEGLIMAGETARGETTEXTURE2DOESPROC)eglGetProcAddress("glEGLImageTargetTexture2DOES");
    if(!img||!target)return false;
    b->bo=gbm_bo_create(d->gbm,w,h,GBM_FORMAT_XRGB8888,GBM_BO_USE_SCANOUT|GBM_BO_USE_RENDERING|GBM_BO_USE_LINEAR);
    if(!b->bo)return false;
    if(gbm_bo_get_modifier(b->bo)!=DRM_FORMAT_MOD_LINEAR || gbm_bo_get_plane_count(b->bo)!=1)return false;
    uint32_t handles[4]={gbm_bo_get_handle(b->bo).u32};
    uint32_t pitches[4]={gbm_bo_get_stride(b->bo)};
    uint32_t offsets[4]={gbm_bo_get_offset(b->bo,0)};
    if(!handles[0]||!pitches[0]||drmModeAddFB2(d->drm,w,h,DRM_FORMAT_XRGB8888,handles,pitches,offsets,&b->fb,0))return false;
    int fd=gbm_bo_get_fd(b->bo);
    if(fd<0)return false;
    EGLint a[]={EGL_WIDTH,(EGLint)w,EGL_HEIGHT,(EGLint)h,EGL_LINUX_DRM_FOURCC_EXT,DRM_FORMAT_XRGB8888,
        EGL_DMA_BUF_PLANE0_FD_EXT,fd,EGL_DMA_BUF_PLANE0_PITCH_EXT,(EGLint)pitches[0],
        EGL_DMA_BUF_PLANE0_OFFSET_EXT,(EGLint)offsets[0],EGL_NONE};
    b->image=img(d->egl,EGL_NO_CONTEXT,EGL_LINUX_DMA_BUF_EXT,0,a);close(fd);
    if(b->image==EGL_NO_IMAGE_KHR)return false;
    glGenTextures(1,&b->tex);glBindTexture(GL_TEXTURE_2D,b->tex);target(GL_TEXTURE_2D,(GLeglImageOES)b->image);
    glGenFramebuffers(1,&b->fbo);glBindFramebuffer(GL_FRAMEBUFFER,b->fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,b->tex,0);
    return glGetError()==GL_NO_ERROR&&glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
}
void rf_display_drop(struct rf_display* d){
    if(!d)return;
    /* Owner drained old page flip and restored its CPU framebuffer first. */
    if(d->ready>=0)close(d->ready);
    if(d->egl!=EGL_NO_DISPLAY&&d->ctx!=EGL_NO_CONTEXT){
        eglMakeCurrent(d->egl,EGL_NO_SURFACE,EGL_NO_SURFACE,d->ctx);
        for(unsigned i=0;i<2;++i)rf_output_drop(d,&d->pair[i]);
        eglMakeCurrent(d->egl,EGL_NO_SURFACE,EGL_NO_SURFACE,EGL_NO_CONTEXT);
        eglDestroyContext(d->egl,d->ctx);
    }
    if(d->egl!=EGL_NO_DISPLAY)eglTerminate(d->egl);
    if(d->gbm)gbm_device_destroy(d->gbm);
    free(d);
}
struct rf_display* rf_display_open(int drm,uint32_t crtc,uint32_t w,uint32_t h){
    if(drm<0||!crtc||!w||w>4096||!h||h>4096)return NULL;
    struct rf_display* d=calloc(1,sizeof *d);
    if(!d)return NULL;
    d->drm=drm;d->crtc=crtc;d->ready=d->showing=d->pending=d->rendering=-1;
    d->gbm=gbm_create_device(drm);
    if(!d->gbm)goto bad;
    PFNEGLGETPLATFORMDISPLAYEXTPROC platform=(PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    if(!platform)goto bad;
    d->egl=platform(EGL_PLATFORM_GBM_KHR,d->gbm,NULL);
    if(d->egl==EGL_NO_DISPLAY||!eglInitialize(d->egl,NULL,NULL)||!eglBindAPI(EGL_OPENGL_ES_API))goto bad;
    const char* ext=eglQueryString(d->egl,EGL_EXTENSIONS);
    if(!ext||!strstr(ext,"EGL_KHR_surfaceless_context")||!strstr(ext,"EGL_EXT_image_dma_buf_import")||
       !strstr(ext,"EGL_ANDROID_native_fence_sync"))goto bad;
    EGLint need[]={EGL_RENDERABLE_TYPE,EGL_OPENGL_ES3_BIT_KHR,EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_NONE};
    EGLConfig config;EGLint n=0;
    if(!eglChooseConfig(d->egl,need,&config,1,&n)||!n)goto bad;
    EGLint attr[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    d->ctx=eglCreateContext(d->egl,config,EGL_NO_CONTEXT,attr);
    if(d->ctx==EGL_NO_CONTEXT||!eglMakeCurrent(d->egl,EGL_NO_SURFACE,EGL_NO_SURFACE,d->ctx))goto bad;
    for(unsigned i=0;i<2;++i)if(!rf_output_make(d,&d->pair[i],w,h))goto bad;
    return d;
bad:
    rf_display_drop(d);return NULL;
}
/* Return the GPU drawing target also handed directly to KMS, or 0/busy.
 * No CPU pixel copy, glReadPixels, glFinish, or back-pressure on the core. */
GLuint rf_display_begin(struct rf_display* d){
    if(!d||d->pending>=0||d->rendering>=0)return 0;
    if(!eglMakeCurrent(d->egl,EGL_NO_SURFACE,EGL_NO_SURFACE,d->ctx))return 0;
    d->rendering=d->showing==0?1:0;
    glBindFramebuffer(GL_FRAMEBUFFER,d->pair[d->rendering].fbo);
    return d->pair[d->rendering].fbo;
}
int rf_display_seal(struct rf_display* d){
    if(!d||d->rendering<0||d->ready>=0)return -1;
    PFNEGLCREATESYNCKHRPROC make=(PFNEGLCREATESYNCKHRPROC)eglGetProcAddress("eglCreateSyncKHR");
    PFNEGLDESTROYSYNCKHRPROC drop=(PFNEGLDESTROYSYNCKHRPROC)eglGetProcAddress("eglDestroySyncKHR");
    PFNEGLDUPNATIVEFENCEFDANDROIDPROC export_fence=(PFNEGLDUPNATIVEFENCEFDANDROIDPROC)eglGetProcAddress("eglDupNativeFenceFDANDROID");
    if(!make||!drop||!export_fence)return -1;
    EGLSyncKHR fence=make(d->egl,EGL_SYNC_NATIVE_FENCE_ANDROID,NULL);
    if(fence==EGL_NO_SYNC_KHR)return -1;
    glFlush();
    d->ready=export_fence(d->egl,fence);drop(d->egl,fence);
    return d->ready>=0?0:-1;
}
/* Return 1: source read completed, present accepted, caller may ACK.
 * Return 0: wait for output fence; 2: source finished but flip rejected
 * (caller may ACK and restore old path); -1: hard failure, no ACK. */
int rf_display_present(struct rf_display* d,void* cookie){
    if(!d||d->ready<0||d->rendering<0||d->pending>=0)return -1;
    struct pollfd p={d->ready,POLLIN,0};
    int n=poll(&p,1,0);if(n<0)return errno==EINTR?0:-1;
    if(!n)return 0;
    if(!(p.revents&POLLIN))return -1;
    close(d->ready);d->ready=-1;
    int frame=d->rendering;d->rendering=-1;
    if(drmModePageFlip(d->drm,d->crtc,d->pair[frame].fb,DRM_MODE_PAGE_FLIP_EVENT,cookie))return 2;
    d->pending=frame;
    return 1;
}
/* Owner's DRM event handler calls this only for the bottom flip cookie. */
void rf_display_flipped(struct rf_display* d){
    if(d && d->pending>=0){d->showing=d->pending;d->pending=-1;}
}
