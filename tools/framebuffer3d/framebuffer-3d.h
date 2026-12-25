/* SPDX-License-Identifier: MIT
 * MikeOS frame-buffer render surface handoff, v1. Read-only presentation.
 * No ROM offsets assumed. No extra scene is inferred from ordinary RAM.
 */
#ifndef MIKEOS_FRAMEBUFFER_3D_H
#define MIKEOS_FRAMEBUFFER_3D_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum { MFB3D_HEADER=64, MFB3D_RGB565=1, MFB3D_INDEX8=2, MFB3D_INDEX4=3,
       MFB3D_INSIDE_BLANK=1 };
static const unsigned char mfb3d_magic[16]={'M','I','K','E','O','S','.','F','B','3','D','.','V','1','!',0};
typedef struct { unsigned x,y,w,h; } mfb3d_rect;
typedef struct { const uint8_t *p; size_t size; unsigned byte_xor; } mfb3d_ram;
static unsigned mfb3d_u8(mfb3d_ram mem, size_t a) { return mem.p[a^mem.byte_xor]; }
static unsigned mfb3d_u16(mfb3d_ram mem, size_t a) { return mfb3d_u8(mem,a)|(mfb3d_u8(mem,a+1)<<8); }
static uint32_t mfb3d_u32(mfb3d_ram mem, size_t a) {
    return (uint32_t)mfb3d_u16(mem,a)|((uint32_t)mfb3d_u16(mem,a+2)<<16);
}
static int mfb3d_rect_in(mfb3d_rect a,mfb3d_rect b) {
    return a.w && a.h && a.x>=b.x && a.y>=b.y &&
        a.x-b.x<=b.w && a.y-b.y<=b.h && a.w<=b.w-(a.x-b.x) && a.h<=b.h-(a.y-b.y);
}
static int mfb3d_contains(mfb3d_rect a,unsigned x,unsigned y) {
    return x>=a.x && y>=a.y && x-a.x<a.w && y-a.y<a.h;
}
/* No per-frame scan or file read; inactive path is one byte and then a small marker comparison.
 * Read only a reserved tail descriptor. Cores provide actual physical WRAM/SVP/GSU bounds.
 */
