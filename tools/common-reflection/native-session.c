/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "frame-transport.h"
#include "ui-lifecycle.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <stdint.h>
#include <stdio.h>

/* Build alongside kms-output.c and egl-import.c. Display owner calls the
 * restore API before destruction, and passes its existing master only. */
struct rf_display;
struct rf_display *rf_display_open(int,uint32_t,uint32_t,uint32_t);
GLuint rf_display_begin(struct rf_display*);
int rf_display_seal(struct rf_display*);
int rf_display_present(struct rf_display*,void*);
void rf_display_flipped(struct rf_display*);
void rf_display_drop(struct rf_display*);
EGLImageKHR rf_import(EGLDisplay,const struct rf_packet*,int,int,GLuint);

struct rf_session {
    struct rf_display* display;
    int socket, flip_cookie;
    uint32_t w,h;
    GLuint program, snapshot_program, vao, game, hud, snapshot, snapshot_fbo;
    EGLImageKHR image;
    struct rf_packet loan;
    struct rf_ui ui;
    bool ack,drawn,broken;
    bool has_ripple;
    uint64_t wave_start;
    float ripple_x, ripple_y;
};
/* Linear DMA-BUF row zero is the top DRM scanout row on RG DS. Preserve
 * the CPU HUD's top-down row order; game reflection is separate. */
static inline size_t rf_hud_scanout_index(size_t i){return i;}
enum { RF_SNAPSHOT_W=160, RF_SNAPSHOT_H=120 };
static const char *rf_vertex=
    "#version 300 es\nvoid main(){vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);gl_Position=vec4(p*2.-1.,0.,1.);}";
static const char *rf_snapshot_fragment=
    "#version 300 es\nprecision highp float;uniform sampler2D game;out vec4 color;"
    "void main(){color=texture(game,gl_FragCoord.xy/vec2(160.,120.));}";
static GLuint compile(GLenum kind,const char* source){
    GLuint sh=glCreateShader(kind);glShaderSource(sh,1,&source,NULL);glCompileShader(sh);
    int good=0;glGetShaderiv(sh,GL_COMPILE_STATUS,&good);
    if(!good){glDeleteShader(sh);return 0;}return sh;
}
static GLuint link_program(const char* fragment){
    GLuint vs=compile(GL_VERTEX_SHADER,rf_vertex),fs=compile(GL_FRAGMENT_SHADER,fragment);
    if(!vs||!fs){if(vs)glDeleteShader(vs);if(fs)glDeleteShader(fs);return 0;}
    GLuint program=glCreateProgram();glAttachShader(program,vs);glAttachShader(program,fs);glLinkProgram(program);
    glDeleteShader(vs);glDeleteShader(fs);
    int ok=0;glGetProgramiv(program,GL_LINK_STATUS,&ok);
    if(!ok){glDeleteProgram(program);return 0;}return program;
}
static void rf_linear_filter(void){
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
}
static bool rf_snapshot_init(struct rf_session* s){
    s->snapshot_program=link_program(rf_snapshot_fragment);
    if(!s->snapshot_program)return false;
    glGenTextures(1,&s->snapshot);glBindTexture(GL_TEXTURE_2D,s->snapshot);
    glTexStorage2D(GL_TEXTURE_2D,1,GL_RGBA8,RF_SNAPSHOT_W,RF_SNAPSHOT_H);
    rf_linear_filter();
    glGenFramebuffers(1,&s->snapshot_fbo);glBindFramebuffer(GL_FRAMEBUFFER,s->snapshot_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,s->snapshot,0);
    return glGetError()==GL_NO_ERROR&&glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
}
static bool rf_snapshot_draw(struct rf_session* s,GLuint output){
    // The imported source is immutable and fenced by the owner. No producer
    // wait, CPU pixel access or new top render. Sample just 160x120 once.
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,s->game);rf_linear_filter();
    glBindFramebuffer(GL_FRAMEBUFFER,s->snapshot_fbo);
    glViewport(0,0,RF_SNAPSHOT_W,RF_SNAPSHOT_H);
    glBindVertexArray(s->vao);glUseProgram(s->snapshot_program);
    glUniform1i(glGetUniformLocation(s->snapshot_program,"game"),0);
    glDrawArrays(GL_TRIANGLES,0,3);
    glBindFramebuffer(GL_FRAMEBUFFER,output);glViewport(0,0,(int)s->w,(int)s->h);
    glActiveTexture(GL_TEXTURE0);glBindTexture(GL_TEXTURE_2D,s->snapshot);
    return glGetError()==GL_NO_ERROR;
}
bool rf_session_open(struct rf_session* s,int drm,int socket,uint32_t crtc,uint32_t w,uint32_t h,
                     uint64_t ms,const char* fragment){
    memset(s,0,sizeof *s);s->socket=socket;
    s->w=w;s->h=h;s->ui.activity_ms=ms;
    s->display=rf_display_open(drm,crtc,w,h);
    if(!s->display)return false;
    s->program=link_program(fragment);
    if(!s->program)goto fail;
    glGenVertexArrays(1,&s->vao);glGenTextures(1,&s->game);glGenTextures(1,&s->hud);
    if(rf_snapshot_init(s))return true;
fail:
    rf_display_drop(s->display);s->display=NULL;return false;
}
static void discard_image(struct rf_session* s){
    if(s->image!=EGL_NO_IMAGE_KHR){
        PFNEGLDESTROYIMAGEKHRPROC rm=(PFNEGLDESTROYIMAGEKHRPROC)eglGetProcAddress("eglDestroyImageKHR");
        if(rm)rm(eglGetCurrentDisplay(),s->image);
        s->image=EGL_NO_IMAGE_KHR;
    }
}
bool rf_session_touch(struct rf_session* s,enum rf_event ev,uint64_t ms,int x,int y){
    bool ripple=false;
    bool consume=rf_ui_event(&s->ui,ev,ms,x,y,&ripple);
    if(ripple){
        s->has_ripple=true;s->wave_start=ms;
        s->ripple_x=(float)x/s->w;s->ripple_y=(float)(s->h-y)/s->h;
    }
    return consume;
}
/* Draw from the same-frame GPU loan. hud_pixels is optional RGBA UI-only
 * data in texture row order, refreshed only on dirty UI, never game pixels.
 * 1: GPU is active; 0: awaiting valid producer; -1: restore CPU route. */
