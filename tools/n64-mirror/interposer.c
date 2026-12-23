/* SPDX-License-Identifier: GPL-3.0-or-later
 * N64-only final KMS EGL swap capture, no hard-coded RA addresses.
 * The exact shipped RA ELF imports these public EGL/GBM APIs dynamically.
 * Keep the UI-owned socket alive across renderer contexts and DD processes.
 * Runtime never reads pixels, waits for a fence, or pins RA's swapchain. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include "ra-reflection.c"

static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static pthread_once_t once=PTHREAD_ONCE_INIT;
static struct gbm_device *device;
static struct ra_reflection *state;
static EGLDisplay display;
static EGLContext context;
static EGLSurface surface;
static EGLint width,height;
static uint64_t next_retry;
static unsigned retry_ms;
static bool warned_missing, warned_setup;
static struct gbm_device *(*real_create)(int);
static void (*real_gbm_destroy)(struct gbm_device*);
static EGLBoolean (*real_swap)(EGLDisplay,EGLSurface);
static EGLBoolean (*real_destroy_surface)(EGLDisplay,EGLSurface);
static EGLBoolean (*real_destroy_context)(EGLDisplay,EGLContext);
static EGLBoolean (*real_terminate)(EGLDisplay);

static void resolve(void){
    real_create=dlsym(RTLD_NEXT,"gbm_create_device");
    real_gbm_destroy=dlsym(RTLD_NEXT,"gbm_device_destroy");
    real_swap=dlsym(RTLD_NEXT,"eglSwapBuffers");
    real_destroy_surface=dlsym(RTLD_NEXT,"eglDestroySurface");
    real_destroy_context=dlsym(RTLD_NEXT,"eglDestroyContext");
    real_terminate=dlsym(RTLD_NEXT,"eglTerminate");
}
static void reset_capture(void){
    ra_reflection_destroy(&state);
    display=EGL_NO_DISPLAY;context=EGL_NO_CONTEXT;surface=EGL_NO_SURFACE;
    width=height=0;next_retry=0;retry_ms=0;warned_setup=false;
}
static void defer_retry(uint64_t now){
    retry_ms=retry_ms?retry_ms*2:125;
    if(retry_ms>2000)retry_ms=2000;
    next_retry=now+(uint64_t)retry_ms*1000000ull;
}
static bool enabled(void){
    /* Scope both the N64 system and explicit wrapper opt-in. */
    const char *n=getenv("BANANA_SYSTEM"),*p=getenv("MIKEOS_N64_GPU_MIRROR");
    return n&&p&&!strcmp(n,"n64")&&!strcmp(p,"1")&&getenv("BANANA_REFLECTION_FD");
}
struct gbm_device *gbm_create_device(int fd){
    pthread_once(&once,resolve);
    struct gbm_device *p=real_create?real_create(fd):NULL;
    if(p&&enabled()){
        pthread_mutex_lock(&lock);
        if(device!=p){reset_capture();device=p;}
        pthread_mutex_unlock(&lock);
    }
    return p;
}
void gbm_device_destroy(struct gbm_device *p){
    pthread_once(&once,resolve);
    pthread_mutex_lock(&lock);
    if(device==p){reset_capture();device=NULL;}
    pthread_mutex_unlock(&lock);
    if(real_gbm_destroy)real_gbm_destroy(p);
}
static void before_swap(EGLDisplay d,EGLSurface s){
    EGLContext c=eglGetCurrentContext();
    if(!device){
        if(!warned_missing){fprintf(stderr,"MikeOS N64 mirror: awaiting KMS GBM device\n");warned_missing=true;}
        return;
    }
    if(c==EGL_NO_CONTEXT||eglGetCurrentDisplay()!=d||eglGetCurrentSurface(EGL_DRAW)!=s)return;
    if(c!=context||d!=display||s!=surface){
        reset_capture();
        display=d;context=c;surface=s;
    }
    uint64_t now=mirror_now_ns();
    if(now<next_retry)return;
    if(!width||!height){
        if(!eglQuerySurface(d,s,EGL_WIDTH,&width)||!eglQuerySurface(d,s,EGL_HEIGHT,&height)||
           width<1||height<1||width>4096||height>4096){width=height=0;defer_retry(now);return;}
    }
    ra_reflection_capture(&state,device,(unsigned)width,(unsigned)height);
    if(state&&state->stopped){
        /* Context/fence/import may not be ready at first swap; do not
         * close inherited FD or poison a later valid context. */
        if(!warned_setup){
            fprintf(stderr,"MikeOS N64 mirror: producer unavailable (%s); retaining socket, retrying\n",
                state->failure?state->failure:"context/frame/fence");
            warned_setup=true;
        }
        ra_reflection_destroy(&state);
        defer_retry(now);
    }else if(state&&state->sent_once){
        retry_ms=0;next_retry=0;warned_setup=false;
    }
}
EGLBoolean eglSwapBuffers(EGLDisplay d,EGLSurface s){
    pthread_once(&once,resolve);
    if(enabled()&&pthread_mutex_trylock(&lock)==0){
        before_swap(d,s);
        pthread_mutex_unlock(&lock);
    }
    return real_swap?real_swap(d,s):EGL_FALSE;
}
EGLBoolean eglDestroySurface(EGLDisplay d,EGLSurface s){
    pthread_once(&once,resolve);
    pthread_mutex_lock(&lock);
    if(display==d&&surface==s)reset_capture();
    pthread_mutex_unlock(&lock);
    return real_destroy_surface?real_destroy_surface(d,s):EGL_FALSE;
}
EGLBoolean eglDestroyContext(EGLDisplay d,EGLContext c){
    pthread_once(&once,resolve);
    pthread_mutex_lock(&lock);
    if(display==d&&context==c)reset_capture();
    pthread_mutex_unlock(&lock);
    return real_destroy_context?real_destroy_context(d,c):EGL_FALSE;
}
EGLBoolean eglTerminate(EGLDisplay d){
    pthread_once(&once,resolve);
    pthread_mutex_lock(&lock);
    if(display==d)reset_capture();
    pthread_mutex_unlock(&lock);
    return real_terminate?real_terminate(d):EGL_FALSE;
}