static int mfb3d_has_packet(mfb3d_ram mem) {
    if(!mem.p || mem.size<MFB3D_HEADER || mem.byte_xor>1 || (mem.byte_xor && (mem.size&1)))return 0;
    size_t h=mem.size-MFB3D_HEADER;
    if(mfb3d_u8(mem,h)!=mfb3d_magic[0])return 0;
    for(unsigned i=1;i<16;i++)if(mfb3d_u8(mem,h+i)!=mfb3d_magic[i])return 0;
    uint32_t seq=mfb3d_u32(mem,h+16);
    return seq && mfb3d_u32(mem,h+20)==~seq;
}
typedef struct {
    mfb3d_ram mem;
    size_t src,pal;
    unsigned stride,format,flags;
    uint16_t blank;
    mfb3d_rect dest,protect;
    uint32_t seq;
} mfb3d_packet;
static uint16_t mfb3d_pixel(const mfb3d_packet *p,unsigned x,unsigned y) {
    x-=p->dest.x; y-=p->dest.y;
    size_t row=p->src+(size_t)y*p->stride;
    if(p->format==MFB3D_RGB565)return (uint16_t)mfb3d_u16(p->mem,row+2*x);
    unsigned index=p->format==MFB3D_INDEX8?mfb3d_u8(p->mem,row+x):
        ((mfb3d_u8(p->mem,row+(x>>1))>>((x&1)*4))&15);
    return (uint16_t)mfb3d_u16(p->mem,p->pal+2*index);
}
static int mfb3d_overlap(size_t a,size_t len,size_t b,size_t blen) {
    return a<b+blen && b<a+len;
}
static int mfb3d_decode(mfb3d_ram mem,unsigned w,unsigned h,mfb3d_rect native,mfb3d_packet *p) {
    if(!mfb3d_has_packet(mem))return 0;
    if(!((w==320&&h==240)||(w==640&&h==480)))return 0;
    mfb3d_rect canvas={0,0,w,h};
    if(!mfb3d_rect_in(native,canvas))return 0;
    const size_t d=mem.size-MFB3D_HEADER;
    const uint32_t seq=mfb3d_u32(mem,d+16);
    mfb3d_rect dest={mfb3d_u16(mem,d+24),mfb3d_u16(mem,d+26),mfb3d_u16(mem,d+28),mfb3d_u16(mem,d+30)};
    mfb3d_rect protect={mfb3d_u16(mem,d+32),mfb3d_u16(mem,d+34),mfb3d_u16(mem,d+36),mfb3d_u16(mem,d+38)};
    if(!mfb3d_rect_in(dest,canvas)||!mfb3d_rect_in(protect,native)||!mfb3d_rect_in(protect,dest))return 0;
    const unsigned stride=mfb3d_u16(mem,d+40),format=mfb3d_u16(mem,d+42);
    const size_t src=mfb3d_u32(mem,d+44),pal=mfb3d_u32(mem,d+48);
    const unsigned flags=mfb3d_u16(mem,d+52);
    const uint16_t blank=(uint16_t)mfb3d_u16(mem,d+54);
    /* Require explicit blank-band policy before any native console pixel can be replaced.
     * The native protected image is always compared pixel-for-pixel and never overwritten.
     */
    if(flags&~MFB3D_INSIDE_BLANK)return 0;
    if(!(flags&MFB3D_INSIDE_BLANK) &&
       (protect.x!=native.x||protect.y!=native.y||protect.w!=native.w||protect.h!=native.h))return 0;
    if(flags&MFB3D_INSIDE_BLANK) {
        /* Protect centered rendered view, at least half native width/height. This excludes tiny
         * coincidences and requires the engine explicitly describe the letterboxed scene.
         */
        if(protect.w<native.w/2 || protect.h<native.h/2 ||
           protect.x!=native.x+(native.w-protect.w)/2 || protect.y<native.y+(native.h-protect.h)/2)return 0;
    }
    unsigned rowsz=0,palsz=0;
    if(format==MFB3D_RGB565)rowsz=dest.w*2;
    else if(format==MFB3D_INDEX8){rowsz=dest.w;palsz=512;}
    else if(format==MFB3D_INDEX4){rowsz=(dest.w+1)/2;palsz=32;}
    else return 0;
    if(stride<rowsz || stride>1280 || src>d || pal>d)return 0;
    const size_t len=(size_t)(dest.h-1)*stride+rowsz;
    if(len>d-src || (palsz && (palsz>d-pal || mfb3d_overlap(src,len,pal,palsz))))return 0;
    for(unsigned i=56;i<MFB3D_HEADER;i++)if(mfb3d_u8(mem,d+i))return 0;
    p->mem=mem;p->src=src;p->pal=pal;p->stride=stride;p->format=format;p->flags=flags;p->blank=blank;
    p->dest=dest;p->protect=protect;p->seq=seq;
    return 1;
}
/* On success, copy the engine's real pixels only into explicitly supplied extension.
 * A rejected packet does not change a single output pixel.
 * Canvas pitch is measured in uint16_t RGB565 pixels.
 */
static unsigned mfb3d_apply(mfb3d_ram mem,uint16_t *canvas,unsigned width,unsigned height,
                            size_t pitch,mfb3d_rect native) {
    mfb3d_packet p;
    if(!canvas || pitch<width || !mfb3d_decode(mem,width,height,native,&p))return 0;
    const mfb3d_rect q=p.protect;
    for(unsigned y=q.y;y<q.y+q.h;y++)
        for(unsigned x=q.x;x<q.x+q.w;x++)
            if(canvas[(size_t)y*pitch+x]!=mfb3d_pixel(&p,x,y))return 0;
    /* Guest and renderer run on same core thread; still reject an uncommitted/changed header. */
    const size_t d=mem.size-MFB3D_HEADER;
    if(mfb3d_u32(mem,d+16)!=p.seq || mfb3d_u32(mem,d+20)!=~p.seq)return 0;
    unsigned extended=0;
    const mfb3d_rect e=p.dest;
    for(unsigned y=e.y;y<e.y+e.h;y++) {
        /* Skip the protected center in one step instead of revisiting its pixels. */
        for(unsigned x=e.x;x<e.x+e.w;) {
            if(mfb3d_contains(q,x,y)){x=q.x+q.w;continue;}
            uint16_t *dst=canvas+(size_t)y*pitch+x;
            if(!mfb3d_contains(native,x,y) || ((p.flags&MFB3D_INSIDE_BLANK)&&*dst==p.blank)) {
                *dst=mfb3d_pixel(&p,x,y);extended++;
            }
            x++;
        }
    }
    return extended;
}
#endif
