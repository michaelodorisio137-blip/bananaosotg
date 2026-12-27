#include <assert.h>
#include <stdio.h>
#include "fixed-panel.h"
static void finish(uint8_t*r){r[0x14d]=0;for(unsigned i=0x134;i<=0x14c;i++)r[0x14d]=(uint8_t)(r[0x14d]-r[i]-1);}
int main(void){
 uint8_t r[0x150]={0};r[0x143]=0x80;r[0x147]=0x1b;r[0x14b]=0x33;r[0x144]='0';r[0x145]='1';
 memcpy(r+0x134,"G&W GALLERY2",12);finish(r);
 assert(fixed_panel_gallery(r,sizeof r));assert(!fixed_panel_gallery(r,0x149));
 struct gb_layers l=layers_auto_default();assert(fixed_panel_enabled(true,l));l.layout=0;assert(!fixed_panel_enabled(true,l));
 l.layout=1;l.state[LAYER_WIN]=LAYER_EXTEND;assert(!fixed_panel_enabled(true,l));
 l=layers_auto_default();l.state[LAYER_BG]=LAYER_EXTEND;assert(!fixed_panel_enabled(true,l));
 memcpy(r+0x134,"G&WGALLERY3AGQE",15);finish(r);assert(fixed_panel_gallery(r,sizeof r));r[0x14d]^=1;assert(!fixed_panel_gallery(r,sizeof r));r[0x134]='X';finish(r);assert(!fixed_panel_gallery(r,sizeof r));
 puts("PASS Gallery 2/3 identity and manual override");
}
