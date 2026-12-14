/* UDL-only 640x480 output sink. Accepts XRGB8888 frames on stdin or draws test bars.
 * Never modesets an internal RG DS display. */
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/mman.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <drm_mode.h>
static volatile sig_atomic_t stop;
static void halt(int sig){(void)sig;stop=1;}
static int readframe(uint8_t *p,size_t n){
    while(n&&!stop){ssize_t r=read(STDIN_FILENO,p,n);if(r<0&&errno==EINTR)continue;if(r<=0)return 0;p+=r;n-=(size_t)r;}return !n;
}
int main(int argc,char **argv){
    if(argc!=3||strncmp(argv[1],"/dev/dri/card",13)||(strcmp(argv[2],"test")&&strcmp(argv[2],"pipe"))){fprintf(stderr,"Usage: azeez-usb-vga /dev/dri/cardN test|pipe\n");return 2;}
    int fd=open(argv[1],O_RDWR|O_CLOEXEC),rc=1;
    if(fd<0){perror("open");return 1;}
    drmVersionPtr v=drmGetVersion(fd);
    if(!v||strcmp(v->name,"udl")){fprintf(stderr,"Refusing non-UDL card\n");if(v)drmFreeVersion(v);close(fd);return 1;}
    drmFreeVersion(v);
    drmModeRes *res=drmModeGetResources(fd);
    drmModeConnector *conn=NULL;drmModeCrtc *old=NULL;
    struct drm_mode_create_dumb d={0};struct drm_mode_map_dumb m={0};
    uint32_t fb=0,crtc=0;int changed=0,master=0;
    uint8_t *map=MAP_FAILED,*frame=NULL;
    drmModeModeInfo mode={0};
    if(!res)goto out;
    for(int i=0;i<res->count_connectors&&!conn;i++){
        drmModeConnector *c=drmModeGetConnector(fd,res->connectors[i]);
        if(!c)continue;
        if(c->connection==DRM_MODE_CONNECTED)for(int j=0;j<c->count_modes;j++){
            if(c->modes[j].hdisplay==640&&c->modes[j].vdisplay==480){mode=c->modes[j];conn=c;break;}
        }
        if(!conn)drmModeFreeConnector(c);
    }
    if(!conn){fprintf(stderr,"No connected UDL output with 640x480 mode\n");goto out;}
    for(int i=0;i<conn->count_encoders&&!crtc;i++){
        drmModeEncoder *e=drmModeGetEncoder(fd,conn->encoders[i]);if(!e)continue;
        if(e->crtc_id)crtc=e->crtc_id;
        else for(int j=0;j<res->count_crtcs&&j<32;j++)if(e->possible_crtcs&(1u<<j)){crtc=res->crtcs[j];break;}
        drmModeFreeEncoder(e);
    }
    if(!crtc)goto out;
    old=drmModeGetCrtc(fd,crtc);
    if(drmSetMaster(fd)){perror("UDL DRM master");goto out;}master=1;
    d.width=640;d.height=480;d.bpp=32;
    if(drmIoctl(fd,DRM_IOCTL_MODE_CREATE_DUMB,&d))goto out;
    if(drmModeAddFB(fd,640,480,24,32,d.pitch,d.handle,&fb))goto out;
    m.handle=d.handle;
    if(drmIoctl(fd,DRM_IOCTL_MODE_MAP_DUMB,&m))goto out;
    map=mmap(NULL,d.size,PROT_READ|PROT_WRITE,MAP_SHARED,fd,m.offset);
    if(map==MAP_FAILED)goto out;
    frame=malloc(640u*480u*4u);if(!frame)goto out;
    memset(map,0,d.size);
    if(drmModeSetCrtc(fd,crtc,fb,0,0,&conn->connector_id,1,&mode))goto out;
    changed=1;signal(SIGINT,halt);signal(SIGTERM,halt);
    if(!strcmp(argv[2],"test")){
        static const uint32_t colors[]={0xffffff,0xffff00,0x00ffff,0x00ff00,0xff00ff,0xff0000,0x0000ff,0};
        for(unsigned y=0;y<480;y++)for(unsigned x=0;x<640;x++)((uint32_t*)(map+y*d.pitch))[x]=colors[x/80];
        if(drmModeDirtyFB(fd,fb,NULL,0)){perror("UDL dirty framebuffer");goto out;}
        for(int i=0;i<10&&!stop;i++)sleep(1);
    }else{
        while(readframe(frame,640u*480u*4u)){
            for(unsigned y=0;y<480;y++)memcpy(map+y*d.pitch,frame+y*640u*4u,640u*4u);
            if(drmModeDirtyFB(fd,fb,NULL,0)){perror("UDL dirty framebuffer");goto out;}
        }
    }
    rc=0;
out:
    if(changed){
        if(old&&old->mode_valid)drmModeSetCrtc(fd,crtc,old->buffer_id,old->x,old->y,&conn->connector_id,1,&old->mode);
        else drmModeSetCrtc(fd,crtc,0,0,0,NULL,0,NULL);
    }
    free(frame);if(map!=MAP_FAILED)munmap(map,d.size);
    if(fb)drmModeRmFB(fd,fb);
    if(d.handle){struct drm_mode_destroy_dumb destroy={.handle=d.handle};drmIoctl(fd,DRM_IOCTL_MODE_DESTROY_DUMB,&destroy);}
    if(master)drmDropMaster(fd);
    if(old)drmModeFreeCrtc(old);
    if(conn)drmModeFreeConnector(conn);
    if(res)drmModeFreeResources(res);
    close(fd);return rc;
}
