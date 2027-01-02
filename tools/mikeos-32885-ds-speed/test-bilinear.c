#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>
enum{CLAMP,WRAP,FLIP};
typedef struct{int paletted,ms,mt;uint16_t tw,th;uint32_t *pal,*texels32;uint8_t* idx8;} poly_t;
static inline uint16_t texcoord(uint16_t x, int mode, uint16_t size) {
    uint16_t m = (uint16_t)(size - 1);
    switch (mode) {
    case CLAMP: { int16_t s = (int16_t)x; if (s < 0) s = 0; if (s > (int16_t)m) s = (int16_t)m; return (uint16_t)s; }
    case WRAP: return x & m;
    default: { uint16_t f = size & (uint16_t)~m; if (x & f) x = (uint16_t)~x; return x & m; }
    }
}
static inline uint32_t sel(uint32_t x, uint32_t y, uint32_t k) { return (x & ~k) | (y & k); }




static inline uint32_t az_texel_index(const poly_t *p, uint32_t i) {
    return p->paletted ? p->pal[p->idx8[i]] : p->texels32[i];
}
static inline uint64_t az_rb(uint32_t c) {
    return (c&63u)|((uint64_t)((c>>16)&63u)<<32);
}
static inline uint32_t old_bilinear(const poly_t *p, uint16_t u, uint16_t v,
                                  unsigned x, unsigned y, uint32_t nearest) {
    /* Resolve each axis once instead of twice per texel. Clamp/flip can
       make adjacent texels identical; avoid redundant loads in that case. */
    const unsigned alpha=nearest>>24;
    const unsigned u0=texcoord(u,p->ms,p->tw);
    const unsigned v0=(unsigned)texcoord(v,p->mt,p->th)*p->tw;
    const uint32_t c00=az_texel_index(p,v0+u0);
    if ((c00>>24)!=alpha) return nearest;
    if (!x && !y) return c00&0x1f3f3f3fu;
    const unsigned u1=x?texcoord((uint16_t)(u+1),p->ms,p->tw):u0;
    const unsigned v1=y?(unsigned)texcoord((uint16_t)(v+1),p->mt,p->th)*p->tw:v0;
    const uint32_t c10=u1==u0?c00:az_texel_index(p,v0+u1);
    if ((c10>>24)!=alpha) return nearest;
    const uint32_t c01=v1==v0?c00:az_texel_index(p,v1+u0);
    if ((c01>>24)!=alpha) return nearest;
    const uint32_t c11=v1==v0?c10:u1==u0?c01:az_texel_index(p,v1+u1);
    if ((c11>>24)!=alpha) return nearest;
    /* Separable 8-bit weights with a single final rounding; bit-exact
       to the original 16-bit four-weight RGB interpolation. */
    const unsigned ix=256-x, iy=256-y;
    const uint64_t rb0=az_rb(c00)*ix+az_rb(c10)*x;
    const uint64_t rb1=az_rb(c01)*ix+az_rb(c11)*x;
    const uint64_t rb=rb0*iy+rb1*y+((uint64_t)32768<<32)+32768;
    const unsigned g0=((c00>>8)&63u)*ix+((c10>>8)&63u)*x;
    const unsigned g1=((c01>>8)&63u)*ix+((c11>>8)&63u)*x;
    return (alpha<<24)|((unsigned)(rb>>16)&63u)|
        (((g0*iy+g1*y+32768)>>16)<<8)|((unsigned)(rb>>48)&63u)<<16;
}
static inline uint32_t new_bilinear(const poly_t *p, uint16_t u, uint16_t v,
                                  unsigned x, unsigned y, uint32_t nearest) {
    /* Resolve each axis once instead of twice per texel. Clamp/flip can
       make adjacent texels identical; avoid redundant loads in that case. */
    const unsigned alpha=nearest>>24;
    const unsigned u0=texcoord(u,p->ms,p->tw);
    const unsigned v0=(unsigned)texcoord(v,p->mt,p->th)*p->tw;
    const uint32_t c00=az_texel_index(p,v0+u0);
    if ((c00>>24)!=alpha) return nearest;
    if (!x && !y) return c00&0x1f3f3f3fu;
    const unsigned u1=x?texcoord((uint16_t)(u+1),p->ms,p->tw):u0;
    const unsigned v1=y?(unsigned)texcoord((uint16_t)(v+1),p->mt,p->th)*p->tw:v0;
    const uint32_t c10=u1==u0?c00:az_texel_index(p,v0+u1);
    if ((c10>>24)!=alpha) return nearest;
    const uint32_t c01=v1==v0?c00:az_texel_index(p,v1+u0);
    if ((c01>>24)!=alpha) return nearest;
    const uint32_t c11=v1==v0?c10:u1==u0?c01:az_texel_index(p,v1+u1);
    if ((c11>>24)!=alpha) return nearest;
    // Equal colors are mathematically constant, even across repeated texels.
    if(c00==c10 && c00==c01 && c00==c11)return c00&0x1f3f3f3fu;
    /* Separable 8-bit weights with a single final rounding; bit-exact
       to the original 16-bit four-weight RGB interpolation. */
    const unsigned ix=256-x, iy=256-y;
    const uint64_t rb0=az_rb(c00)*ix+az_rb(c10)*x;
    const uint64_t rb1=az_rb(c01)*ix+az_rb(c11)*x;
    const uint64_t rb=rb0*iy+rb1*y+((uint64_t)32768<<32)+32768;
    const unsigned g0=((c00>>8)&63u)*ix+((c10>>8)&63u)*x;
    const unsigned g1=((c01>>8)&63u)*ix+((c11>>8)&63u)*x;
    return (alpha<<24)|((unsigned)(rb>>16)&63u)|
        (((g0*iy+g1*y+32768)>>16)<<8)|((unsigned)(rb>>48)&63u)<<16;
}
static unsigned r=123456789;
static unsigned next(void){r=r*1664525u+1013904223u;return r;}
int main(void){
    uint32_t pix[4096],pal[256];uint8_t idx[4096];
    unsigned long n=0;
    for(int mixed=0;mixed<3;mixed++)for(int p=0;p<2;p++)for(int ms=0;ms<3;ms++)for(int mt=0;mt<3;mt++){
        for(unsigned i=0;i<4096;i++){unsigned x=i/8;pix[i]=(next()&0x003f3f3f)|((mixed==2?(next()&31):31)<<24);if(mixed==0)pix[i]=0x1f351f09;if(mixed==1)pix[i]=(x&1)?0x1f246820:0x1f123a31;idx[i]=next()&255;}
        for(unsigned i=0;i<256;i++)pal[i]=pix[i];
        poly_t q={p,ms,mt,64,64,pal,pix,idx};
        for(unsigned i=0;i<20000;i++){
            uint16_t u=next()&255,v=next()&255;unsigned x=next()&255,y=next()&255;
            uint32_t near=az_texel_index(&q,texcoord(u,ms,64)+64u*texcoord(v,mt,64));
            uint32_t a=old_bilinear(&q,u,v,x,y,near),b=new_bilinear(&q,u,v,x,y,near);
            assert(a==b);n++;
        }
    }
    printf("PASS %lu exact scalar bilinear samples across clamp/wrap/flip and opaque/cutout palettes\n",n);
}
