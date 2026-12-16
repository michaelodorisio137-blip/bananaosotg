#include "viewport.h"
#include <assert.h>
#include <stdio.h>
int main(void){
    struct ds_layout d=ds_layout_new();
    int x,y;
    assert(ds_touch_document(&d,0,10,20,&x,&y)&&x==10&&y==20);
    assert(!ds_touch_document(&d,1,5,5,&x,&y));
    struct ds_rect ov=ds_overview(&d);
    ds_point_scope(&d,ov.x+ov.w/2,ov.y+ov.h/2);
    assert(d.px>=318&&d.px<=320&&d.py==240);
    struct ds_rect highlight=ds_scope(&d);
    assert(highlight.x>=ov.x&&highlight.y>=ov.y&&highlight.x+highlight.w<=ov.x+ov.w);
    ds_point_scope(&d,1000000,-1000000);
    assert(d.px==640&&d.py==0);
    d.swap=true;
    assert(!ds_touch_document(&d,0,0,0,&x,&y));
    assert(ds_touch_document(&d,1,0,0,&x,&y)&&x==640&&y==0);
    ds_layout_mode(&d,DS_SMALL_SCREEN);
    assert(ds_small_screen_source(0).h==480&&ds_small_screen_source(1).y==480);
    assert(ds_touch_document(&d,1,639,435,&x,&y)&&y==915);
    assert(!ds_touch_document(&d,1,639,436,&x,&y)); /* toolbar remains native */
    puts("PASS: DS overview scope, screen swap, bottom touch, and continuous fit-to-width seams");
}
