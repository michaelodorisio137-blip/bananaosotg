#ifndef MIKEOS_GB_WORLD_CACHE_H
#define MIKEOS_GB_WORLD_CACHE_H
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
/* Presentation only. A direct-mapped 512x512 cache with full world-coordinate
 * tags. Never treat modulo-256 PPU map cells as unique world coordinates.
 * A cache miss is explicit; callers must never expose arbitrary VRAM. */
#define WC_SIDE 512u
struct wc_pixel { int32_t x,y; uint32_t rgb,epoch; };
struct wc_cache {struct wc_pixel p[WC_SIDE*WC_SIDE]; uint32_t epoch; int32_t wx,wy; uint8_t sx,sy,map; bool active;};
static inline void wc_flush(struct wc_cache*c){if(++c->epoch==0){memset(c->p,0,sizeof c->p);c->epoch=1;}c->active=false;}
static inline int wc_delta(unsigned a,unsigned b){return (int)((a-b+128u)&255u)-128;}
static inline bool wc_frame(struct wc_cache*c,unsigned sx,unsigned sy,unsigned map){
 if(!c->epoch)c->epoch=1;
 int dx=wc_delta(sx,c->sx),dy=wc_delta(sy,c->sy);
 bool reset=!c->active||c->map!=map||dx>24||dx<-24||dy>24||dy<-24;
 if(reset){wc_flush(c);c->wx=sx;c->wy=sy;}else{c->wx+=dx;c->wy+=dy;}
 c->sx=sx;c->sy=sy;c->map=map;c->active=true;return reset;
}
static inline struct wc_pixel*wc_slot(struct wc_cache*c,int32_t x,int32_t y){return &c->p[((uint32_t)y&(WC_SIDE-1))*WC_SIDE+((uint32_t)x&(WC_SIDE-1))];}
static inline void wc_put(struct wc_cache*c,int x,int y,uint32_t rgb){if(!c->active)return;int32_t wx=c->wx+x,wy=c->wy+y;*wc_slot(c,wx,wy)=(struct wc_pixel){wx,wy,rgb,c->epoch};}
static inline bool wc_get(struct wc_cache*c,int x,int y,uint32_t*rgb){if(!c->active)return false;int32_t wx=c->wx+x,wy=c->wy+y;struct wc_pixel*p=wc_slot(c,wx,wy);if(p->epoch!=c->epoch||p->x!=wx||p->y!=wy)return false;*rgb=p->rgb;return true;}
/* Invalidate if a level changes without a scroll/mapping change. Compare only
 * pixels whose coordinates have actually been observed; a streaming cache
 * must not preserve a prior room just because the camera stayed still. */
static inline bool wc_scene_changed(unsigned matches,unsigned differences){return matches+differences>=16&&differences*4>(matches+differences);}
#endif
