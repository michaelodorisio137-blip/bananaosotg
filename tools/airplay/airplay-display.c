/* Read-only top-panel DRM primary plane selection. No DRM master/modeset,
 * no write to KMS. Fail closed on ambiguous or incomplete geometry. */
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <glob.h>
#include <stdint.h>
#include <string.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
struct geom { uint64_t sx,sy,sw,sh,dx,dy,dw,dh,rot,type; unsigned mask; };
static int geometry(int fd,uint32_t id,struct geom *g) {
    memset(g,0,sizeof *g);g->rot=1;
    drmModeObjectProperties *p=drmModeObjectGetProperties(fd,id,DRM_MODE_OBJECT_PLANE);
    if(!p)return 0;
    static const char *names[]={"SRC_X","SRC_Y","SRC_W","SRC_H","CRTC_X","CRTC_Y","CRTC_W","CRTC_H","rotation","type"};
    uint64_t *out[]={&g->sx,&g->sy,&g->sw,&g->sh,&g->dx,&g->dy,&g->dw,&g->dh,&g->rot,&g->type};
    for(unsigned i=0;i<p->count_props;i++){
        drmModePropertyRes *r=drmModeGetProperty(fd,p->props[i]);
        if(!r)continue;
        for(unsigned j=0;j<10;j++)if(!strcmp(r->name,names[j])){*out[j]=p->prop_values[i];g->mask|=1u<<j;}
        drmModeFreeProperty(r);
    }
    drmModeFreeObjectProperties(p);
    if((g->mask&255)!=255)return 0;
    if(g->rot!=1 && g->rot!=2 && g->rot!=4 && g->rot!=8)return 0;
    if((g->sx|g->sy|g->sw|g->sh)&65535)return 0;
    return g->sw&&g->sh&&g->dw&&g->dh;
}
int main(int argc,char **argv) {
    if(argc!=2||(strcmp(argv[1],"DSI-1")&&strcmp(argv[1],"DSI-2")))return 2;
    glob_t paths={0};if(glob("/dev/dri/card[0-9]*",0,NULL,&paths))return 1;
    unsigned found=0;
    for(size_t k=0;k<paths.gl_pathc;k++){
        const char *path=paths.gl_pathv[k];int fd=open(path,O_RDONLY|O_CLOEXEC);if(fd<0)continue;
        if(drmIsMaster(fd) && drmDropMaster(fd)!=0){close(fd);continue;}
        if(drmSetClientCap(fd,DRM_CLIENT_CAP_UNIVERSAL_PLANES,1)<0||drmSetClientCap(fd,DRM_CLIENT_CAP_ATOMIC,1)<0){close(fd);continue;}
        drmModeRes *r=drmModeGetResources(fd);drmModePlaneRes *ps=drmModeGetPlaneResources(fd);
        if(!r||!ps)goto done;
        for(int j=0;j<r->count_connectors;j++){
            drmModeConnector *c=drmModeGetConnector(fd,r->connectors[j]);if(!c)continue;
            char name[32];snprintf(name,sizeof name,"%s-%u",drmModeGetConnectorTypeName(c->connector_type),c->connector_type_id);
            if(strcmp(name,argv[1])||c->connection!=DRM_MODE_CONNECTED){drmModeFreeConnector(c);continue;}
            drmModeEncoder *e=drmModeGetEncoder(fd,c->encoder_id);drmModeFreeConnector(c);if(!e)continue;
            uint32_t crtc_id=e->crtc_id;drmModeFreeEncoder(e);
            drmModeCrtc *crtc=drmModeGetCrtc(fd,crtc_id);if(!crtc)continue;
            unsigned mw=crtc->mode.hdisplay,mh=crtc->mode.vdisplay;
            if(crtc->mode_valid && mw&&mh&&mw<=2048&&mh<=2048) {
                unsigned active=0;uint32_t plane=0;struct geom selected={0};
                for(unsigned l=0;l<ps->count_planes;l++){
                    drmModePlane *p=drmModeGetPlane(fd,ps->planes[l]);
                    if(!p)continue;
                    if(p->crtc_id==crtc_id&&p->fb_id){
                        active++;struct geom g={0};
                        if(geometry(fd,p->plane_id,&g)&&((g.mask&512)==0||g.type==DRM_PLANE_TYPE_PRIMARY)){
                            plane=p->plane_id;selected=g;
                        }
                    }
                    drmModeFreePlane(p);
                }
                if(active==1&&plane){
                    struct geom g=selected;
                    unsigned sx=g.sx>>16,sy=g.sy>>16,sw=g.sw>>16,sh=g.sh>>16;
                    /* Full scanout only. Never transmit pixels outside the selected CRTC source/destination. */
                    if(g.dx==0&&g.dy==0&&g.dw==mw&&g.dh==mh&&sw<=4096&&sh<=4096&&sx+sw<=4096&&sy+sh<=4096){
                        printf("%s %u %u %u %u %u %u %u %u %u\n",path,crtc_id,plane,sx,sy,sw,sh,(unsigned)g.rot,mw,mh);
                        found++;
                    }
                }
            }
            drmModeFreeCrtc(crtc);
        }
    done:
        if(ps)drmModeFreePlaneResources(ps);
        if(r)drmModeFreeResources(r);
        close(fd);
    }
    globfree(&paths);return found==1?0:1;
}
