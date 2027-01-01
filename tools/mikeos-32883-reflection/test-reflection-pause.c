#define _GNU_SOURCE
#include "reflection-pause.h"
#include <assert.h>
#include <stdio.h>
#include <fcntl.h>
#include <sys/eventfd.h>
int main(void){
 int pair[2];assert(!socketpair(AF_UNIX,SOCK_SEQPACKET,0,pair));
 int dma=open("/dev/null",O_RDONLY),fence=eventfd(0,EFD_CLOEXEC|EFD_NONBLOCK);assert(dma>=0&&fence>=0);
 struct rf_slot_pool pool={0};struct rf_packet p={.magic=RF_MAGIC,.kind=RF_FRAME,.width=320,.height=240,.stride=1280,.fourcc=RF_XRGB8888,.modifier=0};
 for(unsigned i=0;i<RF_SLOTS;i++){
  int slot=rf_allocate(&pool,&p.serial);assert(slot==(int)i);p.slot=slot;assert(rf_send(pair[0],&p,dma,fence)==1);
 }
 uint64_t serial;assert(rf_allocate(&pool,&serial)<0); /* while off no more capture loan */
 struct rf_discard_state s;rf_discard_init(&s);s.budget=RF_SLOTS;
 assert(rf_discard_stale(pair[1],&s)==0);int fds[2];struct rf_packet ack;
 assert(rf_receive(pair[0],&ack,fds)==0); /* no premature reuse */
 uint64_t signal=1;assert(write(fence,&signal,8)==8);assert(rf_discard_stale(pair[1],&s)==1);
 for(unsigned i=0;i<RF_SLOTS;i++){assert(rf_receive(pair[0],&ack,fds)==1);assert(rf_release(&pool,&ack));}
 assert(rf_allocate(&pool,&serial)>=0);rf_discard_close(&s);close(dma);close(fence);close(pair[0]);close(pair[1]);puts("PASS paused producer pool backpressure and fence-safe stale loan drain; resume accepts new frames");
}
