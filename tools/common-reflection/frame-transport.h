/* SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef MIKEOS_REFLECTION_TRANSPORT_H
#define MIKEOS_REFLECTION_TRANSPORT_H
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <unistd.h>
#include <sys/socket.h>
#include <errno.h>

enum { RF_MAGIC=0x4d524631, RF_FRAME=1, RF_RELEASE=2, RF_FRAME_READY=3, RF_SLOTS=3 };
enum { RF_XRGB8888=0x34325258, RF_RGB565=0x36314752 };
struct rf_packet {
    uint32_t magic, kind, slot, width, height, stride, offset, fourcc;
    uint64_t serial, modifier;
};
struct rf_slot_pool {
    uint64_t serial[RF_SLOTS], last_serial;
};
static inline int rf_allocate(struct rf_slot_pool* p, uint64_t *serial){
    if(p->last_serial==UINT64_MAX)return -1;
    for(unsigned i=0;i<RF_SLOTS;++i)
        if(!p->serial[i]){*serial=p->serial[i]=++p->last_serial;return (int)i;}
    return -1; /* Drop reflection frame. Never block or consume a gameplay buffer. */
}
static inline bool rf_release(struct rf_slot_pool* p,const struct rf_packet* a){
    if(a->magic!=RF_MAGIC||a->kind!=RF_RELEASE||a->slot>=RF_SLOTS||
       !a->serial||a->serial!=p->serial[a->slot])return false;
    p->serial[a->slot]=0;return true;
}
static inline bool rf_valid_frame(const struct rf_packet* a){
    if(a->magic!=RF_MAGIC||(a->kind!=RF_FRAME&&a->kind!=RF_FRAME_READY)||a->slot>=RF_SLOTS||!a->serial||
       !a->width||a->width>4096||!a->height||a->height>4096||a->modifier!=0)return false;
    unsigned bpp=a->fourcc==RF_XRGB8888?4:a->fourcc==RF_RGB565?2:0;
    return bpp&&a->stride>=a->width*bpp&&!(a->stride%bpp)&&!(a->offset%bpp)&&
        (uint64_t)a->stride*a->height+a->offset<=128u*1024u*1024u;
}
static inline int rf_send(int socket,const struct rf_packet* a,int dma,int fence){
    struct iovec io={(void*)a,sizeof *a};
    union { struct cmsghdr align; char buf[CMSG_SPACE(2*sizeof(int))]; } ancillary={0};
    struct msghdr msg={0};msg.msg_iov=&io;msg.msg_iovlen=1;
    if(fence>=0 || dma>=0){
        if(!rf_valid_frame(a)||dma<0||((a->kind==RF_FRAME)!=(fence>=0))){errno=EINVAL;return -1;}
        int fd[2]={dma,fence};size_t bytes=(fence>=0?2:1)*sizeof(int);
        msg.msg_control=ancillary.buf;msg.msg_controllen=CMSG_SPACE(bytes);
        struct cmsghdr *c=CMSG_FIRSTHDR(&msg);c->cmsg_level=SOL_SOCKET;c->cmsg_type=SCM_RIGHTS;
        c->cmsg_len=CMSG_LEN(bytes);memcpy(CMSG_DATA(c),fd,bytes);
    }else if(a->magic!=RF_MAGIC||a->kind!=RF_RELEASE||a->slot>=RF_SLOTS||!a->serial){
        errno=EINVAL;return -1;
    }
    ssize_t n=sendmsg(socket,&msg,MSG_DONTWAIT|MSG_NOSIGNAL);
    return n==(ssize_t)sizeof *a?1:n<0&&(errno==EAGAIN||errno==EWOULDBLOCK)?0:-1;
}
static inline int rf_receive(int socket,struct rf_packet* a,int out[2]){
    union { struct cmsghdr align; char buf[CMSG_SPACE(2*sizeof(int))]; } ancillary={0};
    struct iovec io={a,sizeof *a};struct msghdr msg={0};
    msg.msg_iov=&io;msg.msg_iovlen=1;msg.msg_control=ancillary.buf;msg.msg_controllen=sizeof ancillary.buf;
    out[0]=out[1]=-1;
    ssize_t n=recvmsg(socket,&msg,MSG_DONTWAIT|MSG_CMSG_CLOEXEC);
    if(n<=0)return n<0&&(errno==EAGAIN||errno==EWOULDBLOCK)?0:-1;
    unsigned got=0;bool records=true;
    for(struct cmsghdr *c=CMSG_FIRSTHDR(&msg);c;c=CMSG_NXTHDR(&msg,c)){
        if(c->cmsg_level!=SOL_SOCKET||c->cmsg_type!=SCM_RIGHTS||c->cmsg_len<CMSG_LEN(0)){records=false;continue;}
        size_t count=(c->cmsg_len-CMSG_LEN(0))/sizeof(int);
        for(size_t i=0;i<count;++i){
            int fd;memcpy(&fd,CMSG_DATA(c)+i*sizeof fd,sizeof fd);
            if(got<2)out[got++]=fd;else{close(fd);records=false;}
        }
    }
    if(records&&n==(ssize_t)sizeof *a&&!(msg.msg_flags&(MSG_TRUNC|MSG_CTRUNC))){
        if(((got==2&&a->kind==RF_FRAME)||(got==1&&a->kind==RF_FRAME_READY))&&rf_valid_frame(a))return 1;
        if(!got&&a->magic==RF_MAGIC&&a->kind==RF_RELEASE&&a->slot<RF_SLOTS&&a->serial)return 1;
    }
    if(out[0]>=0)close(out[0]);
    if(out[1]>=0)close(out[1]);
    out[0]=out[1]=-1;errno=EPROTO;return -1;
}
#endif
