#!/usr/bin/env python3
"""Experimental Gengis RGB-only filtering for BananaDS at native/hires resolution."""
from pathlib import Path
import sys
import shutil
import subprocess
import tempfile

FILTER_SOURCE = r'''/* Fixed for a game session before worker threads start. */
int gx_texture_filter = 0;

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
static inline uint32_t az_texel(const poly_t *p, uint16_t u, uint16_t v) {
    return az_texel_index(p,texcoord(u,p->ms,p->tw)+(uint32_t)texcoord(v,p->mt,p->th)*p->tw);
}
static inline uint32_t az_threepoint(const poly_t *p, uint16_t u, uint16_t v,
                                     unsigned x, unsigned y, uint32_t nearest) {
    const unsigned alpha=nearest>>24;
    const unsigned sum=x+y;
    const unsigned upper=sum>256;
    const unsigned w0=upper?sum-256:256-sum;
    const unsigned w1=upper?256-y:x;
    const unsigned w2=upper?256-x:y;
    const unsigned u0=texcoord(u,p->ms,p->tw);
    const unsigned v0=(unsigned)texcoord(v,p->mt,p->th)*p->tw;
    const unsigned u1=(upper||w1)?texcoord((uint16_t)(u+1),p->ms,p->tw):u0;
    const unsigned v1=(upper||w2)?(unsigned)texcoord((uint16_t)(v+1),p->mt,p->th)*p->tw:v0;
    const unsigned i0=upper?v1+u1:v0+u0, i1=v0+u1, i2=v1+u0;
    uint32_t c0=0,c1=0,c2=0;
    if(w0) { c0=az_texel_index(p,i0); if((c0>>24)!=alpha) return nearest; }
    if(w1) { c1=w0&&i1==i0?c0:az_texel_index(p,i1); if((c1>>24)!=alpha) return nearest; }
    if(w2) { c2=w0&&i2==i0?c0:w1&&i2==i1?c1:az_texel_index(p,i2); if((c2>>24)!=alpha) return nearest; }
    const uint64_t rb=az_rb(c0)*w0+az_rb(c1)*w1+az_rb(c2)*w2+((uint64_t)128<<32)+128;
    const unsigned g=((c0>>8)&63u)*w0+((c1>>8)&63u)*w1+((c2>>8)&63u)*w2+128;
    return (alpha<<24)|((unsigned)(rb>>8)&63u)|((g>>8)<<8)|(((unsigned)(rb>>40)&63u)<<16);
}
static inline uint32_t az_filtered(const poly_t *p, uint32_t U, uint32_t V, uint32_t nearest) {
    /* Preserve hardware alpha test and transparent cutouts. Interpolate
       RGB only between texels with identical nonzero alpha. */
    const unsigned alpha=nearest>>24;
    if (!gx_texture_filter || !alpha || alpha>31) return nearest;
    U -= 1u << 18; V -= 1u << 18;
    uint16_t u = (uint16_t)((int16_t)(U >> 16) >> 3);
    uint16_t v = (uint16_t)((int16_t)(V >> 16) >> 3);
    unsigned x=(U>>11)&255u, y=(V>>11)&255u;
    if (gx_texture_filter==1) return az_bilinear(p,u,v,x,y,nearest);
    if (gx_texture_filter==3) return az_threepoint(p,u,v,x,y,nearest);
    unsigned w[4], div;
    if (gx_texture_filter==3) {
        div=256;
        if (x+y<=256) { w[0]=256-x-y; w[1]=x; w[2]=y; w[3]=0; }
        else { w[0]=0; w[1]=256-y; w[2]=256-x; w[3]=x+y-256; }
    } else {
        div=65536; w[0]=(256-x)*(256-y); w[1]=x*(256-y); w[2]=(256-x)*y; w[3]=x*y;
    }
    uint32_t c[4]={0,0,0,0};
    for (unsigned i=0;i<4;i++) {
        if (!w[i]) continue;
        c[i]=az_texel(p,(uint16_t)(u+(i&1)),(uint16_t)(v+(i>>1)));
        if ((c[i]>>24)!=alpha) return nearest;
    }
    /* Pack R/B into independent 32-bit lanes. The largest weighted
       sum is 63*65536, so neither lane can carry into the other.
       Divisors are powers of two: exact old rounding, no division. */
    uint64_t rb=0;
    unsigned green=0;
    for (unsigned i=0;i<4;i++) {
        uint64_t lanes=(c[i]&63u)|((uint64_t)((c[i]>>16)&63u)<<32);
        rb+=lanes*w[i];
        green+=((c[i]>>8)&63u)*w[i];
    }
    unsigned shift=div==256 ? 8 : 16;
    rb+=((uint64_t)(div/2)<<32)|(div/2);
    return (alpha<<24)|((unsigned)(rb>>shift)&63u)|
        (((green+div/2)>>shift)<<8)|((unsigned)((rb>>(32+shift))&63u)<<16);
}

'''

