/* 240p Gengis coverage resolve. ID and depth test excludes texture-only detail. */
#pragma once
#include <stdint.h>
#include <string.h>
static inline int az240_far(uint32_t c,uint32_t n) {
    return ((c^n)&0x3f000000u) && (n&0xffffffu)>(c&0xffffffu);
}
static inline int az240_solid(uint32_t c) { return ((c>>24)&31)==31; }
static inline int az240_clear(uint32_t c) { return ((c>>24)&31)==0; }
static inline uint32_t az240_pick(uint32_t a,uint32_t b,int fa,int fb) {
    const int va=fa&&(az240_solid(a)||az240_clear(a)), vb=fb&&(az240_solid(b)||az240_clear(b));
    if(va==vb)return 0; /* symmetrical one-pixel features and interiors stay crisp */
    return (va?a:b)|0x80000000u; /* validity flag independent of color/alpha */
}
static inline uint32_t az240_blend(uint32_t c,uint32_t h,uint32_t v) {
    const int hv=h>>31,vv=v>>31;
    if(!(hv|vv))return c;
    if((hv&&az240_clear(h))||(vv&&az240_clear(v))) {
        const unsigned alpha=(hv&&vv&&az240_clear(h)&&az240_clear(v))?19u:23u;
        return (c&~0x1f000000u)|(alpha<<24);
    }
    const unsigned wh=hv?2:0, wv=vv?(hv?1:2):0, wc=8-wh-wv;
    uint32_t out=c&0xff000000u;
    for(unsigned shift=0;shift<24;shift+=8)
        out|=((wc*((c>>shift)&63)+wh*((h>>shift)&63)+wv*((v>>shift)&63)+4)>>3)<<shift;
    return out;
}
/* One source halo above and below the bin; the two output rows prevent cascading blends. */
static void az240_resolve(uint32_t* inside,const uint32_t* attr,int width,int rows,int above,int below) {
    uint32_t filtered[2][320];
    for(int y=0;y<rows;y++) {
        const uint32_t *in=inside+y*width,*at=attr+y*width;
        uint32_t *out=filtered[y&1];
        const int up=y||above,down=y+1<rows||below;
        for(int x=0;x<width;x++) {
            const uint32_t c=in[x],a=at[x];
            out[x]=c;
            if(!az240_solid(c))continue;
            const int l=x&&az240_far(a,at[x-1]),r=x+1<width&&az240_far(a,at[x+1]);
            const int u=up&&az240_far(a,at[x-width]),d=down&&az240_far(a,at[x+width]);
            if(!(l|r|u|d))continue;
            const uint32_t h=az240_pick(l?in[x-1]:0,r?in[x+1]:0,l,r);
            const uint32_t v=az240_pick(u?in[x-width]:0,d?in[x+width]:0,u,d);
            out[x]=az240_blend(c,h,v);
        }
        if(y)memcpy(inside+(y-1)*width,filtered[(y-1)&1],(size_t)width*sizeof(uint32_t));
    }
    if(rows)memcpy(inside+(rows-1)*width,filtered[(rows-1)&1],(size_t)width*sizeof(uint32_t));
}
