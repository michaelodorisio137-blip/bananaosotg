/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "frame-transport.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

/* Consumer context is current. No map, pixel copy or readback; the driver
 * imports the producer's linear buffer, then queues a GPU-side fence wait.
 * Caller must keep the source slot until GPU draw completion; then ACK it.
 * Ownership of both descriptors is transferred, including on errors. */
EGLImageKHR rf_import(EGLDisplay d,const struct rf_packet* a,int dma,int fence,GLuint tex)
{
    EGLImageKHR image=EGL_NO_IMAGE_KHR;
    PFNEGLCREATEIMAGEKHRPROC img=(PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
    PFNEGLDESTROYIMAGEKHRPROC rm=(PFNEGLDESTROYIMAGEKHRPROC)eglGetProcAddress("eglDestroyImageKHR");
    PFNGLEGLIMAGETARGETTEXTURE2DOESPROC bind=(PFNGLEGLIMAGETARGETTEXTURE2DOESPROC)eglGetProcAddress("glEGLImageTargetTexture2DOES");
    PFNEGLCREATESYNCKHRPROC sync=(PFNEGLCREATESYNCKHRPROC)eglGetProcAddress("eglCreateSyncKHR");
    PFNEGLDESTROYSYNCKHRPROC drop=(PFNEGLDESTROYSYNCKHRPROC)eglGetProcAddress("eglDestroySyncKHR");
    PFNEGLWAITSYNCKHRPROC wait=(PFNEGLWAITSYNCKHRPROC)eglGetProcAddress("eglWaitSyncKHR");
    if(dma<0||((a->kind==RF_FRAME)!=(fence>=0))||!tex||!rf_valid_frame(a)||!img||!rm||!bind||(fence>=0&&(!sync||!drop||!wait)))goto done;
    const char *ext=eglQueryString(d,EGL_EXTENSIONS);
    if(!ext||!strstr(ext,"EGL_EXT_image_dma_buf_import")||
       (fence>=0&&(!strstr(ext,"EGL_ANDROID_native_fence_sync")||!strstr(ext,"EGL_KHR_wait_sync"))))goto done;
    EGLint attrs[]={EGL_WIDTH,(EGLint)a->width,EGL_HEIGHT,(EGLint)a->height,
        EGL_LINUX_DRM_FOURCC_EXT,(EGLint)a->fourcc,
        EGL_DMA_BUF_PLANE0_FD_EXT,dma,EGL_DMA_BUF_PLANE0_PITCH_EXT,(EGLint)a->stride,
        EGL_DMA_BUF_PLANE0_OFFSET_EXT,(EGLint)a->offset,EGL_NONE};
    image=img(d,EGL_NO_CONTEXT,EGL_LINUX_DMA_BUF_EXT,0,attrs);
    if(image==EGL_NO_IMAGE_KHR)goto done;
    if(fence>=0){
    EGLint fattrs[]={EGL_SYNC_NATIVE_FENCE_FD_ANDROID,fence,EGL_NONE};
    EGLSyncKHR ready=sync(d,EGL_SYNC_NATIVE_FENCE_ANDROID,fattrs);
    if(ready==EGL_NO_SYNC_KHR)goto bad;
    fence=-1; /* EGL now owns it */
    EGLBoolean passed=wait(d,ready,0);
    drop(d,ready);
    if(!passed)goto bad;
    }
    glBindTexture(GL_TEXTURE_2D,tex);
    bind(GL_TEXTURE_2D,(GLeglImageOES)image);
    if(glGetError()==GL_NO_ERROR)goto done;
bad:
    rm(d,image);image=EGL_NO_IMAGE_KHR;
done:
    if(dma>=0)close(dma);
    if(fence>=0)close(fence);
    return image;
}