def test_filter():
    # Compile the exact C implementation inserted into Gengis.
    prefix = r"""
#include <stdint.h>
#include <assert.h>
enum { CLAMP, WRAP, FLIP };
typedef struct {
    unsigned ms, mt, tw, th, paletted;
    const uint32_t *pal, *texels32;
    const uint8_t *idx8;
} poly_t;
static uint16_t texcoord(uint16_t x, int mode, uint16_t size) {
    uint16_t m = size-1;
    if (mode==CLAMP) {
        int16_t n=(int16_t)x;
        return n<0?0:n>(int16_t)m?m:(uint16_t)n;
    }
    if (mode==FLIP && (x&size)) x=(uint16_t)~x;
    return x&m;
}
"""
    cases = r"""
static inline uint32_t az_reference(const poly_t *p, uint32_t U, uint32_t V, uint32_t nearest) {
    /* Preserve hardware alpha test and transparent cutouts. Interpolate
       RGB only between texels with identical nonzero alpha. */
    const unsigned alpha=nearest>>24;
    if (!gx_texture_filter || !alpha || alpha>31) return nearest;
    U -= 1u << 18; V -= 1u << 18;
    uint16_t u = (uint16_t)((int16_t)(U >> 16) >> 3);
    uint16_t v = (uint16_t)((int16_t)(V >> 16) >> 3);
    unsigned x=(U>>11)&255u, y=(V>>11)&255u;
    unsigned w[4], div;
    if (gx_texture_filter==3) {
        div=256;
        if (x+y<=256) { w[0]=256-x-y; w[1]=x; w[2]=y; w[3]=0; }
        else { w[0]=0; w[1]=256-y; w[2]=256-x; w[3]=x+y-256; }
    } else {
        div=65536; w[0]=(256-x)*(256-y); w[1]=x*(256-y); w[2]=(256-x)*y; w[3]=x*y;
    }
    uint32_t c[4]={0,0,0,0};
    for (unsigned i=0;i<4;i++) {
        if (!w[i]) continue;
        c[i]=az_texel(p,(uint16_t)(u+(i&1)),(uint16_t)(v+(i>>1)));
        if ((c[i]>>24)!=alpha) return nearest;
    }
    /* Pack R/B into independent 32-bit lanes. The largest weighted
       sum is 63*65536, so neither lane can carry into the other.
       Divisors are powers of two: exact old rounding, no division. */
    uint64_t rb=0;
    unsigned green=0;
    for (unsigned i=0;i<4;i++) {
        uint64_t lanes=(c[i]&63u)|((uint64_t)((c[i]>>16)&63u)<<32);
        rb+=lanes*w[i];
        green+=((c[i]>>8)&63u)*w[i];
    }
    unsigned shift=div==256 ? 8 : 16;
    rb+=((uint64_t)(div/2)<<32)|(div/2);
    return (alpha<<24)|((unsigned)(rb>>shift)&63u)|
        (((green+div/2)>>shift)<<8)|((unsigned)((rb>>(32+shift))&63u)<<16);
}
#define O (31u<<24)
#define H (1u<<18)
#define Q (1u<<17)
#define F (1u<<19)
int main(void) {
    uint32_t pixels[4]={O,O|40,O|40,O};
    uint8_t indices[4]={0,1,2,3};
    poly_t p={CLAMP,CLAMP,2,2,0,pixels,pixels,indices};
    gx_texture_filter=0;
    assert(az_filtered(&p,H+Q,H+Q,O|7)==(O|7));
    gx_texture_filter=1;
    assert(az_filtered(&p,H,H,O)==O);
    assert(az_filtered(&p,H+Q,H+Q,O)==(O|15));
    assert(az_filtered(&p,H+2*Q,H+2*Q,O)==(O|20));
    gx_texture_filter=3;
    assert(az_filtered(&p,H+Q,H+Q,O)==(O|20));
    assert(az_filtered(&p,H+2*Q,H+2*Q,O)==(O|40));
    assert(az_filtered(&p,H+3*Q,H+3*Q,O)==(O|20));
    pixels[3]=0;
    assert(az_filtered(&p,H+Q,H+Q,O)==(O|20));
    gx_texture_filter=1;
    assert(az_filtered(&p,H+Q,H+Q,O|7)==(O|7));
    assert(az_filtered(&p,H,H,3)==3);
    p.paletted=1;
    gx_texture_filter=3;
    assert(az_filtered(&p,H+Q,H+Q,O)==(O|20));
    p.paletted=0;
    pixels[3]=O;
    assert(az_filtered(&p,H-F,H,O)==O);
    p.ms=WRAP;
    assert(az_filtered(&p,H-F,H,O)==(O|40));
    p.ms=FLIP;
    assert(az_filtered(&p,H-F,H,O)==O);
    p.ms=CLAMP;
    for (unsigned i=0;i<4;i++) pixels[i]=(pixels[i]&0xffffff)|(15u<<24);
    gx_texture_filter=1;
    assert(az_filtered(&p,H+Q,H+Q,15u<<24)==((15u<<24)|15));
    gx_texture_filter=3;
    assert(az_filtered(&p,H+Q,H+Q,15u<<24)==((15u<<24)|20));
    pixels[1]=O|40;
    assert(az_filtered(&p,H+Q,H+Q,(15u<<24)|7)==((15u<<24)|7));
    /* Compare the actual optimized code against the prior scalar implementation
       across direct and indexed textures, all address modes and alpha edges. */
    uint32_t tex[64],pal[64],seed=0x52a8c1u;
    uint8_t idx[64];
    p.tw=p.th=8;p.texels32=tex;p.pal=pal;p.idx8=idx;
    for(unsigned n=0;n<400000;n++) {
        gx_texture_filter=(n&1)?1:3;
        seed=seed*1664525u+1013904223u;
        unsigned mode=(n/2)%9; p.ms=mode%3;p.mt=mode/3;p.paletted=(n/18)&1;
        unsigned alpha=1+(n%31);
        for(unsigned i=0;i<64;i++){
            seed=seed*1664525u+1013904223u;
            tex[i]=(seed&0x003f3f3fu)|((n%4==0 && i%5==0?0:alpha)<<24);
            seed=seed*1664525u+1013904223u;
            pal[i]=(seed&0x003f3f3fu)|((n%4==1 && i%7==0?0:alpha)<<24);
            idx[i]=(uint8_t)((seed>>16)&63);
        }
        seed=seed*1664525u+1013904223u; uint32_t U=seed;
        seed=seed*1664525u+1013904223u; uint32_t V=seed;
        if(n%7==0) U=(U&~(F-1u))+H;
        if(n%11==0) V=(V&~(F-1u))+H;
        if(n%13==0) {
            unsigned frac=1+(n%255);
            U=((U-H)&~(F-1u))+(frac<<11)+H;
            V=((V-H)&~(F-1u))+((256-frac)<<11)+H;
        }
        uint32_t nearest=(alpha<<24)|(seed&0x003f3f3fu);
        assert(az_filtered(&p,U,V,nearest)==az_reference(&p,U,V,nearest));
    }
    return 0;
}
"""
    with tempfile.TemporaryDirectory() as d:
        source=Path(d)/"filter_test.c"
        binary=Path(d)/"filter_test"
        source.write_text(prefix+FILTER_SOURCE+cases)
        subprocess.run(["cc","-std=c11","-O2","-Wall","-Wextra","-Werror",str(source),"-o",str(binary)],check=True)
        subprocess.run([str(binary)],check=True)
    print("PASS: Gengis texture filter RGB, alpha, palette, clamp, wrap and flip tests")


