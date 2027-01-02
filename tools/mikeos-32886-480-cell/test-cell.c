#include <stdint.h>
#include <stdio.h>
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
static inline uint32_t az_bilinear(const poly_t *p, uint16_t u, uint16_t v,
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

#include "az-bilinear-cell.h"
static uint32_t prior(poly_t *p,uint32_t U,uint32_t V){
    const uint16_t nu=(uint16_t)((int16_t)(U>>16)>>3),nv=(uint16_t)((int16_t)(V>>16)>>3);
    const uint32_t n=az_texel_index(p,texcoord(nu,p->ms,p->tw)+(unsigned)texcoord(nv,p->mt,p->th)*p->tw);
    if(!(n>>24)||(n>>24)>31)return n;
    U-=1u<<18;V-=1u<<18;
    return az_bilinear(p,(uint16_t)((int16_t)(U>>16)>>3),(uint16_t)((int16_t)(V>>16)>>3),(U>>11)&255,(V>>11)&255,n);
}
static unsigned r=123456789;
static unsigned next(void){r=r*1664525u+1013904223u;return r^(r>>16);}
int main(void){
    uint32_t pix[4096],pal[256];uint8_t idx[4096];
    unsigned long n=0;
    for(int mixed=0;mixed<4;mixed++)for(int p=0;p<2;p++)for(int ms=0;ms<3;ms++)for(int mt=0;mt<3;mt++){
        for(unsigned i=0;i<4096;i++){
            unsigned a=mixed==0?31:mixed==1?(i/5)%2*31:mixed==2?next()%32:next()%64;
            pix[i]=(next()&0x003f3f3f)|(a<<24);idx[i]=next()&255;
        }
        for(unsigned i=0;i<256;i++)pal[i]=pix[i];
        poly_t q={p,ms,mt,64,64,pal,pix,idx};
        az_cell_cache cache={0};
        for(unsigned z=0;z<10000;z++){
            // Repeat within a cell, randomly walk full signed coordinate
            // range, exercise exact zero weights and positive signed wrap.
            uint32_t U=next()&~((1u<<19)-1),V=next()&~((1u<<19)-1);
            if(z%5==0)U=0x7ff80000u;
            if(z%7==0)V=0x7ff80000u;
            if(z%9==0)U=0xfff80000u;
            for(unsigned k=0;k<8;k++){
                uint32_t u=U+(1u<<18)+((k==0?0:k==1?128:next()%256)<<11);
                uint32_t v=V+(1u<<18)+((k==2?0:k==3?128:next()%256)<<11);
                uint32_t a=prior(&q,u,v),b=az_cell_bilinear(&q,&cache,u,v);
                if(a!=b){fprintf(stderr,"Mismatch %x %x %x %x (%d %d %d)\n",u,v,a,b,p,ms,mt);return 1;}
                n++;
            }
        }
    }
    printf("PASS %lu exact nearest and bilinear samples, repeated cells, clamp/wrap/flip, paletted/direct colors, alpha and signed wrap\n",n);
}
