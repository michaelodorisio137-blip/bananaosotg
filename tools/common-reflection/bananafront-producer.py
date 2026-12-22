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
 * test route is intentionally unavailable for a shader output or core fallback. */
static int rf_fd=-1, rf_held=-1;
static uint64_t rf_held_generation;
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
static bool rf_busy(int i){return rf_held==i&&rf_held_generation==K.gen;}
static void rf_frame(void){
    rf_pump();
    if(rf_fd<0||!K.leased||K.shader||K.shown<0||rf_held>=0)return;
    const buf_t* b=&K.b[K.shown];
    if(b->fmt!=RF_RGB565&&b->fmt!=RF_XRGB8888)return;
    int dma=-1;
    if(drmPrimeHandleToFD(K.fd,b->handle,DRM_CLOEXEC,&dma))return;
    uint64_t serial=0;int slot=rf_allocate(&rf_pool,&serial);
    if(slot>=0){
        struct rf_packet msg={RF_MAGIC,RF_FRAME_READY,(uint32_t)slot,b->w,b->h,b->pitch,0,b->fmt,serial,0};
        if(rf_send(rf_fd,&msg,dma,-1)==1){rf_held=K.shown;rf_held_generation=K.gen;}
        else rf_pool.serial[slot]=0;
    }
    close(dma);
}

'''+at)
# Preserve default memory use; the fourth slot exists only for the inherited-lending route.
edit('    const char* l = getenv("BANANA_DRM_LEASE_FD");','    rf_open();\n    const char* l = getenv("BANANA_DRM_LEASE_FD");')
edit('    for (int i = 0; i < NBUF; i++)\n','    for (int i = 0; i < rf_maxbuf(); i++)\n',2)
edit('for (int i = 0; i < rf_maxbuf(); i++)\n        if (!mkbuf(&K.out[i],','for (int i = 0; i < NBUF_DEFAULT; i++)\n        if (!mkbuf(&K.out[i],')
edit('while (k == K.shown || k == K.pending) k++;','rf_pump();\n        while (k == K.shown || k == K.pending || rf_busy(k)) k++;',2)
edit('    K.last_flip = bf_now_ms();','    K.last_flip = bf_now_ms();\n    rf_frame();')
p.write_text(s)
(root/"src/az-reflection-transport.h").write_text(Path(__file__).with_name("frame-transport.h").read_text())
