/* Actual private event helper, deterministic shared-fd mock. */
#include "SDL.h"
#include "SDL_kmsdrmflip.h"
#include <assert.h>
#include <unistd.h>
#include <stdint.h>
#include <stdio.h>
struct fixture {KMSDRM_FlipQueue q;int fd[2];SDL_atomic_t calls,active,overlap;};
struct waiter {struct fixture *f;KMSDRM_FlipToken *token;SDL_bool result;};
static int dispatch(int fd,void *arg)
{
 struct fixture *f=arg;uintptr_t raw;
 if(SDL_AtomicAdd(&f->active,1)!=0)SDL_AtomicSet(&f->overlap,1);
 SDL_Delay(2);
 ssize_t n=read(fd,&raw,sizeof(raw));assert(n==sizeof(raw));
 KMSDRM_FlipComplete((KMSDRM_FlipToken *)raw);
 SDL_AtomicAdd(&f->active,-1);SDL_AtomicAdd(&f->calls,1);return 0;
}
static int wait_thread(void *arg){struct waiter *w=arg;w->result=KMSDRM_FlipWait(&w->f->q,w->token,w->f->fd[0],dispatch,w->f,250);return 0;}
static void event(struct fixture *f,KMSDRM_FlipToken *t){uintptr_t raw=(uintptr_t)t;assert(write(f->fd[1],&raw,sizeof(raw))==sizeof(raw));}
static unsigned count(KMSDRM_FlipQueue*q){unsigned n=0;for(KMSDRM_FlipToken*t=q->tokens;t;t=t->next)n++;return n;}
int main(void)
{
 struct fixture f={0};assert(SDL_Init(SDL_INIT_TIMER)==0);f.q.mutex=SDL_CreateMutex();assert(f.q.mutex);assert(pipe(f.fd)==0);
 KMSDRM_FlipToken *top=KMSDRM_FlipNew(&f.q),*bottom=KMSDRM_FlipNew(&f.q);assert(top&&bottom);
 for(int i=0;i<40;i++){
   SDL_AtomicSet(&top->pending,1);SDL_AtomicSet(&bottom->pending,1);
   struct waiter a={&f,top,SDL_FALSE},b={&f,bottom,SDL_FALSE};
   SDL_Thread *ta=SDL_CreateThread(wait_thread,"top",&a),*tb=SDL_CreateThread(wait_thread,"bottom",&b);assert(ta&&tb);
   SDL_Delay(1);event(&f,bottom);SDL_Delay(1);event(&f,top);
   SDL_WaitThread(ta,NULL);SDL_WaitThread(tb,NULL);assert(a.result&&b.result);
 }
 assert(SDL_AtomicGet(&f.calls)==80&&!SDL_AtomicGet(&f.overlap));
 SDL_AtomicSet(&top->pending,1);event(&f,top);assert(KMSDRM_FlipWait(&f.q,top,f.fd[0],dispatch,&f,100));assert(!SDL_AtomicGet(&top->pending));
 KMSDRM_FlipToken *old=top;SDL_AtomicSet(&old->pending,1);KMSDRM_FlipRetire(&f.q,&top);assert(!top&&count(&f.q)==2);
 top=KMSDRM_FlipNew(&f.q);assert(top&&top!=old&&count(&f.q)==3);
 SDL_AtomicSet(&top->pending,1);event(&f,old);event(&f,top);
 assert(KMSDRM_FlipWait(&f.q,top,f.fd[0],dispatch,&f,100));assert(count(&f.q)==2);
 SDL_AtomicSet(&bottom->pending,1);Uint64 start=SDL_GetTicks64();
 assert(!KMSDRM_FlipWait(&f.q,bottom,f.fd[0],dispatch,&f,25));assert(SDL_GetTicks64()-start<150);
 event(&f,bottom);assert(KMSDRM_FlipWait(&f.q,bottom,f.fd[0],dispatch,&f,100));
 KMSDRM_FlipRetire(&f.q,&top);KMSDRM_FlipRetire(&f.q,&bottom);assert(count(&f.q)==0);
 close(f.fd[0]);close(f.fd[1]);KMSDRM_FlipDispose(&f.q);SDL_Quit();
 puts("PASS: concurrent shared-fd wake/read, reversed events, early completion, retired cookie, bounded missing event");return 0;
}