root=Path(sys.argv[2])
def edit(path,a,b):
    s=path.read_text()
    if b in s: return
    if s.count(a)!=1: raise SystemExit("BananaDS filter anchor mismatch: "+str(path)+" "+repr(a[:100]))
    path.write_text(s.replace(a,b,1))

if sys.argv[1]=="--integrate":
    test_filter()
    pkg=root/"buildroot/package/bananads"
    shutil.copyfile(__file__,pkg/"azeezos-2-bananads-filter.py")
    edit(pkg/"bananads.mk","BANANADS_POST_PATCH_HOOKS += BANANADS_MELONDS_PATCH",
        """BANANADS_POST_PATCH_HOOKS += BANANADS_MELONDS_PATCH
define BANANADS_AZEEZ_FILTER
	python3 $(BR2_EXTERNAL_BANANA_PATH)/package/bananads/azeezos-2-bananads-filter.py --source $(@D)
endef
BANANADS_POST_PATCH_HOOKS += BANANADS_AZEEZ_FILTER""")
    edit(root/"ui/src/settings.cpp",'add(BD, "nds", "Edge marking",',
        '''add(BD, "nds", "3D texture sampling (experimental)", "Gengis polygon texture sampling; native 2D is untouched. Filtered modes may be slower.",
                bds, "render.texfilter", { "Nearest", "Bilinear", "N64 3-point" }, { "0", "1", "3" });
            items.back().def = "0";
            add(BD, "nds", "Edge marking",''')
    sys.exit(0)

