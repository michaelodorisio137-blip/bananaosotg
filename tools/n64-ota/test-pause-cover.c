#define _GNU_SOURCE
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
static uint32_t frame[640*480];
static uint32_t *pixels=frame;
static const unsigned pitch=640*sizeof(uint32_t);
#include "pause-cover.inc"
int main(int argc,char **argv)
{
    assert(argc==2);
    unsetenv("AZEEZ_N64_LOCAL_BOX_ART");
    gui_cover_load();assert(!gui_cover_available());
    gui_cover_checked=0;
    assert(!setenv("AZEEZ_N64_LOCAL_BOX_ART",argv[1],1));
    gui_cover_load();assert(gui_cover_available());
    gui_cover_blit();
    const uint32_t a=frame[0],b=frame[639];
    assert(a!=b);
    for(unsigned i=0;i<640*480;i++) {
        uint32_t v=frame[i];
        for(unsigned c=0;c<3;++c, v>>=8)assert((v&255)<=72);
    }
    free(gui_cover);
}
