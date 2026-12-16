#include "viewport.h"
#include <stdint.h>
static int bound64(int64_t x,int hi){return x<0?0:x>hi?hi:(int)x;}
struct ds_layout ds_layout_new(void){
    return (struct ds_layout){ .mode=DS_OVERVIEW,.zoom=100,.render_w=1280,.render_h=960 };
}
static int detail_w(const struct ds_layout* d){return PANEL_WIDTH*100/d->zoom;}
static int detail_h(const struct ds_layout* d){return (PANEL_HEIGHT-(d->swap?BAR_HEIGHT:0))*100/d->zoom;}
void ds_pan(struct ds_layout* d,int dx,int dy){
    d->px=bound64((int64_t)d->px+dx,d->render_w-detail_w(d));
    d->py=bound64((int64_t)d->py+dy,d->render_h-detail_h(d));
}
void ds_layout_mode(struct ds_layout* d,enum ds_mode m){
    d->mode=m;d->px=d->py=0;
    d->render_w=m==DS_OVERVIEW?1280:PANEL_WIDTH;
    d->render_h=m==DS_OVERVIEW?960:PANEL_HEIGHT*2-BAR_HEIGHT;
}
struct ds_rect ds_overview(const struct ds_layout* d){
    int h=PANEL_HEIGHT-(!d->swap?BAR_HEIGHT:0), w=PANEL_WIDTH;
    if (w*d->render_h>h*d->render_w)w=h*d->render_w/d->render_h;
    else h=w*d->render_h/d->render_w;
    return (struct ds_rect){(PANEL_WIDTH-w)/2,((PANEL_HEIGHT-(!d->swap?BAR_HEIGHT:0))-h)/2,w,h};
}
struct ds_rect ds_detail(const struct ds_layout* d){
    return (struct ds_rect){d->px,d->py,detail_w(d),detail_h(d)};
}
struct ds_rect ds_scope(const struct ds_layout* d){
    struct ds_rect a=ds_overview(d), b=ds_detail(d);
    return (struct ds_rect){a.x+b.x*a.w/d->render_w,a.y+b.y*a.h/d->render_h,
                            b.w*a.w/d->render_w,b.h*a.h/d->render_h};
}
void ds_point_scope(struct ds_layout* d,int x,int y){
    if(d->mode!=DS_OVERVIEW)return;
    struct ds_rect a=ds_overview(d);
    x=bound64((int64_t)x-a.x,a.w);y=bound64((int64_t)y-a.y,a.h);
    d->px=bound64(x*d->render_w/a.w-detail_w(d)/2,d->render_w-detail_w(d));
    d->py=bound64(y*d->render_h/a.h-detail_h(d)/2,d->render_h-detail_h(d));
}
struct ds_rect ds_small_screen_source(int panel){
    return (struct ds_rect){0,panel?PANEL_HEIGHT:0,PANEL_WIDTH,PANEL_HEIGHT-(panel?BAR_HEIGHT:0)};
}
bool ds_touch_document(const struct ds_layout* d,int panel,int x,int y,int* wx,int* wy){
    const int h=PANEL_HEIGHT-(panel?BAR_HEIGHT:0);
    if(panel<0||panel>1||x<0||x>=PANEL_WIDTH||y<0||y>=h)return false;
    if(d->mode==DS_SMALL_SCREEN){*wx=x;*wy=y+ds_small_screen_source(panel).y;return true;}
    if(panel!=d->swap)return false;
    struct ds_rect a=ds_detail(d);
    *wx=a.x+x*a.w/PANEL_WIDTH; *wy=a.y+y*a.h/h;
    return true;
}
