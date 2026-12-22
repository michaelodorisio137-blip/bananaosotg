/* MikeOS private SDL 2.32.10: safe two-window flip-event dispatch.
 * Altered from upstream KMSDRM design; the DRM fd has one event reader
 * at a time, and event cookies live beyond a window if necessary. */
#ifndef SDL_KMSDRMFLIP_H
#define SDL_KMSDRMFLIP_H
#include "SDL_atomic.h"
#include "SDL_mutex.h"
#include "SDL_timer.h"
#include "SDL_stdinc.h"
#include <poll.h>
#include <errno.h>
typedef struct KMSDRM_FlipToken {
    SDL_atomic_t pending;
    SDL_bool retired;
    struct KMSDRM_FlipToken *next;
} KMSDRM_FlipToken;
typedef struct {
    SDL_mutex *mutex;
    KMSDRM_FlipToken *tokens;
} KMSDRM_FlipQueue;
static SDL_INLINE void KMSDRM_FlipComplete(KMSDRM_FlipToken *token)
{
    SDL_AtomicSet(&token->pending,0);
}
static SDL_INLINE void KMSDRM_FlipReapLocked(KMSDRM_FlipQueue *queue)
{
    KMSDRM_FlipToken **p = &queue->tokens;
    while (*p) {
        KMSDRM_FlipToken *token = *p;
        if (token->retired && !SDL_AtomicGet(&token->pending)) {
            *p = token->next;
            SDL_free(token);
        } else {
            p = &token->next;
        }
    }
}
static SDL_INLINE KMSDRM_FlipToken *KMSDRM_FlipNew(KMSDRM_FlipQueue *queue)
{
    KMSDRM_FlipToken *token = (KMSDRM_FlipToken *)SDL_calloc(1,sizeof(*token));
    if (!token) return NULL;
    SDL_LockMutex(queue->mutex);
    KMSDRM_FlipReapLocked(queue);
    token->next = queue->tokens;
    queue->tokens = token;
    SDL_UnlockMutex(queue->mutex);
    return token;
}
static SDL_INLINE void KMSDRM_FlipRetire(KMSDRM_FlipQueue *queue,KMSDRM_FlipToken **token)
{
    if (!*token) return;
    SDL_LockMutex(queue->mutex);
    (*token)->retired=SDL_TRUE;
    *token=NULL;
    KMSDRM_FlipReapLocked(queue);
    SDL_UnlockMutex(queue->mutex);
}
/* Only call after the display fd is closed and all window workers joined. */
static SDL_INLINE void KMSDRM_FlipDispose(KMSDRM_FlipQueue *queue)
{
    KMSDRM_FlipToken *token=queue->tokens;
    while(token){KMSDRM_FlipToken *next=token->next;SDL_free(token);token=next;}
    queue->tokens=NULL;
    if(queue->mutex){SDL_DestroyMutex(queue->mutex);queue->mutex=NULL;}
}
typedef int (*KMSDRM_FlipDispatch)(int fd,void *opaque);
static SDL_INLINE SDL_bool KMSDRM_FlipWait(KMSDRM_FlipQueue *queue,KMSDRM_FlipToken *token,
                                           int fd,KMSDRM_FlipDispatch dispatch,void *opaque,Uint32 timeout)
{
    const Uint64 start=SDL_GetTicks64();
    if(!token)return SDL_TRUE;
    while(SDL_AtomicGet(&token->pending)){
        struct pollfd pfd={fd,POLLIN,0};
        int ready=poll(&pfd,1,2); /* WAIT OUTSIDE the event-read mutex. */
        if(!SDL_AtomicGet(&token->pending))return SDL_TRUE;
        if(ready<0&&errno!=EINTR)return SDL_FALSE;
        if(ready>0){
            if(pfd.revents&(POLLHUP|POLLERR|POLLNVAL))return SDL_FALSE;
            /* The other window may have read after our poll woke. Acquire
             * the single reader mutex, poll AGAIN with zero timeout, and
             * never perform a blocking read under the event lock. */
            SDL_LockMutex(queue->mutex);
            pfd.revents=0;
            ready=poll(&pfd,1,0);
            if(ready>0&&(pfd.revents&POLLIN)){
                if(dispatch(fd,opaque)<0){SDL_UnlockMutex(queue->mutex);return SDL_FALSE;}
                KMSDRM_FlipReapLocked(queue);
            }
            SDL_UnlockMutex(queue->mutex);
        }
        if(SDL_GetTicks64()-start>=timeout&&SDL_AtomicGet(&token->pending))return SDL_FALSE;
    }
    return SDL_TRUE;
}
#endif
