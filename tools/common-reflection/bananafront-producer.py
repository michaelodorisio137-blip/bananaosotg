#!/usr/bin/env python3
"""Opt-in, one top framebuffer loan to a bottom GPU consumer. No default route changes."""
from pathlib import Path
import sys
root=Path(sys.argv[1])
p=root/"src/kms.c";s=p.read_text()
def edit(old,new,n=1):
    global s
    assert s.count(old)==n,(old,s.count(old))
    s=s.replace(old,new)
s='#include <fcntl.h>\n#include "az-reflection-transport.h"\n'+s
edit('#define NBUF 3','#define NBUF 4\n#define NBUF_DEFAULT 3')
at='static uint32_t prop(uint32_t obj, uint32_t type, const char* name)'
edit(at,'''/* The firmware owner may pass one authenticated, inherited socket. This
 * loan actual completed scanout (CPU raster or existing GPU shader output). */
static int rf_fd=-1, rf_held=-1;
/* Input and output are independent pools. Reallocation of one pool cannot
 * release a borrowed slot in the other. The exported DMA-BUF retains old
 * storage after its owner handle is freed; a new generation may reuse an index. */
static uint64_t rf_held_generation, rf_b_generation, rf_out_generation;
static bool rf_held_shader, rf_pending_shader, rf_shown_shader;
static struct rf_slot_pool rf_pool;
static void rf_open(void){
    const char* p=getenv("BANANA_REFLECTION_FD");
    if(!p||!*p)return;
    char* end=NULL;long fd=strtol(p,&end,10);
    int type=0;socklen_t length=sizeof type;
    if(!*end&&fd>=3&&fd<=0x7fffffff&&
       getsockopt((int)fd,SOL_SOCKET,SO_TYPE,&type,&length)==0&&type==SOCK_SEQPACKET){
        rf_fd=(int)fd;fcntl(rf_fd,F_SETFD,FD_CLOEXEC);
    }
}
static void rf_pump(void){
    if(rf_fd<0)return;
    struct rf_packet msg;int fds[2];
    for(int i=0;i<4;++i){
        int r=rf_receive(rf_fd,&msg,fds);if(r==0)break;
        if(r<0){close(rf_fd);rf_fd=-1;break;}
        if(fds[0]>=0)close(fds[0]);
        if(fds[1]>=0)close(fds[1]);
        if(rf_release(&rf_pool,&msg))rf_held=-1;
    }
}
static int rf_maxbuf(void){return rf_fd>=0||rf_held>=0?NBUF:NBUF_DEFAULT;}
static bool rf_busy(int i,bool shader){
    return rf_held==i&&rf_held_shader==shader&&
        rf_held_generation==(shader?rf_out_generation:rf_b_generation);
}
static int rf_choose(bool shader,int shown,int pending){
    const buf_t *pool=shader?K.out:K.b;
    for(int i=0;i<rf_maxbuf();++i)
        if(pool[i].fb&&i!=shown&&i!=pending&&!rf_busy(i,shader))return i;
    return -1;
}
static void rf_frame(void){
    rf_pump();
    if(rf_fd<0||!K.leased||K.shown<0||rf_held>=0)return;
    const bool shader=rf_shown_shader;
    const int i=shader?K.out_shown:K.shown;
    if(i<0||i>=NBUF)return;
    const buf_t* b=shader?&K.out[i]:&K.b[i];
    /* Do not stretch a partial shader destination (not a full scanout)
     * Preserve the prior unshaded path. Fixed NES/classic 320x240 at exact 2x is panel-sized here. */
    if(shader&&(b->w!=K.mode.hdisplay||b->h!=K.mode.vdisplay))return;
    if(!b->fb)return;
    if(b->fmt!=RF_RGB565&&b->fmt!=RF_XRGB8888)return;
    int dma=-1;
    if(drmPrimeHandleToFD(K.fd,b->handle,DRM_CLOEXEC,&dma))return;
    uint64_t serial=0;int slot=rf_allocate(&rf_pool,&serial);
    if(slot>=0){
        struct rf_packet msg={RF_MAGIC,RF_FRAME_READY,(uint32_t)slot,b->w,b->h,b->pitch,0,b->fmt,serial,0};
        /* Completed page-flip event proves the top GPU's IN_FENCE/implicit
         * sync already resolved. No glFinish, client wait or CPU readback. */
        if(rf_send(rf_fd,&msg,dma,-1)==1){
            rf_held=i;rf_held_shader=shader;
            rf_held_generation=shader?rf_out_generation:rf_b_generation;
        }
        else rf_pool.serial[slot]=0;
    }
    close(dma);
}

'''+at)
# Preserve default memory use; the fourth slot exists only for the inherited-lending route.
edit('    const char* l = getenv("BANANA_DRM_LEASE_FD");','    rf_open();\n    const char* l = getenv("BANANA_DRM_LEASE_FD");')
edit('    for (int i = 0; i < NBUF; i++)\n','    for (int i = 0; i < rf_maxbuf(); i++)\n',2)
# Keep output pool at three entries without reflection; loan route has four.
# Both generations change only when their own pool is retired.
edit('    for (int i = 0; i < NBUF; i++) freebuf(&K.b[i]);\n    K.shown = K.drawing = -1;', '    ++rf_b_generation;\n    rf_shown_shader=false;\n    for (int i = 0; i < NBUF; i++) freebuf(&K.b[i]);\n    K.shown = K.drawing = -1;')
edit('    for (int i = 0; i < NBUF; i++) freebuf(&K.out[i]);\n    K.out_shown = K.out_pending = -1;', '    ++rf_out_generation;\n    for (int i = 0; i < NBUF; i++) freebuf(&K.out[i]);\n    K.out_shown = K.out_pending = -1;')
edit('int k = 0;\n        while (k == K.shown || k == K.pending) k++;','rf_pump();\n        int k=rf_choose(false,K.shown,K.pending);\n        if(k<0)return NULL;')
edit('int k = 0;\n    while (k == K.shown || k == K.pending) k++;','rf_pump();\n    int k=rf_choose(false,K.shown,K.pending);\n    if(k<0)return NULL;')
edit('o = 0;\n            while (o == K.out_shown || o == K.out_pending) o++;','rf_pump();\n            o=rf_choose(true,K.out_shown,K.out_pending);\n            if(o<0){drmModeAtomicFree(r);return false;}')
# Record the plane actually committed, not K.shader's later setting.
edit('    int fence = -1;\n    if (K.shader', '    int fence = -1;\n    bool submitted_shader=false;\n    if (K.shader')
edit('            add_plane_out(r, &K.out[o]);','            add_plane_out(r, &K.out[o]);\n            submitted_shader=true;')
edit('    K.pending = k;\n    K.drawing = -1;', '    K.pending = k;\n    rf_pending_shader=submitted_shader;\n    K.drawing = -1;')
edit('    K.last_flip = bf_now_ms();','    K.last_flip = bf_now_ms();\n    rf_shown_shader=rf_pending_shader;\n    rf_frame();')
p.write_text(s)
(root/"src/az-reflection-transport.h").write_text(Path(__file__).with_name("frame-transport.h").read_text())
