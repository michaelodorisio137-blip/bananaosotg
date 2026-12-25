#ifndef MIKEOS_SATURN_CONTRACT_H
#define MIKEOS_SATURN_CONTRACT_H
/* Native TVMD dot clocks are distinct CRT sample rates.  Output is always
 * 4:3; preserve integer rows where possible and only resample oversize
 * modes (704 samples, 256/512 scanlines) that physically cannot fit. */
typedef struct MikeSaturnCanvas { int w,h,x,y,dw,dh; } MikeSaturnCanvas;
static inline MikeSaturnCanvas mike_saturn_canvas(int w,int h,int high)
{
    MikeSaturnCanvas c;
    int wide = high || w > 320 || h > 240;
    c.w = wide ? 640 : 320;
    c.h = wide ? 480 : 240;
    c.dw = c.w;
    /* 224-line modes normally use real VDP2 extension to 240, but
     * interlaced 448 retains genuine lines centered rather than stretching. */
    if (h == 224) c.dh = wide ? 448 : 224;
    else if (h == 448) c.dh = 448;
    else c.dh = c.h;
    c.x = 0;
    c.y = (c.h-c.dh)/2;
    return c;
}
static inline int mike_saturn_extended_height(int w,int h,int interlace)
{
    if (!interlace && h == 224 &&
        (w == 320 || w == 352 || w == 640 || w == 704)) return 240;
    return h;
}
typedef struct MikeSaturnFilterState { int mode, previous_option, held; } MikeSaturnFilterState;
static inline void mike_saturn_filter_option(MikeSaturnFilterState *s,int mode)
{
    mode = !!mode;
    if (s->previous_option != mode) {
        s->previous_option=mode;
        s->mode=mode;
    }
}
static inline int mike_saturn_filter_button(MikeSaturnFilterState *s,int l3,int r3)
{
    int changed = l3 && !s->held && !r3;
    if (changed) s->mode = !s->mode;
    s->held=!!l3;
    return changed;
}
#endif
