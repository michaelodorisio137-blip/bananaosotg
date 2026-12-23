#include "hud-compose.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    uint32_t text=0x80ff0000u,blue=0xa8ac6824u;
    assert(rf_hud_over(0,text)==text);
    assert(rf_hud_over(blue,0)==blue);
    assert(rf_hud_over(blue,0xff0000ffu)==0xff0000ffu);
    uint32_t a=rf_hud_over(blue,text);assert((a>>24)==212);
    assert((a&255)<36 && ((a>>16)&255)>172);
    assert(rf_hud_over(0x00000000u,0x40000000u)==0x40000000u);
    puts("PASS alpha-aware translucent text over transparent and blue HUD, no chroma key fringe");
}
