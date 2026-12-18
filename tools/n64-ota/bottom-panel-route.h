#ifndef AZEEZ_N64_BOTTOM_PANEL_ROUTE_H
#define AZEEZ_N64_BOTTOM_PANEL_ROUTE_H
#include <stddef.h>
#include <stdint.h>

struct n64_panel_output {
    uint32_t id;
    uint32_t crtc;
    uint32_t possible;
};
struct n64_panel_crtc {
    uint32_t id;
    uint32_t framebuffer;
    unsigned mode_valid;
};
/* Never choose the top output, a shared/other monitor's CRTC or an unassigned
 * active CRTC. A connected bottom encoder with an exclusive active CRTC is
 * exactly the panel we own during this session, even with an existing FB. */
static int n64_panel_route(const struct n64_panel_output *output,size_t n,
    const struct n64_panel_crtc *crtc,size_t m,uint32_t top,uint32_t bottom,
    uint32_t rejected)
{
    const struct n64_panel_output *t=NULL,*b=NULL;
    if(!top||!bottom||top==bottom||!m||m>32)return -1;
    for(size_t i=0;i<n;i++) {
        if(output[i].id==top)t=output+i;
        if(output[i].id==bottom)b=output+i;
    }
    /* A swap has occurred, so a top route must be visible and protectable. */
    if(!t||!b||!t->crtc||t->crtc==b->crtc)return -1;
    for(unsigned pass=0;pass<2;pass++) for(size_t j=0;j<m;j++){
        const uint32_t id=crtc[j].id;
        if(!id||id==t->crtc||!(b->possible&(1u<<j))||(rejected&(1u<<j)))continue;
        const int assigned=b->crtc==id;
        if(pass==0 && !assigned)continue;
        if(pass==1 && (assigned || b->crtc || crtc[j].mode_valid || crtc[j].framebuffer))continue;
        int conflicting=0;
        for(size_t i=0;i<n;i++)if(output[i].id!=bottom && output[i].crtc==id){
            conflicting=1;break;
        }
        if(!conflicting)return (int)j;
    }
    return -1;
}
#endif
