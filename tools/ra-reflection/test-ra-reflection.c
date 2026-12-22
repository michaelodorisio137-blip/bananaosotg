/* Exercise production sender fail-closed guards and nonblocking ACK handling. */
#include <assert.h>
#include <stdio.h>
#include "ra-reflection.c"
int main(void) {
    unsetenv("BANANA_REFLECTION_FD");
    struct ra_reflection *s=NULL;
    ra_reflection_capture(&s,NULL,640,480);
    assert(!s);
    setenv("BANANA_REFLECTION_FD","not a file descriptor",1);
    ra_reflection_capture(&s,NULL,640,480);
    assert(s && s->stopped && !s->bo);
    ra_reflection_destroy(&s);assert(!s);
    int fd[2];assert(!socketpair(AF_UNIX,SOCK_SEQPACKET,0,fd));
    char val[20];snprintf(val,sizeof val,"%d",fd[0]);setenv("BANANA_REFLECTION_FD",val,1);
    int peer=endpoint();assert(peer>=0);
    struct ra_reflection test={.socket=peer,.dma=-1,.fence=-1,.pending=41};
    assert(!idle(&test));
    struct rf_packet ack={.magic=RF_MAGIC,.kind=RF_RELEASE,.slot=0,.serial=40};
    assert(rf_send(fd[1],&ack,-1,-1)==1);
    assert(!idle(&test)&&test.pending==41);
    ack.serial=41;assert(rf_send(fd[1],&ack,-1,-1)==1);
    assert(idle(&test)&&!test.pending);
    close(fd[1]);assert(!idle(&test)&&test.stopped);
    assert(test.socket==-1);
    puts("disabled guard, invalid descriptor, delayed ACK, stale ACK, disconnected receiver passed");
}
