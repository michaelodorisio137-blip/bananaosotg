#include "display.h"
#include <stdint.h>

typedef struct { WPEDisplay parent; ds_pixels_fn draw; void* ctx; } DsDisplay;
typedef WPEDisplayClass DsDisplayClass;
typedef struct { WPEView parent; } DsView;
typedef WPEViewClass DsViewClass;
typedef struct { WPEToplevel parent; } DsTop;
typedef WPEToplevelClass DsTopClass;

G_DEFINE_TYPE(DsDisplay,ds_display,WPE_TYPE_DISPLAY)
G_DEFINE_TYPE(DsView,ds_view,WPE_TYPE_VIEW)
G_DEFINE_TYPE(DsTop,ds_top,WPE_TYPE_TOPLEVEL)
static void ds_display_init(DsDisplay* display){(void)display;}
static void ds_view_init(DsView* view){(void)view;}
static void ds_top_init(DsTop* top){(void)top;}
static gboolean connected(WPEDisplay* d,GError** e){(void)d;(void)e;return TRUE;}
static WPEView* create_view(WPEDisplay* d){return g_object_new(ds_view_get_type(),"display",d,NULL);}
static WPEToplevel* create_top(WPEDisplay* d,guint max){
    (void)max;
    WPEToplevel* top=g_object_new(ds_top_get_type(),"display",d,NULL);
    wpe_toplevel_state_changed(top,WPE_TOPLEVEL_STATE_ACTIVE);
    return top;
}
static void ds_display_class_init(DsDisplayClass* c){
    c->connect=connected;
    c->create_view=create_view;
    c->create_toplevel=create_top;
    /* No DRM render node here: WebKit's shared-memory fallback feeds SDL's two physical outputs. */
}
static gboolean render(WPEView* view,WPEBuffer* buffer,const WPERectangle* damage,guint n,GError** error){
    (void)damage;(void)n;
    DsDisplay* d=(DsDisplay*)wpe_view_get_display(view);
    if(!WPE_IS_BUFFER_SHM(buffer) || wpe_buffer_shm_get_format(WPE_BUFFER_SHM(buffer))!=WPE_PIXEL_FORMAT_ARGB8888){
        g_set_error_literal(error,WPE_VIEW_ERROR,WPE_VIEW_ERROR_RENDER_FAILED,"Expected shared ARGB pixels");
        return FALSE;
    }
    int w=wpe_buffer_get_width(buffer),h=wpe_buffer_get_height(buffer);
    guint stride=wpe_buffer_shm_get_stride(WPE_BUFFER_SHM(buffer));
    gsize length=0;
    const void* data=g_bytes_get_data(wpe_buffer_shm_get_data(WPE_BUFFER_SHM(buffer)),&length);
    if(w<=0||h<=0||w>4096||h>4096||stride<(guint)w*4u||(uint64_t)stride*(guint)h>length||
       !d->draw(data,w,h,stride,d->ctx)){
        g_set_error_literal(error,WPE_VIEW_ERROR,WPE_VIEW_ERROR_RENDER_FAILED,"Could not copy the page buffer");
        return FALSE;
    }
    g_object_ref(buffer);
    wpe_view_buffer_rendered(view,buffer);
    wpe_view_buffer_released(view,buffer);
    g_object_unref(buffer);
    return TRUE;
}
static void ds_view_class_init(DsViewClass* c){c->render_buffer=render;}
static gboolean apply_view_size(WPEToplevel* top,WPEView* view,gpointer unused){
    (void)unused;
    int w=0,h=0;
    wpe_toplevel_get_size(top,&w,&h);
    wpe_view_resized(view,w,h);
    return FALSE;
}
static gboolean resize(WPEToplevel* top,int w,int h){
    wpe_toplevel_resized(top,w,h);
    wpe_toplevel_foreach_view(top,apply_view_size,NULL);
    return TRUE;
}
static void ds_top_class_init(DsTopClass* c){c->resize=resize;}
WPEDisplay* ds_display_new(ds_pixels_fn fn,void* ctx){
    DsDisplay* d=g_object_new(ds_display_get_type(),NULL);
    d->draw=fn;d->ctx=ctx;
    return WPE_DISPLAY(d);
}
