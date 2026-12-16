#ifndef RGDS_BROWSER_VIEWPORT_H
#define RGDS_BROWSER_VIEWPORT_H
#include <stdbool.h>

enum { PANEL_WIDTH = 640, PANEL_HEIGHT = 480, BAR_HEIGHT = 44 };
enum ds_mode { DS_OVERVIEW, DS_SMALL_SCREEN };
struct ds_rect { int x,y,w,h; };
struct ds_layout {
    enum ds_mode mode;
    bool swap;
    int px,py,zoom,render_w,render_h;
};
struct ds_layout ds_layout_new(void);
void ds_layout_mode(struct ds_layout*,enum ds_mode);
struct ds_rect ds_overview(const struct ds_layout*);
struct ds_rect ds_detail(const struct ds_layout*);
struct ds_rect ds_scope(const struct ds_layout*);
void ds_point_scope(struct ds_layout*,int x,int y);
void ds_pan(struct ds_layout*,int dx,int dy);
bool ds_touch_document(const struct ds_layout*,int panel,int x,int y,int* wx,int* wy);
struct ds_rect ds_small_screen_source(int panel);
#endif
