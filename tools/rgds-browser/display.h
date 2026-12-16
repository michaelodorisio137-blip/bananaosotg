#ifndef RGDS_WPE_DISPLAY_H
#define RGDS_WPE_DISPLAY_H
#include <wpe/wpe-platform.h>
typedef gboolean (*ds_pixels_fn)(const void*,int width,int height,unsigned stride,void*);
WPEDisplay* ds_display_new(ds_pixels_fn,void*);
#endif
