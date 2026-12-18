/* This runs on the existing SDL primary DRM fd only. Never open another
 * master, don't modeset the top, and treat an unknown routing table as unsafe. */
#include "bottom-panel-route.h"
#include <drm_fourcc.h>

static uint32_t bottom_connector;
static drmModeCrtc previous_bottom;

static void end_bottom_route(void)
{
    if(fd<0||!crtc)return;
    drmModeCrtc *now=drmModeGetCrtc(fd,crtc);
    const int ours=now&&now->buffer_id==fb;
    if(now)drmModeFreeCrtc(now);
    if(!ours)return;
    if(previous_bottom.mode_valid && previous_bottom.buffer_id &&
       drmModeSetCrtc(fd,crtc,previous_bottom.buffer_id,previous_bottom.x,previous_bottom.y,
                     &bottom_connector,1,&previous_bottom.mode)==0)return;
    /* There was no usable old scanout or its owner removed it. Only disable
     * this CRTC while our framebuffer is still the one attached. */
    drmModeSetCrtc(fd,crtc,0,0,0,NULL,0,NULL);
}

static uint32_t output_crtc(int device,const drmModeConnector *c)
{
    uint32_t routed=0;
    if(c->encoder_id){
        drmModeEncoder *e=drmModeGetEncoder(device,c->encoder_id);
        if(e){routed=e->crtc_id;drmModeFreeEncoder(e);}
    }
    drmModeObjectProperties *ps=drmModeObjectGetProperties(device,c->connector_id,DRM_MODE_OBJECT_CONNECTOR);
    if(ps){
        for(uint32_t i=0;i<ps->count_props;i++){
            drmModePropertyRes *p=drmModeGetProperty(device,ps->props[i]);
            int match=p&&!strcmp(p->name,"CRTC_ID");
            if(p)drmModeFreeProperty(p);
            if(match){if(ps->prop_values[i])routed=(uint32_t)ps->prop_values[i];break;}
        }
        drmModeFreeObjectProperties(ps);
    }
    return routed;
}

static int bottom_plan(int device,struct n64_panel_output *out,size_t *n,
    struct n64_panel_crtc *st,drmModeCrtc *snapshot,size_t *m,
    uint32_t *top,uint32_t *bottom,drmModeModeInfo *mode)
{
    drmModeRes *r=drmModeGetResources(device);
    if(!r)return 0;
    int found=0;
    if(r->count_crtcs<=0||r->count_crtcs>32||r->count_connectors<=0||r->count_connectors>32)goto done;
    *n=*m=0;
    for(int i=0;i<r->count_crtcs;i++){
        drmModeCrtc *s=drmModeGetCrtc(device,r->crtcs[i]);
        if(!s)goto done;
        st[i]=(struct n64_panel_crtc){s->crtc_id,s->buffer_id,(unsigned)s->mode_valid};
        snapshot[i]=*s;
        drmModeFreeCrtc(s);
        ++*m;
    }
    for(int i=0;i<r->count_connectors;i++){
        drmModeConnector *c=drmModeGetConnector(device,r->connectors[i]);
        if(!c)goto done;
        const uint32_t assigned=output_crtc(device,c);
        uint32_t possible=0;
        for(int e=0;e<c->count_encoders;e++){
            drmModeEncoder *enc=drmModeGetEncoder(device,c->encoders[e]);
            if(enc){possible|=enc->possible_crtcs;drmModeFreeEncoder(enc);}
        }
        out[(*n)++]=(struct n64_panel_output){c->connector_id,assigned,possible};
        if(c->connector_type==DRM_MODE_CONNECTOR_DSI && c->connection==DRM_MODE_CONNECTED){
            if(c->connector_type_id==2)*top=c->connector_id;
            if(c->connector_type_id==1){
                for(int j=0;j<c->count_modes;j++){
                    const drmModeModeInfo *p=c->modes+j;
                    if(p->hdisplay!=640||p->vdisplay!=480)continue;
                    if(!*bottom || (p->type&DRM_MODE_TYPE_USERDEF) ||
                       ((p->type&DRM_MODE_TYPE_PREFERRED) && !(mode->type&DRM_MODE_TYPE_USERDEF))){
                        *bottom=c->connector_id;
                        *mode=*p;
                    }
                }
            }
        }
        drmModeFreeConnector(c);
    }
    found=*top&&*bottom;
done:
    drmModeFreeResources(r);
    return found;
}