int rf_session_tick(struct rf_session* s,uint64_t ms,bool hud_visible,const void* hud_pixels){
    if(!s->display||s->broken)return -1;
    if(s->drawn&&!s->flip_cookie)rf_display_flipped(s->display);
    if(s->loan.serial&&!s->ack){
        int r=rf_display_present(s->display,&s->flip_cookie);
        if(r<0)goto fallback;
        if(r==0)return s->drawn?1:0;
        s->ack=true;
        if(r==1){s->flip_cookie=1;s->drawn=true;}
        else goto fallback;
    }
    if(s->ack){
        discard_image(s);
        struct rf_packet ack={.magic=RF_MAGIC,.kind=RF_RELEASE,.slot=s->loan.slot,.serial=s->loan.serial};
        int r=rf_send(s->socket,&ack,-1,-1);
        if(r<0)goto fallback;
        if(!r)return s->drawn?1:0;
        s->ack=false;s->loan.serial=0;
    }
    if(s->flip_cookie)return s->drawn?1:0;
    struct rf_packet pkt;int fds[2];
    int r=rf_receive(s->socket,&pkt,fds);
    if(r<0)goto fallback;
    if(!r)return s->drawn?1:0;
    if(fds[0]<0)goto fallback;
    GLuint output=rf_display_begin(s->display);
    if(!output){close(fds[0]);if(fds[1]>=0)close(fds[1]);goto fallback;}
    s->loan=pkt;
    glActiveTexture(GL_TEXTURE0);
    s->image=rf_import(eglGetCurrentDisplay(),&pkt,fds[0],fds[1],s->game);
    if(s->image==EGL_NO_IMAGE_KHR)goto fallback;
    if(!rf_snapshot_draw(s,output))goto fallback;
    glBindVertexArray(s->vao);glUseProgram(s->program);
    glUniform1i(glGetUniformLocation(s->program,"game"),0);
    glUniform1i(glGetUniformLocation(s->program,"hud"),1);
    glUniform1i(glGetUniformLocation(s->program,"show_hud"),hud_visible);
    glUniform2f(glGetUniformLocation(s->program,"output_size"),(float)s->w,(float)s->h);
    float age=(s->has_ripple&&ms>=s->wave_start&&ms-s->wave_start<750)?(float)(ms-s->wave_start)*.001f:-1.0f;
    glUniform3f(glGetUniformLocation(s->program,"ripple"),s->ripple_x,s->ripple_y,age);
    if(hud_visible){
        glActiveTexture(GL_TEXTURE1);glBindTexture(GL_TEXTURE_2D,s->hud);
        if(hud_pixels)glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,s->w,s->h,0,GL_RGBA,GL_UNSIGNED_BYTE,hud_pixels);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_NEAREST);
    }
    glDrawArrays(GL_TRIANGLES,0,3);
    if(glGetError()!=GL_NO_ERROR||rf_display_seal(s->display))goto fallback;
    return s->drawn?1:0;
fallback:
    s->broken=true;
    /* Never ACK a failed render: when the descriptor closes, producer
     * retains the single borrowed slot until game exit. */
    return -1;
}
void rf_session_drop(struct rf_session* s){
    if(s->display){
        discard_image(s);
        rf_display_drop(s->display);s->display=NULL;
    }
    if(s->socket>=0){close(s->socket);s->socket=-1;}
}
