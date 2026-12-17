#!/usr/bin/env python3
from pathlib import Path
import sys, shutil
root=Path(sys.argv[1])/"bananads"
dst=root/"gengis/gx.c"
shutil.copyfile(Path(__file__).with_name("az-edge240.h"), dst.with_name("az-edge240.h"))
s=dst.read_text()
def replace(a,b):
    global s
    assert s.count(a)==1,a
    s=s.replace(a,b,1)
replace('#include "gx_resolve.h"', '''#include "gx_resolve.h"
#if defined(GX_NATIVE_WIDE) && GX_SCALE == 1
#include "az-edge240.h"
#endif''')
replace('    unsigned trim = 0;\n    if (gx_trim && !((f->d3 >> 5) & 1) && !defer) {', '''#if defined(GX_NATIVE_WIDE) && GX_SCALE == 1
    const int aa240=gx_az_edge_aa && !gx_az_edge_suppressed;
#else
    const int aa240=0;
#endif
    // Coverage resolve needs *drawn* neighbors, not merely cleared rows.
    unsigned trim = 0;
    if (gx_trim && !aa240 && !((f->d3 >> 5) & 1) && !defer) {''')
replace('''    if (gx_lazy_on) {   /* (the resolve and the output read the bin's lines; edge marking also the two context lines) */
        if ((f->d3 >> 5) & 1) gx_lazy_finish(H, 0, GX_CL - 1);''','''    if (gx_lazy_on) {   /* Edges and 240p AA can read the two context lines. */
        if (((f->d3 >> 5) & 1) || aa240) gx_lazy_finish(H, 0, GX_CL - 1);''')
replace('''    const uint32_t *res = gx_resolve(H, f);
#ifdef GX_NATIVE_WIDE
    if(gx_az_edge_aa && !gx_az_edge_suppressed)az_polygon_edge_resolve(H,res);
#endif''','''#if defined(GX_NATIVE_WIDE) && GX_SCALE == 1
    if(aa240) az240_resolve((uint32_t*)(H->ctx+GX_LSTRIDE),
                          (const uint32_t*)(H->ctx+GX_ATTR+GX_LSTRIDE),
                          GX_W,GX_BL,hy0!=0,hy0+GX_BL<GX_H);
#endif
    const uint32_t *res = gx_resolve(H, f);
#if defined(GX_NATIVE_WIDE) && GX_SCALE != 1
    if(gx_az_edge_aa && !gx_az_edge_suppressed)az_polygon_edge_resolve(H,res);
#endif''')
# Avoid dead legacy routine in the 240p specialization.
replace('#ifdef GX_NATIVE_WIDE\nstatic inline int az_edge_far', '#if defined(GX_NATIVE_WIDE) && GX_SCALE != 1\nstatic inline int az_edge_far')
dst.write_text(s)
# Existing opt-in Mali renderer's 240p AA gets the same geometric neighborhood.
sh=root/"src/azeez-ds-gles-shaders.h"
s=sh.read_text()
replace("""    int delta=0;
    if (x>0""", """#if W == 320
    if ((c>>24u & 31u)!=31u) { OutputPixels[at]=c; return; }
    bool l=x>0 && farther(i,i-1), r=x+1<W && farther(i,i+1);
    bool u=y>0 && farther(i,i-W), d=y+1<H && farther(i,i+W);
    uint lc=l?InputPixels[at-1]:0u, rc=r?InputPixels[at+1]:0u;
    uint uc=u?InputPixels[at-W]:0u, dc=d?InputPixels[at+W]:0u;
    uint la=lc>>24u & 31u, ra=rc>>24u & 31u, ua=uc>>24u & 31u, da=dc>>24u & 31u;
    l=l&&(la==0u||la==31u);r=r&&(ra==0u||ra==31u);
    u=u&&(ua==0u||ua==31u);d=d&&(da==0u||da==31u);
    bool hm=l!=r, vm=u!=d;
    uint hc=l?lc:rc, vc=u?uc:dc;
    bool ht=hm&&(hc>>24u & 31u)==0u, vt=vm&&(vc>>24u & 31u)==0u;
    if (ht||vt) c=(c&~0x1f000000u)|((ht&&vt?19u:23u)<<24u);
    else if (hm||vm) {
        uint hw=hm?2u:0u, vw=vm?(hm?1u:2u):0u;
        uvec3 base=uvec3(c,c>>8u,c>>16u)&63u;
        uvec3 h=uvec3(hc,hc>>8u,hc>>16u)&63u, v=uvec3(vc,vc>>8u,vc>>16u)&63u;
        uvec3 rgb=((8u-hw-vw)*base+hw*h+vw*v+4u)>>3u;
        c=(c&0xff000000u)|rgb.r|(rgb.g<<8u)|(rgb.b<<16u);
    }
#else
    int delta=0;
    if (x>0""")
replace('''    OutputPixels[at]=c;
}
)";''','''#endif
    OutputPixels[at]=c;
}
)";''')
sh.write_text(s)
e=root/"src/emu.cpp"
s=e.read_text()
replace('Log(LogLevel::Info, "[azeez] polygon-only 2-tap AA=%d (CPU resolve)\\n", gx_az_edge_aa);',
        'Log(LogLevel::Info, "[azeez] polygon-only AA=%d (%s)\\n", gx_az_edge_aa, scale==1?"240p directional coverage":"legacy resolve");')
e.write_text(s)
