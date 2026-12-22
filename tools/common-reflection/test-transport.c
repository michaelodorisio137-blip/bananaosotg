#define _GNU_SOURCE
#include "frame-transport.h"
#include <assert.h>
#include <fcntl.h>
#include <sys/eventfd.h>
#include <stdio.h>
#include <sys/mman.h>
int main(void){
    int s[2], recv[2];struct rf_packet a={0},r={0};
    assert(!socketpair(AF_UNIX,SOCK_SEQPACKET|SOCK_CLOEXEC,0,s));
    assert(rf_receive(s[1],&r,recv)==0);
    struct rf_slot_pool slots={0};
    uint64_t serial;assert(rf_allocate(&slots,&serial)==0&&serial==1);
    a=(struct rf_packet){RF_MAGIC,RF_FRAME,0,320,240,1280,0,RF_XRGB8888,serial,0};
    int image=memfd_create("fixture",MFD_CLOEXEC),fence=eventfd(0,EFD_CLOEXEC);
    assert(image>=0&&fence>=0&&ftruncate(image,1280*240)==0);
    assert(rf_send(s[0],&a,image,fence)==1&&rf_receive(s[1],&r,recv)==1);
    assert(memcmp(&a,&r,sizeof a)==0);
    assert((fcntl(recv[0],F_GETFD)&FD_CLOEXEC)&&(fcntl(recv[1],F_GETFD)&FD_CLOEXEC));
    assert(eventfd_write(fence,1)==0);eventfd_t signal;assert(eventfd_read(recv[1],&signal)==0&&signal==1);
    close(recv[0]);close(recv[1]);
    assert(rf_allocate(&slots,&serial)==1&&rf_allocate(&slots,&serial)==2&&rf_allocate(&slots,&serial)==-1);
    a=(struct rf_packet){.magic=RF_MAGIC,.kind=RF_RELEASE,.serial=99};assert(!rf_release(&slots,&a));
    a.serial=1;assert(rf_send(s[1],&a,-1,-1)==1&&rf_receive(s[0],&r,recv)==1);
    assert(rf_release(&slots,&r)&&rf_allocate(&slots,&serial)==0&&serial==4&&!rf_release(&slots,&r));
    r=(struct rf_packet){RF_MAGIC,RF_FRAME,0,320,240,4,0,RF_XRGB8888,4,0};
    assert(!rf_valid_frame(&r)&&rf_send(s[0],&r,image,fence)==-1);
    close(image);close(fence);close(s[0]);close(s[1]);
    puts("PASS: two CLOEXEC descriptors, fence, bounded nonblocking slots, stale ACK and bad layout rejected");
}
