/* Lifecycle and stale ACK contract. No DRM device required. */
#define _GNU_SOURCE
#include <assert.h>
#include <sys/wait.h>
#include "ra-reflection.c"
int main(void){
    int sock[2];assert(!socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,sock));
    char v[32];snprintf(v,sizeof v,"%d",sock[0]);setenv("BANANA_REFLECTION_FD",v,1);
    struct ra_reflection *state=NULL;
    /* No context yet: setup fails closed, but endpoint remains for reinit. */
    ra_reflection_capture(&state,NULL,640,480);
    assert(state&&state->stopped);
    ra_reflection_destroy(&state);
    assert(!state&&fcntl(sock[0],F_GETFD)>=0&&getenv("BANANA_REFLECTION_FD"));
    int peer=endpoint();assert(peer>=0&&fcntl(sock[0],F_GETFD)>=0);
    uint64_t old=mirror_next_serial(0);
    struct rf_packet a={.magic=RF_MAGIC,.kind=RF_RELEASE,.slot=0,.serial=old};
    /* Simulate old DD process: leftover ACK arrives before new cart frame. */
    assert(rf_send(sock[1],&a,-1,-1)==1);
    pid_t p=fork();assert(p>=0);
    if(!p){
        uint64_t fresh=mirror_next_serial(0);assert(fresh>old);
        struct ra_reflection x={.socket=peer,.dma=-1,.fence=-1,.pending=fresh};
        assert(!idle(&x)&&x.pending==fresh); /* stale ACK must not release */
        struct rf_packet reply={.magic=RF_MAGIC,.kind=RF_RELEASE,.slot=0,.serial=fresh};
        assert(rf_send(sock[1],&reply,-1,-1)==1);
        assert(idle(&x)&&!x.pending);
        close(peer);_exit(0);
    }
    int status;assert(waitpid(p,&status,0)==p&&WIFEXITED(status)&&!WEXITSTATUS(status));
    close(peer);
    /* Second producer in same process after context destroy: duplicate root. */
    peer=endpoint();assert(peer>=0&&fcntl(sock[0],F_GETFD)>=0);
    close(peer);close(sock[0]);close(sock[1]);
    puts("PASS inherited endpoint survives failed startup, reinit, and sequential DD/cart; monotonic cross-process serial rejects stale ACK");
}
