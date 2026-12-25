#ifndef MICHAELBOY_SCENE_ADAPTER_H
#define MICHAELBOY_SCENE_ADAPTER_H
/* Optional title-specific guest scene bridge. It is deliberately dormant for
 * every unrecognized image; normal PPU exterior, layer menus and saves stay
 * on the existing path. Registered engines use their own decoded world and
 * sprite output and never overwrite the original LCD pixels. */
#include "smbdx-open.h"
#include "wl2-world.h"
typedef enum { SCENE_NONE, SCENE_SMBDX, SCENE_WL2 } scene_kind;
static scene_kind scene_current;
static void scene_detect(GB_gameboy_t*g,const char*key){
    scene_current=dx_configure(g,key)?SCENE_SMBDX:wl_key(key)?SCENE_WL2:SCENE_NONE;
    azgb_scene_bg=scene_current==SCENE_WL2?wl_bg:NULL;
}
static void scene_mode(GB_gameboy_t*g,int mode){if(scene_current==SCENE_SMBDX)dx_set_mode(g,mode);}
static void scene_after_frame(GB_gameboy_t*g){if(scene_current==SCENE_SMBDX)dx_post_frame(g);}
static void scene_prepare_line(GB_gameboy_t*g,unsigned y){if(scene_current==SCENE_WL2&&y==0)wl_begin(g,&wl_current);}
static void scene_compose(GB_gameboy_t*g,struct gb_layers l,uint32_t*out,uint8_t sx,uint8_t sy){
    if(scene_current==SCENE_SMBDX&&dx_overlay_bg(g,l,out,sx,sy))
        dx_overlay_objects(g,l,out,sx,sy);
}
#endif