g=root/"bananads/gengis"
edit(g/"gx.h","void gx_init(void);",
    "extern int gx_texture_filter;\nextern int rast_texfilter;\nvoid gx_init(void);")
edit(root/"bananads/src/emu.cpp",'const int threads = (int)cfg_.num("render.gengis_threads", 3);',
    '''const long tf = cfg_.num("render.texfilter", 0);
        gx_texture_filter = tf == 1 || tf == 3 ? (int)tf : 0;
        // Gengis already has AArch64 bilinear kernels for both raster layouts.
        rast_texfilter = gx_texture_filter == 1 ? 1 : 0;
        Log(LogLevel::Info, "[azeez] DS 3D requested scale=%d, texture filter=%d (0 nearest, 1 bilinear, 3 three-point)\\n", scale, gx_texture_filter);
        const int threads = (int)cfg_.num("render.gengis_threads", 3);''')
edit(g/"gx.c","const int defer = gx_defer && !gx_ref;",
    "const int defer = gx_defer && !gx_ref && !gx_texture_filter;")
edit(g/"fused.c","int use_neon = 2;",
    FILTER_SOURCE + 'int use_neon = 2;')
edit(g/"fused.c","uint32_t tr = t & 0xff, tg = (t >> 8) & 0xff, tb = (t >> 16) & 0xff, ta = t >> 24;",
    '''if (m && P->mode != 3) t = az_filtered(P, U0 + (uint32_t)(du * st), V0 + (uint32_t)(dv * st), t);
            uint32_t tr = t & 0xff, tg = (t >> 8) & 0xff, tb = (t >> 16) & 0xff, ta = t >> 24;''')
edit(g/"fused.c","    P.fogused = 0; P.pass = 0; P.noat = 0;",
    "    int az_opaque_texture = 0;\n    P.fogused = 0; P.pass = 0; P.noat = 0;")
edit(g/"fused.c","        P.noat = ca > (P.aref & 0xff);",
    "        az_opaque_texture = ta == 31;\n        P.noat = ca > (P.aref & 0xff);")
edit(g/"fused.c","    /* batches: runs of lines with pixels,",
    '''    /* Opaque modulate textures can use the existing vectorized bilinear
       kernels at all raster scales. Preserve alpha semantics for cutouts
       and other shading modes via the RGB-only scalar sampler. Three-point
       uses its distinct triangular sampler, never bilinear by substitution. */
    if (gx_texture_filter && (flags & 2) && P.mode != 3) {
        if (gx_texture_filter == 1 && P.mode == 0 && az_opaque_texture)
            bf = asm_batch_for(&P);
        else bf = 0;
    }
    /* batches: runs of lines with pixels,''')
print("BananaDS native polygon texture filtering source patch applied")
