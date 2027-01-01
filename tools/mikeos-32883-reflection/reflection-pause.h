#ifndef MIKEOS_REFLECTION_PAUSE_H
#define MIKEOS_REFLECTION_PAUSE_H
#include "frame-transport.h"
#include <poll.h>
struct rf_discard_state{unsigned budget;struct rf_packet packet;int dma,fence;};
static inline void rf_discard_init(struct rf_discard_state*s){
 memset(s,0,sizeof *s);s->dma=s->fence=-1;
}
static inline void rf_discard_close(struct rf_discard_state*s){
 if(s->dma>=0)close(s->dma);if(s->fence>=0)close(s->fence);
 rf_discard_init(s);
}
/* On resume release bounded stale loans without importing or rendering
 * them. RF_FRAME fences must be signaled before ACK. Returns 0 for
 * nonblocking retry; no source is overwritten prior to completion. */
static inline int rf_discard_stale(int socket,struct rf_discard_state*s){
 while(s->budget||s->packet.serial){
  if(!s->packet.serial){
   int ds[2];int got=rf_receive(socket,&s->packet,ds);
   if(got<0)return -1;if(!got){s->budget=0;break;}
   if(ds[0]<0)return -1;
   s->dma=ds[0];s->fence=ds[1];if(s->budget)--s->budget;
  }
  if(s->fence>=0){
   struct pollfd p={.fd=s->fence,.events=POLLIN};int ready=poll(&p,1,0);
   if(ready<0&&errno==EINTR)return 0;
   if(ready<0||(ready>0&&(p.revents&(POLLERR|POLLNVAL|POLLHUP))))return -1;
   if(!ready||!(p.revents&POLLIN))return 0;close(s->fence);s->fence=-1;
  }
  if(s->dma>=0){close(s->dma);s->dma=-1;}
  struct rf_packet release={.magic=RF_MAGIC,.kind=RF_RELEASE,.slot=s->packet.slot,.serial=s->packet.serial};
  int sent=rf_send(socket,&release,-1,-1);if(sent<0)return -1;if(!sent)return 0;
  memset(&s->packet,0,sizeof s->packet);
 }
 return 1;
}
#endif
