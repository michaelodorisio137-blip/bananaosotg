#ifndef MIKEOS_WARIO_COLOR_H
#define MIKEOS_WARIO_COLOR_H
#include "gb.h"
void wc_attach(GB_gameboy_t *g);
void wc_detach(void);
bool wc_external_loaded(void);
void wc_prepare_line(void);
extern GB_gameboy_t *wc_game;
/* returns pointer to packed 4-bit material labels for this exact 8x16 sprite */
const uint8_t *wc_object(GB_gameboy_t *g,unsigned index);
static inline unsigned wc_material(const uint8_t *mask,unsigned x,unsigned y) {
    if(!mask||x>=8||y>=16)return 0;
    unsigned i=y*8+x;return (mask[i>>1]>>(4*(i&1)))&15;
}
uint32_t wc_rgb(GB_gameboy_t *g,unsigned material,uint32_t original);
uint32_t wc_slow_pixel(GB_gameboy_t *g,unsigned index,unsigned x,unsigned y,uint32_t original);
#endif
