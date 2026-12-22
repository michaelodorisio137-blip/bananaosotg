#include "adblock.h"
#include <glib/gstdio.h>

/* Conservative, browser-local domain list. Blocks advertising requests, not
   arbitrary names containing "ad". Normal first-party content is left alone.
   The list is intentionally small to keep compilation fast on the RG DS. */
static const char* const domains[] = {
    "doubleclick.net", "googlesyndication.com", "googleadservices.com",
    "adservice.google.com", "adnxs.com", "adsrvr.org", "rubiconproject.com",
    "openx.net", "pubmatic.com", "criteo.com", "criteo.net", "taboola.com",
    "outbrain.com", "amazon-adsystem.com", "smartadserver.com",
    "adform.net", "bidswitch.net", "indexww.com", "casalemedia.com",
    "advertising.com", "yieldmo.com", "adroll.com", "33across.com",
    "sharethrough.com", "lijit.com", "adcolony.com", "ads-twitter.com"
};
static GBytes* rules(const char* fixture,GError** error){
    if(fixture){
        char* contents=NULL;gsize size=0;
        if(!g_file_get_contents(fixture,&contents,&size,error))return NULL;
        if(size>1024*1024){g_free(contents);g_set_error_literal(error,G_IO_ERROR,G_IO_ERROR_INVALID_DATA,"Test filter too large");return NULL;}
        return g_bytes_new_take(contents,size);
    }
    GString* json=g_string_new("[");
    for(gsize i=0;i<G_N_ELEMENTS(domains);++i){
        if(i)g_string_append_c(json,',');
        g_string_append(json,"{\"trigger\":{\"url-filter\":\"^https?://([^/:]+\\\\.)?");
        for(const char* p=domains[i];*p;p++){
            if(*p=='.')g_string_append(json,"\\\\.");
            else g_string_append_c(json,*p);
        }
        g_string_append(json,"([/:]|$)\"},\"action\":{\"type\":\"block\"}}");
    }
    g_string_append_c(json,']');
    gsize size=json->len;
    return g_bytes_new_take(g_string_free(json,FALSE),size);
}
struct result { gboolean done; WebKitUserContentFilter* filter; GError* error; };
static void compiled(GObject* store,GAsyncResult* async,gpointer arg){
    struct result* r=arg;
    r->filter=webkit_user_content_filter_store_save_finish(WEBKIT_USER_CONTENT_FILTER_STORE(store),async,&r->error);
    r->done=TRUE;
}
static gboolean cancel_compile(gpointer arg){g_cancellable_cancel(G_CANCELLABLE(arg));return G_SOURCE_REMOVE;}
WebKitUserContentFilter* rgds_adblock_compile(const char* fixture,GError** error){
    g_autoptr(GBytes) json=rules(fixture,error);
    if(!json)return NULL;
    g_autofree char* path=g_build_filename(g_get_user_cache_dir(),"mikeos-browser","adblock",NULL);
    if(g_mkdir_with_parents(path,0700)!=0){
        g_set_error_literal(error,G_IO_ERROR,G_IO_ERROR_FAILED,"Cannot create private content-filter cache");
        return NULL;
    }
    g_autoptr(WebKitUserContentFilterStore) store=webkit_user_content_filter_store_new(path);
    g_autoptr(GCancellable) cancel=g_cancellable_new();
    struct result r={0};
    guint source=g_timeout_add_seconds(20,cancel_compile,cancel);
    webkit_user_content_filter_store_save(store,fixture?"fixture":"mikeos-default",json,cancel,compiled,&r);
    while(!r.done)g_main_context_iteration(NULL,TRUE);
    if(g_main_context_find_source_by_id(NULL,source))g_source_remove(source);
    if(r.error){g_propagate_error(error,r.error);return NULL;}
    return r.filter;
}
