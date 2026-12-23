/* Producer lifetime fixture: includes the exact generated KMS loan region/on_flip.
 * Real nonblocking Unix SCM_RIGHTS; DRM PRIME export replaced by a mock descriptor.
 * A completed flip is the only entry point; physical DMA/EGL scanout remains untested. */
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
#include <fcntl.h>
#include <unistd.h>
#include "az-reflection-transport.h"
#define NBUF 4
#define NBUF_DEFAULT 3
#define DRM_CLOEXEC 1
typedef struct { uint32_t handle,fb,pitch,w,h,fmt; } buf_t;
static struct {
    buf_t out[NBUF], b[NBUF];
    int out_shown,out_pending,fd,shown,pending;
    bool leased;
    struct { unsigned hdisplay,vdisplay; } mode;
    double last_flip;
} K;
static int mock_prime_fd;
static unsigned exported, exports;
static int drmPrimeHandleToFD(int fd,uint32_t handle,uint32_t flags,int *dma){
    (void)fd;(void)flags;exported=handle;++exports;
    *dma=dup(mock_prime_fd);
    return *dma<0?-1:0;
}
static double bf_now_ms(void){return 123.0;}
#include "rf-generated.inc"
static struct rf_packet receive_frame(int fd,unsigned handle){
    struct rf_packet p;int fds[2];
    assert(rf_receive(fd,&p,fds)==1);
    assert(p.kind==RF_FRAME_READY&&p.width==640&&p.height==480&&fds[0]>=0&&fds[1]==-1);
    assert(exported==handle);
    assert(fcntl(fds[0],F_GETFD)>=0);
    close(fds[0]);
    return p;
}
static void no_frame(int fd){struct rf_packet p;int fds[2];assert(rf_receive(fd,&p,fds)==0);}
static void ack(int fd,struct rf_packet p){p.kind=RF_RELEASE;assert(rf_send(fd,&p,-1,-1)==1);}
int main(void){
    int sv[2];assert(socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,sv)==0);
    mock_prime_fd=open("/dev/null",O_RDONLY|O_CLOEXEC);assert(mock_prime_fd>=0);
    char fdstring[32];snprintf(fdstring,sizeof fdstring,"%d",sv[0]);assert(setenv("BANANA_REFLECTION_FD",fdstring,1)==0);
    for(int i=0;i<NBUF;++i){
        K.b[i]=(buf_t){(unsigned)(100+i),(unsigned)(200+i),1280,640,480,RF_RGB565};
        K.out[i]=(buf_t){(unsigned)(300+i),(unsigned)(400+i),2560,640,480,RF_XRGB8888};
    }
    K.leased=true;K.mode.hdisplay=640;K.mode.vdisplay=480;K.pending=0;
    K.out_pending=-1;K.shown=-1;K.out_shown=-1;
    assert(rf_maxbuf()==3);rf_open();assert(rf_maxbuf()==4);
    on_flip(0,0,0,0,NULL);
    struct rf_packet old=receive_frame(sv[1],100);
    assert(rf_held==0&&!rf_held_shader&&rf_busy(0,false)&&!rf_busy(0,true));
    assert(rf_choose(false,1,2)==3);
    unsigned previous=exports;
    for(int j=0;j<1000;++j){K.pending=1;on_flip(0,0,0,0,NULL);assert(rf_choose(false,1,2)==3);}
    assert(exports==previous);no_frame(sv[1]);
    struct rf_packet wrong=old;wrong.serial+=1;ack(sv[1],wrong);rf_pump();assert(rf_held==0);
    /* Unrelated output-buffer rebuild cannot release a held input slot. */
    ++rf_out_generation;assert(rf_busy(0,false));
    ack(sv[1],old);K.pending=2;K.out_pending=1;rf_pending_shader=true;
    on_flip(0,0,0,0,NULL);
    struct rf_packet p=receive_frame(sv[1],301);
    assert(p.fourcc==RF_XRGB8888&&p.stride==2560&&rf_held_shader);
    assert(rf_busy(1,true)&&!rf_busy(1,false)&&rf_choose(true,2,0)==3);
    ++rf_b_generation;assert(rf_busy(1,true)&&rf_choose(true,2,0)==3);
    ++rf_out_generation;assert(!rf_busy(1,true)&&rf_choose(true,2,0)==1);
    previous=exports;K.pending=0;K.out_pending=3;on_flip(0,0,0,0,NULL);assert(exports==previous);no_frame(sv[1]);
    /* Old generation remains only loan until matching acknowledgement. */
    ack(sv[1],p);K.pending=1;K.out_pending=2;K.out[2].w=320;
    on_flip(0,0,0,0,NULL);assert(rf_held<0&&exports==previous);no_frame(sv[1]);
    K.pending=2;K.out_pending=3;on_flip(0,0,0,0,NULL);p=receive_frame(sv[1],303);
    close(sv[1]);rf_pump();assert(rf_fd<0&&rf_busy(3,true)&&rf_choose(true,0,1)==2);
    puts("PASS actual generated on_flip: CPU and panel-sized GPU output loan, one SCM_RIGHTS in flight, four slots, independent generations, wrong/old ack, backpressure, partial shader excluded, disconnect retains slot");
    close(mock_prime_fd);return 0;
}
