/* Native browser chrome for a two-display handheld. The web process never owns the toolbar. */
#include <SDL.h>
#include <SDL_ttf.h>
#include <unistd.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <wpe/webkit.h>
#include "viewport.h"
#include "display.h"
#include "adblock.h"

enum field { NONE, ADDRESS, FORM };
struct ui {
    SDL_Window* win[2];
    SDL_Renderer* renderer[2];
    SDL_Texture* frame[2];
    SDL_Texture* overview_map[2];
    GCancellable* snapshot;
    unsigned page_serial;
    int doc_w,doc_h,doc_x,doc_y,desired_x,desired_y;
    bool seek_pending;
    TTF_Font* font;
    SDL_GameController* pad;
    WebKitWebView* web;
    WebKitUserContentFilter* filter;
    bool adblock;
    WPEView* view;
    struct ds_layout layout;
    enum field field;
    bool dirty,quit,caps,press,scope_drag,changed_pixels;
    int fw,fh,drag_y,drag_x,drag_panel;
    char marks[7][2048],filename[128],source[512];
    WebKitDownload* download;
    bool library,prompt,download_failed;
    char input[2048],notice[180];
};
static volatile sig_atomic_t stopping;
static void halt(int unused){(void)unused;stopping=1;}
static SDL_Rect rect(struct ds_rect r){return (SDL_Rect){r.x,r.y,r.w,r.h};}
static void area(SDL_Renderer* r,SDL_Rect d,unsigned c){
    SDL_SetRenderDrawColor(r,(Uint8)(c>>16),(Uint8)(c>>8),(Uint8)c,255);
    SDL_RenderFillRect(r,&d);
}
static void say(struct ui* u, const char* s){
    g_strlcpy(u->notice,s,sizeof u->notice);u->dirty=true;
}
static void text(struct ui* u,int panel,SDL_Rect d,const char* value,unsigned color){
    if(!value||!*value)return;
    /* Font/texture lifetime is one draw; never read untrusted markup as native UI. */
    SDL_Color c={(Uint8)(color>>16),(Uint8)(color>>8),(Uint8)color,255};
    SDL_Surface* s=TTF_RenderUTF8_Blended(u->font,value,c);
    if(!s)return;
    SDL_Renderer* r=u->renderer[panel];
    SDL_Texture* t=SDL_CreateTextureFromSurface(r,s);
    SDL_Rect src={0,0,s->w<d.w?s->w:d.w,s->h<d.h?s->h:d.h};
    SDL_Rect out={d.x,d.y,src.w,src.h};
    if(t){SDL_RenderCopy(r,t,&src,&out);SDL_DestroyTexture(t);}
    SDL_FreeSurface(s);
}
static void tile(struct ui* u,SDL_Rect d,const char* value,bool active){
    SDL_Renderer* r=u->renderer[1];
    area(r,d,active?0xd2deef:0xe6e7ea);
    area(r,(SDL_Rect){d.x,d.y,d.w,1},0xffffff);
    area(r,(SDL_Rect){d.x,d.y+d.h-1,d.w,1},0x60646b);
    text(u,1,(SDL_Rect){d.x+6,d.y+6,d.w-10,d.h-8},value,0x26282c);
}
static const char* const toolbar[]={"Back","Forward","Reload","URL","Overview","Fit","Swap","Keys","Ads","Exit"};
static int within(int n,int hi){return n<0||hi<0?0:n>hi?hi:n;}
struct pending { struct ui* ui; unsigned serial; };
static struct pending* pending(struct ui* u){
    struct pending* task=g_new(struct pending,1);
    *task=(struct pending){u,u->page_serial};
    return task;
}
static void clear_map(struct ui* u){
    if(u->snapshot){g_cancellable_cancel(u->snapshot);g_clear_object(&u->snapshot);}
    ++u->page_serial;
    for(int n=0;n<2;++n){if(u->overview_map[n])SDL_DestroyTexture(u->overview_map[n]);u->overview_map[n]=NULL;}
    u->doc_w=u->doc_h=u->doc_x=u->doc_y=0;
    u->seek_pending=false;
}
static struct ds_layout document_layout(const struct ui* u){
    struct ds_layout d=u->layout;
    if(u->doc_w>0&&u->doc_h>0){
        d.render_w=u->doc_w;d.render_h=u->doc_h;
        d.px=u->doc_x+u->layout.px;d.py=u->doc_y+u->layout.py;
    }
    return d;
}
static void snapshot_ready(GObject* obj,GAsyncResult* result,gpointer data){
    g_autofree struct pending* task=data;
    g_autoptr(GError) err=NULL;
    g_autoptr(WebKitImage) img=webkit_web_view_get_snapshot_finish(WEBKIT_WEB_VIEW(obj),result,&err);
    struct ui* u=task->ui;
    if(!img||u->page_serial!=task->serial||u->layout.mode!=DS_OVERVIEW)return;
    int w=webkit_image_get_width(img),h=webkit_image_get_height(img);
    unsigned stride=webkit_image_get_stride(img);
    GBytes* bytes=webkit_image_as_bytes(img); /* borrowed until img is released */
    gsize len=0;
    if(!bytes||w<=0||h<=0||w>4096||h>10000||(guint64)w*h>8000000u||
        stride<(unsigned)w*4u||(guint64)stride*(unsigned)h>g_bytes_get_size(bytes))return;
    const void* raw=g_bytes_get_data(bytes,&len);
    /* Downsample once: browsing a long page never allocates a giant GPU texture. */
    SDL_Surface* full=SDL_CreateRGBSurfaceWithFormatFrom((void*)raw,w,h,32,(int)stride,SDL_PIXELFORMAT_ARGB8888);
    if(!full)return;
    struct ds_layout lay=u->layout;lay.render_w=w;lay.render_h=h;
    struct ds_rect box=ds_overview(&lay);
    if(box.w<1)box.w=1;
    if(box.h<1)box.h=1;
    SDL_Surface* small=SDL_CreateRGBSurfaceWithFormat(0,box.w,box.h,32,SDL_PIXELFORMAT_ARGB8888);
    if(small&&SDL_BlitScaled(full,NULL,small,NULL)==0){
        for(int i=0;i<2;++i){
            if(u->overview_map[i])SDL_DestroyTexture(u->overview_map[i]);
            u->overview_map[i]=SDL_CreateTextureFromSurface(u->renderer[i],small);
        }
        u->doc_w=w;u->doc_h=h;u->dirty=true;
    }
    if(small)SDL_FreeSurface(small);
    SDL_FreeSurface(full);
}
static int prop(JSCValue* array,guint i){
    g_autoptr(JSCValue) v=jsc_value_object_get_property_at_index(array,i);
    if(!v||!jsc_value_is_number(v))return 0;
    double f=jsc_value_to_double(v);
    return f>=0&&f<1000000.0?(int)f:0;
}
static void got_extent(GObject* obj,GAsyncResult* result,gpointer data){
    g_autofree struct pending* task=data;
    struct ui* u=task->ui;
    g_autoptr(JSCValue) v=webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(obj),result,NULL);
    if(!v||u->page_serial!=task->serial||u->layout.mode!=DS_OVERVIEW)return;
    int w=prop(v,0),h=prop(v,1);
    if(w<=0||h<=0||w>4096||h>10000||(guint64)w*h>8000000u)return;
    u->doc_x=prop(v,2);u->doc_y=prop(v,3);
    webkit_web_view_get_snapshot(u->web,WEBKIT_SNAPSHOT_REGION_FULL_DOCUMENT,WEBKIT_SNAPSHOT_OPTIONS_NONE,
                                 u->snapshot,snapshot_ready,pending(u));
}
static void map_page(struct ui* u){
    clear_map(u);
    if(u->layout.mode!=DS_OVERVIEW)return;
    u->snapshot=g_cancellable_new();
    webkit_web_view_evaluate_javascript(u->web,
       "[document.documentElement.scrollWidth,document.documentElement.scrollHeight,scrollX,scrollY]",
        -1,"ds-native",NULL,u->snapshot,got_extent,pending(u));
}
static void seek_result(GObject* obj,GAsyncResult* result,gpointer data){
    g_autofree struct pending* task=data;
    struct ui* u=task->ui;
    g_autoptr(JSCValue) v=webkit_web_view_evaluate_javascript_finish(WEBKIT_WEB_VIEW(obj),result,NULL);
    if(u->page_serial!=task->serial)return;
    if(!v){u->seek_pending=false;return;}
    u->doc_x=prop(v,0);u->doc_y=prop(v,1);
    u->layout.px=within(u->desired_x-u->doc_x,u->layout.render_w-ds_detail(&u->layout).w);
    u->layout.py=within(u->desired_y-u->doc_y,u->layout.render_h-ds_detail(&u->layout).h);
    u->seek_pending=false;u->dirty=true;
}
static void scope_point(struct ui* u,int x,int y){
    struct ds_layout d=document_layout(u);
    ds_point_scope(&d,x,y);
    if(!u->doc_w||!u->doc_h){u->layout.px=d.px;u->layout.py=d.py;return;}
    u->desired_x=d.px;u->desired_y=d.py;
    if(u->seek_pending)return;
    char script[120];snprintf(script,sizeof script,"scrollTo(%d,%d);[scrollX,scrollY]",d.px,d.py);
    u->seek_pending=true;
    webkit_web_view_evaluate_javascript(u->web,script,-1,"ds-native",NULL,u->snapshot,seek_result,pending(u));
}
static const char* const keys[]={"1234567890","qwertyuiop","asdfghjkl.","zxcvbnm/-:"};
static bool http(const char* uri);

#define SLOTS 7
static const char* saved_root(void){
    const char* path=g_getenv("RGDS_BROWSER_SAVED");
    return path&&*path?path:g_get_home_dir();
}
static char* marks_path(void){
    return g_build_filename(saved_root(),"bookmarks.txt",NULL);
}
static void marks_read(struct ui* u){
    g_autofree char* path=marks_path();
    g_autofree char* data=NULL;
    if(!g_file_get_contents(path,&data,NULL,NULL))return;
    g_auto(GStrv) lines=g_strsplit(data,"\n",SLOTS+1);
    for(int i=0;i<SLOTS&&lines[i];i++)
        if(http(lines[i])&&strlen(lines[i])<sizeof u->marks[i])
            g_strlcpy(u->marks[i],lines[i],sizeof u->marks[i]);
}
static bool mark_change(struct ui* u,int slot,const char* uri){
    if(slot<0||slot>=SLOTS||(*uri&&(!http(uri)||strpbrk(uri,"\r\n")||strlen(uri)>=sizeof u->marks[0])))return false;
    g_autofree char* path=marks_path();
    g_autoptr(GString) buf=g_string_new(NULL);
    for(int i=0;i<SLOTS;i++)g_string_append_printf(buf,"%s\n",i==slot?uri:u->marks[i]);
    if(!g_file_set_contents(path,buf->str,buf->len,NULL))return false;
    g_strlcpy(u->marks[slot],uri,sizeof u->marks[slot]);
    return true;
}
static void download_done(WebKitDownload* d,gpointer ctx){
    struct ui* u=ctx;
    if(u->download!=d)return;
    if(!u->download_failed)say(u,"Saved in Downloads");
    u->prompt=false;
    g_clear_object(&u->download);
}
static void download_error(WebKitDownload* d,GError* error,gpointer ctx){
    (void)d;(void)error;
    struct ui* u=ctx;
    u->download_failed=true;
    say(u,"Download stopped");
}
static gboolean destination(WebKitDownload* d,const char* suggested,gpointer ctx){
    struct ui* u=ctx;
    WebKitURIResponse* response=webkit_download_get_response(d);
    const char* url=response?webkit_uri_response_get_uri(response):NULL;
    if(!http(url)){webkit_download_cancel(d);return TRUE;}
    g_autofree char* base=g_path_get_basename(suggested&&*suggested?suggested:"download");
    for(char* p=base;*p;p++)if(!g_ascii_isalnum(*p)&&!strchr(".-_",*p))*p='_';
    g_snprintf(u->filename,sizeof u->filename,"%08x-%.96s",g_random_int(),base);
    g_strlcpy(u->source,url,sizeof u->source);
    u->prompt=true;u->dirty=true;u->press=false;
    return TRUE;
}
static void start_download(WebKitNetworkSession* session,WebKitDownload* d,gpointer ctx){
    (void)session;
    struct ui* u=ctx;
    if(u->download){webkit_download_cancel(d);return;}
    u->download=g_object_ref(d);
    u->download_failed=false;
    g_signal_connect(d,"failed",G_CALLBACK(download_error),u);
    g_signal_connect(d,"finished",G_CALLBACK(download_done),u);
    g_signal_connect(d,"decide-destination",G_CALLBACK(destination),u);
}
static void approve(struct ui* u,bool save){
    u->prompt=false;
    g_autofree char* dir=g_build_filename(saved_root(),"Downloads",NULL);
    if(!save||g_mkdir_with_parents(dir,0700)||g_file_test(dir,G_FILE_TEST_IS_SYMLINK)){
        webkit_download_cancel(u->download);return;
    }
    g_autofree char* path=g_build_filename(dir,u->filename,NULL);
    say(u,"Downloading...");
    webkit_download_set_allow_overwrite(u->download,FALSE);
    webkit_download_set_destination(u->download,path);
}
static void panel(struct ui* u){
    area(u->renderer[1],(SDL_Rect){0,0,640,436},0xcbd2db);
    if(u->prompt){
        text(u,1,(SDL_Rect){12,50,614,28},"Save this file to Downloads?",0x203044);
        text(u,1,(SDL_Rect){12,90,614,28},u->filename,0x203044);
        text(u,1,(SDL_Rect){12,130,614,28},u->source,0x203044);
        tile(u,(SDL_Rect){10,230,300,46},"Cancel",false);
        tile(u,(SDL_Rect){330,230,300,46},"Save",true);
        return;
    }
    tile(u,(SDL_Rect){10,8,464,42},"Bookmark this page",true);
    tile(u,(SDL_Rect){480,8,150,42},"Close",false);
    for(int i=0;i<SLOTS;i++){
        tile(u,(SDL_Rect){10,58+i*46,528,42},*u->marks[i]?u->marks[i]:"Empty",false);
        if(*u->marks[i])tile(u,(SDL_Rect){542,58+i*46,88,42},"Remove",false);
    }
    tile(u,(SDL_Rect){10,384,620,42},u->download?"Cancel download":"No active download",false);
}

static void draw(struct ui* u){
    const char* uri=webkit_web_view_get_uri(u->web);
    for(int p=0;p<2;++p){
        SDL_Renderer* r=u->renderer[p];
        const int ph=PANEL_HEIGHT-(p?BAR_HEIGHT:0);
        area(r,(SDL_Rect){0,0,PANEL_WIDTH,PANEL_HEIGHT},0xe9ebef);
        if(u->frame[p]&&u->fw==u->layout.render_w&&u->fh==u->layout.render_h){
            SDL_Rect out={0,0,PANEL_WIDTH,ph};
            if(u->layout.mode==DS_SMALL_SCREEN){
                SDL_Rect src=rect(ds_small_screen_source(p));
                SDL_RenderCopy(r,u->frame[p],&src,&out);
            }else if(p==u->layout.swap){
                SDL_Rect src=rect(ds_detail(&u->layout));
                SDL_RenderCopy(r,u->frame[p],&src,&out);
            }else {
                struct ds_layout d=document_layout(u);
                out=rect(ds_overview(&d));
                SDL_RenderCopy(r,u->overview_map[p]?u->overview_map[p]:u->frame[p],NULL,&out);
                SDL_Rect scope=rect(ds_scope(&d));
                SDL_SetRenderDrawColor(r,186,34,48,255);
                SDL_RenderDrawRect(r,&scope);
                ++scope.x;++scope.y;scope.w-=2;scope.h-=2;
                SDL_RenderDrawRect(r,&scope);
            }
        }else text(u,p,(SDL_Rect){12,16,616,40},u->notice,0x292c32);
        if(p){
            if(u->field!=NONE){
                area(r,(SDL_Rect){0,168,640,268},0xb7bec9);
                tile(u,(SDL_Rect){8,177,624,34},u->field==ADDRESS?u->input:"Type into the selected field",false);
                for(unsigned row=0;row<4;++row)for(int col=0;col<10;++col){
                    char label[2]={keys[row][col],0};
                    if(u->caps)label[0]=(char)g_ascii_toupper(label[0]);
                    tile(u,(SDL_Rect){10+62*col,216+40*(int)row,59,36},label,false);
                }
                tile(u,(SDL_Rect){10,380,106,38},"Shift",u->caps);
                tile(u,(SDL_Rect){120,380,186,38},"Space",false);
                tile(u,(SDL_Rect){310,380,110,38},"Delete",false);
                tile(u,(SDL_Rect){424,380,100,38},"Enter",false);
                tile(u,(SDL_Rect){528,380,102,38},"Close",false);
            }
            if(u->library||u->prompt)panel(u);
            area(r,(SDL_Rect){0,436,640,44},0xb5bbc5);
            /* Keep the origin in trusted chrome rather than letting pages draw their own address bar. */
            text(u,1,(SDL_Rect){6,437,548,16},u->notice[0]?u->notice:(uri?uri:""),0x282b31);
            area(r,(SDL_Rect){556,436,82,18},0xe6e7ea);
            text(u,1,(SDL_Rect){572,436,64,18},"Saved",0x203044);
            for(int n=0;n<10;++n)tile(u,(SDL_Rect){1+n*64,454,62,24},toolbar[n],
                (n==4&&u->layout.mode==DS_OVERVIEW)||(n==5&&u->layout.mode==DS_SMALL_SCREEN)||(n==8&&u->adblock));
        }
        SDL_RenderPresent(r);
    }
    u->dirty=false;
}
static gboolean pixels(const void* bytes,int w,int h,unsigned stride,void* ctx){
    struct ui* u=ctx;
    if(w!=u->fw||h!=u->fh){
        for(int p=0;p<2;++p){if(u->frame[p])SDL_DestroyTexture(u->frame[p]);u->frame[p]=NULL;}
        u->fw=w;u->fh=h;
    }
    for(int p=0;p<2;++p){
        if(!u->frame[p])u->frame[p]=SDL_CreateTexture(u->renderer[p],SDL_PIXELFORMAT_ARGB8888,SDL_TEXTUREACCESS_STREAMING,w,h);
        if(!u->frame[p]||SDL_UpdateTexture(u->frame[p],NULL,bytes,(int)stride)<0)return FALSE;
    }
    const guint8* raw=bytes;
    guint32 first, sample;
    memcpy(&first,raw,sizeof first);
    for(int y=4;!u->changed_pixels && y<h;y+=8) for(int x=4;x<w;x+=8){
        memcpy(&sample,raw+(size_t)y*stride+(size_t)x*4,sizeof sample);
        if(sample!=first){u->changed_pixels=true;break;}
    }
    u->dirty=true;
    return TRUE;
}
static bool http(const char* uri){
    if(!uri)return false;
    g_autoptr(GUri) p=g_uri_parse(uri,G_URI_FLAGS_NONE,NULL);
    if(!p||!g_uri_get_host(p)||!*g_uri_get_host(p)||g_uri_get_userinfo(p))return false;
    const char* scheme=g_uri_get_scheme(p);
    return scheme&&(!g_ascii_strcasecmp(scheme,"https")||!g_ascii_strcasecmp(scheme,"http"));
}
static void navigate(struct ui* u,const char* entry){
    g_autofree char* trim=g_strdup(entry?entry:"");
    g_strstrip(trim);
    g_autofree char* search=NULL;
    if(!strstr(trim,"://") && (strchr(trim,' ') || (!strchr(trim,'.') && !strchr(trim,'/'))))
        search=g_uri_escape_string(trim,NULL,FALSE);
    g_autofree char* qualified=search?g_strconcat("https://www.google.com/search?q=",search,NULL):strstr(trim,"://")?g_strdup(trim):g_strconcat("https://",trim,NULL);
    if(!*trim||!http(qualified)){say(u,"Enter an HTTP or HTTPS address.");return;}
    say(u,"Loading...");
    webkit_web_view_load_uri(u->web,qualified);
}
static gboolean policy(WebKitWebView* v,WebKitPolicyDecision* decision,WebKitPolicyDecisionType kind,gpointer ctx){
    if(kind==WEBKIT_POLICY_DECISION_TYPE_RESPONSE){
        WebKitResponsePolicyDecision* response=WEBKIT_RESPONSE_POLICY_DECISION(decision);
        if(webkit_response_policy_decision_is_main_frame_main_resource(response)&&
           !webkit_response_policy_decision_is_mime_type_supported(response)){
            webkit_policy_decision_download(decision);return TRUE;
        }
    }
    if(kind!=WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION&&kind!=WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION)return FALSE;
    WebKitNavigationAction* a=webkit_navigation_policy_decision_get_navigation_action(WEBKIT_NAVIGATION_POLICY_DECISION(decision));
    const char* u=webkit_uri_request_get_uri(webkit_navigation_action_get_request(a));
    if(http(u)&&kind==WEBKIT_POLICY_DECISION_TYPE_NAVIGATION_ACTION)return FALSE;
    if(http(u)&&kind==WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION&&webkit_navigation_action_is_user_gesture(a)){
        g_autofree char* link=g_strdup(u);
        webkit_policy_decision_ignore(decision);
        webkit_web_view_load_uri(v,link);
        return TRUE;
    }
    webkit_policy_decision_ignore(decision);
    say(ctx,kind==WEBKIT_POLICY_DECISION_TYPE_NEW_WINDOW_ACTION?"New window blocked":"Only HTTP and HTTPS pages are supported");
    return TRUE;
}
static gboolean failed(WebKitWebView* v,WebKitLoadEvent at,const gchar* uri,GError* error,gpointer ctx){
    (void)v;(void)at;(void)uri;
    say(ctx,error->message);
    return TRUE;
}
static void load(WebKitWebView *v,WebKitLoadEvent event,gpointer ctx){
    (void)v;
    if(event==WEBKIT_LOAD_STARTED){clear_map(ctx);say(ctx,"Loading...");}
    if(event==WEBKIT_LOAD_FINISHED){
        struct ui* u=ctx;
        if(!strcmp(u->notice,"Loading...")){
            say(ctx,"");
            if(u->layout.mode==DS_OVERVIEW)map_page(u);
        }
    }
}
static void resize_page(struct ui* u){
    WPEToplevel* top=wpe_view_get_toplevel(u->view);
    if(top)wpe_toplevel_resize(top,u->layout.render_w,u->layout.render_h);
    wpe_view_resized(u->view,u->layout.render_w,u->layout.render_h);
    u->dirty=true;
}
static void field(struct ui* u,enum field next){
    u->field=next;
    if(next==ADDRESS){
        const char *uri=webkit_web_view_get_uri(u->web);
        g_strlcpy(u->input,uri?uri:"",sizeof u->input);
        SDL_StartTextInput();
    }else if(next==FORM)SDL_StartTextInput();
    else SDL_StopTextInput();
    u->dirty=true;
}
static void page_key(struct ui* u,guint key){
    wpe_view_focus_in(u->view);
    const WPEEventType kind[]={WPE_EVENT_KEYBOARD_KEY_DOWN,WPE_EVENT_KEYBOARD_KEY_UP};
    for(int i=0;i<2;++i){
        g_autoptr(WPEEvent) e=wpe_event_keyboard_new(kind[i],u->view,WPE_INPUT_SOURCE_KEYBOARD,SDL_GetTicks(),0,0,key);
        wpe_view_event(u->view,e);
    }
}
static void insert(struct ui* u,const char* s){
    if(u->field==ADDRESS&&g_utf8_validate(s,-1,NULL)&&strlen(s)<sizeof u->input-strlen(u->input))
        g_strlcat(u->input,s,sizeof u->input);
    else if(u->field==FORM)for(const char* p=s;*p;p=g_utf8_next_char(p)){
        gunichar c=g_utf8_get_char_validated(p,-1);
        if(c==(gunichar)-1||c==(gunichar)-2)break;
        page_key(u,c<=255?c:0x01000000u|c);
    }
    u->dirty=true;
}
static void edit(struct ui* u,guint key){
    if(u->field==FORM){page_key(u,key);return;}
    if(u->field!=ADDRESS)return;
    if(key==0xff08){char* p=g_utf8_find_prev_char(u->input,u->input+strlen(u->input));if(p)*p=0;}
    if(key==0xff0d){navigate(u,u->input);field(u,NONE);}
    u->dirty=true;
}
static void toolbar_action(struct ui* u,int n){
    switch(n){
    case 0: webkit_web_view_go_back(u->web);break;
    case 1: webkit_web_view_go_forward(u->web);break;
    case 2: if(webkit_web_view_is_loading(u->web))webkit_web_view_stop_loading(u->web);else webkit_web_view_reload(u->web);break;
    case 3: field(u,ADDRESS);break;
    case 4: ds_layout_mode(&u->layout,DS_OVERVIEW);resize_page(u);map_page(u);break;
    case 5: clear_map(u);ds_layout_mode(&u->layout,DS_SMALL_SCREEN);resize_page(u);break;
    case 6: u->layout.swap=!u->layout.swap;ds_pan(&u->layout,0,0);break;
    case 7: field(u,u->field==NONE?FORM:NONE);break;
    case 8: {
        WebKitUserContentManager* cm=webkit_web_view_get_user_content_manager(u->web);
        u->adblock=!u->adblock;
        if(u->adblock)webkit_user_content_manager_add_filter(cm,u->filter);
        else webkit_user_content_manager_remove_filter(cm,u->filter);
        webkit_web_view_reload(u->web);break;
    }
    case 9: u->quit=true;break;
    }
    u->dirty=true;
}
static bool keyboard_touch(struct ui* u,int x,int y){
    if(u->field==NONE||y<168||y>=436)return false;
    if(y>=216&&y<376&&x>=10&&x<630){
        int col=(x-10)/62,row=(y-216)/40;
        char a[2]={keys[row][col],0};
        if(u->caps)a[0]=(char)g_ascii_toupper(a[0]);
        insert(u,a);
    }else if(y>=380&&y<422){
        if(x<118)u->caps=!u->caps;
        else if(x<308)insert(u," ");
        else if(x<422)edit(u,0xff08);
        else if(x<526)edit(u,0xff0d);
        else field(u,NONE);
    }
    u->dirty=true;
    return true;
}
static void scroll(struct ui* u,int panel,int x,int y,int dy){
    int wx,wy;
    if(!ds_touch_document(&u->layout,panel,x,y,&wx,&wy))return;
    g_autoptr(WPEEvent) e=wpe_event_scroll_new(u->view,WPE_INPUT_SOURCE_TOUCHPAD,SDL_GetTicks(),0,0,dy,TRUE,FALSE,wx,wy);
    wpe_view_event(u->view,e);
}
static void tap(struct ui* u,int panel,int x,int y){
    int wx,wy;
    if(!ds_touch_document(&u->layout,panel,x,y,&wx,&wy))return;
    wpe_view_focus_in(u->view);
    for(int i=0;i<2;++i){
        g_autoptr(WPEEvent) e=wpe_event_pointer_button_new(i?WPE_EVENT_POINTER_UP:WPE_EVENT_POINTER_DOWN,u->view,
                 WPE_INPUT_SOURCE_MOUSE,SDL_GetTicks(),i?0:WPE_MODIFIER_POINTER_BUTTON1,1,wx,wy,1);
        wpe_view_event(u->view,e);
    }
}
static void pointer(struct ui* u,int p,int phase,int x,int y){
    if(phase==0){
        u->press=false;
        if(u->prompt){
            if(p==1&&y>=230&&y<276&&((x>=10&&x<310)||(x>=330&&x<630)))approve(u,x>=330);
            return;
        }
        if(p==1&&y>=436&&y<454&&x>=556){field(u,NONE);u->library=!u->library;return;}
        if(u->library){
            if(p!=1)return;
            u->dirty=true;
            if(y>=8&&y<50&&x>=480)u->library=false;
            else if(y>=8&&y<50&&x>=10&&x<474){
                const char* uri=webkit_web_view_get_uri(u->web);
                int slot=-1;
                for(int i=0;i<SLOTS;i++){
                    if(uri&&!strcmp(uri,u->marks[i])){say(u,"Already saved");return;}
                    if(!*u->marks[i]&&slot<0)slot=i;
                }
                if(slot<0)say(u,"Remove a bookmark to free a slot");
                else say(u,uri&&*uri&&mark_change(u,slot,uri)?"Bookmark saved":"Cannot save page");
            }else if(y>=58&&y<380&&(y-58)%46<42){
                int i=(y-58)/46;
                if(!*u->marks[i])return;
                if(x>=542&&x<630)say(u,mark_change(u,i,"")?"Removed":"Cannot remove bookmark");
                else if(x>=10&&x<538){u->library=false;navigate(u,u->marks[i]);}
            }else if(y>=384&&y<426&&u->download)webkit_download_cancel(u->download);
            return;
        }
        if(p==1&&y>=454){toolbar_action(u,x/64);return;}
        if(p==1&&y>=436)return;
        if(p==1&&keyboard_touch(u,x,y))return;
        u->press=true;u->drag_panel=p;u->drag_x=x;u->drag_y=y;
        u->scope_drag=u->layout.mode==DS_OVERVIEW&&p!=u->layout.swap;
        if(u->scope_drag){scope_point(u,x,y);u->dirty=true;}
    }else if(u->press&&p==u->drag_panel&&phase==1){
        if(u->scope_drag){scope_point(u,x,y);u->dirty=true;}
        else if(abs(y-u->drag_y)>=5)scroll(u,p,x,y,u->drag_y-y);
        if(abs(y-u->drag_y)>=5||u->scope_drag){u->drag_y=y;u->drag_x=-1;}
    }else if(phase==2&&u->press){
        if(!u->scope_drag&&p==u->drag_panel&&u->drag_x>=0&&abs(x-u->drag_x)<6&&abs(y-u->drag_y)<6)tap(u,p,x,y);
        u->press=false;
    }
}
static int by_id(struct ui* u,Uint32 id){
    for(int i=0;i<2;++i)if(id==SDL_GetWindowID(u->win[i]))return i;
    return -1;
}
int main(int argc,char** argv){
    if(geteuid()==0){fputs("Run the browser as an unprivileged user.\n",stderr);return 1;}
    const bool smoke=argc==3&&!strcmp(argv[1],"--smoke");
    if(smoke&&!http(argv[2]))return 2;
    struct ui u={0};u.layout=ds_layout_new();say(&u,"Starting WebKit...");
    int smoke_result=1;
    if(SDL_Init(SDL_INIT_VIDEO|SDL_INIT_GAMECONTROLLER)!=0||TTF_Init()!=0){fprintf(stderr,"SDL: %s\n",SDL_GetError());return 1;}
    const char* font=g_getenv("RGDS_BROWSER_FONT");
    u.font=TTF_OpenFont(font?font:"/usr/share/fonts/dejavu/DejaVuSans.ttf",14);
    if(!u.font){fprintf(stderr,"Font: %s\n",TTF_GetError());goto setup_error;}
    bool handheld=SDL_GetNumVideoDisplays()==2&&!strcmp(SDL_GetCurrentVideoDriver(),"KMSDRM");
    if(handheld&&g_getenv("RGDS_BROWSER_DISABLE_KMS"))goto setup_error;
    int top=0;
    const char* out=g_getenv("RGDS_BROWSER_TOP");
    if(handheld&&out&&!strcmp(out,"1"))top=1;
    if(!handheld&&!g_getenv("RGDS_BROWSER_HOST")){fputs("Two KMSDRM outputs required.\n",stderr);goto setup_error;}
    for(int p=0;p<2;++p){
        int index=p?(1-top):top;
        int x=handheld?(int)SDL_WINDOWPOS_CENTERED_DISPLAY(index):40+p*650;
        int y=handheld?(int)SDL_WINDOWPOS_CENTERED_DISPLAY(index):40;
        u.win[p]=SDL_CreateWindow(p?"DS Web - Touch":"DS Web - Top",x,y,640,480,handheld?SDL_WINDOW_FULLSCREEN:0);
        if(!u.win[p])goto setup_error;
        u.renderer[p]=SDL_CreateRenderer(u.win[p],-1,SDL_RENDERER_ACCELERATED);
        if(!u.renderer[p])u.renderer[p]=SDL_CreateRenderer(u.win[p],-1,SDL_RENDERER_SOFTWARE);
        if(!u.renderer[p])goto setup_error;
        SDL_RenderSetLogicalSize(u.renderer[p],640,480);
    }
    WPEDisplay* display=ds_display_new(pixels,&u);
    GError* error=NULL;
    if(!wpe_display_connect(display,&error)){
        fprintf(stderr,"WPE: %s\n",error?error->message:"display initialization failed");
        g_clear_error(&error);g_object_unref(display);goto setup_error;
    }
    u.web=g_object_new(WEBKIT_TYPE_WEB_VIEW,"display",display,NULL);
    if(g_mkdir_with_parents(saved_root(),0700)||g_file_test(saved_root(),G_FILE_TEST_IS_SYMLINK)){
        fprintf(stderr,"Browser storage unavailable\n");g_object_unref(u.web);g_object_unref(display);goto setup_error;
    }
    marks_read(&u);
    WebKitNetworkSession* session=webkit_web_view_get_network_session(u.web);
    g_signal_connect(session,"download-started",G_CALLBACK(start_download),&u);
    u.filter=rgds_adblock_compile(smoke?g_getenv("RGDS_BROWSER_FILTER_FIXTURE"):NULL,&error);
    if(!u.filter){
        fprintf(stderr,"Ad blocking failed: %s\n",error?error->message:"filter unavailable");
        g_clear_error(&error);g_object_unref(u.web);g_object_unref(display);goto setup_error;
    }
    webkit_user_content_manager_add_filter(webkit_web_view_get_user_content_manager(u.web),u.filter);
    u.adblock=true;
    u.view=webkit_web_view_get_wpe_view(u.web);
    if(!u.view){webkit_user_content_filter_unref(u.filter);g_object_unref(u.web);g_object_unref(display);goto setup_error;}
    resize_page(&u);
    wpe_view_map(u.view);
    wpe_view_set_visible(u.view,TRUE);
    wpe_view_focus_in(u.view);
    g_signal_connect(u.web,"decide-policy",G_CALLBACK(policy),&u);
    g_signal_connect(u.web,"load-failed",G_CALLBACK(failed),&u);
    g_signal_connect(u.web,"load-changed",G_CALLBACK(load),&u);
    for(int i=0;i<SDL_NumJoysticks()&&!u.pad;++i)
        if(SDL_IsGameController(i))u.pad=SDL_GameControllerOpen(i);
    signal(SIGINT,halt);signal(SIGTERM,halt);
    if(smoke)navigate(&u,argv[2]);else if(argc>1)navigate(&u,argv[1]);else navigate(&u,"https://www.google.com/");
    bool testing=false;
    const Uint32 started=SDL_GetTicks();
    while(!stopping&&!u.quit){
        if(smoke){
            const char* t=webkit_web_view_get_title(u.web);
            const char* expected=g_getenv("RGDS_BROWSER_EXPECT_TITLE");
            if(u.changed_pixels&&u.overview_map[1]&&t&&*t&&(!expected||!strcmp(t,expected))&&!webkit_web_view_is_loading(u.web)&&(!u.notice[0]||testing)){
                if(!testing)printf("WebKit rendered a nonuniform page: %s (%dx%d)\n",t,u.fw,u.fh);
                if(g_getenv("RGDS_TEST_HOME")&&!strcmp(g_get_home_dir(),g_getenv("RGDS_TEST_HOME"))&&g_getenv("RGDS_BROWSER_HOST")&&g_getenv("RGDS_BROWSER_FILTER_FIXTURE")&&g_str_has_prefix(argv[2],"http://127.0.0.1:")){
                    if(!testing){
                        pointer(&u,1,0,600,444);pointer(&u,1,0,100,30);
                        memset(u.marks,0,sizeof u.marks);marks_read(&u);
                        if(strcmp(u.marks[0],argv[2]))break;
                        pointer(&u,1,0,575,70);pointer(&u,1,0,560,30);
                        if(*u.marks[0])break;
                        testing=true;
                        g_autofree char* url=g_strconcat(argv[2],"download",NULL);
                        g_autoptr(WebKitDownload) test=webkit_web_view_download_uri(u.web,url);
                        if(!test)break;
                    }
                    if(u.prompt)pointer(&u,1,0,400,250);
                    if(u.download||!*u.filename)goto pump;
                    if(u.download_failed)break;
                    puts("PASS: bookmarks and confirmed download");
                }
                smoke_result=0;break;
            }
            if(SDL_GetTicks()-started>85000u){
                fprintf(stderr,"WebKit smoke timeout: title=%s pixels=%d overview=%d loading=%d notice=%s\n",t?t:"(none)",u.changed_pixels,u.overview_map[1]!=NULL,webkit_web_view_is_loading(u.web),u.notice);break;
            }
        }
pump:
        for(int i=0;i<12&&g_main_context_iteration(NULL,FALSE);++i){}
        SDL_Event e;
        while(SDL_PollEvent(&e)){
            if(e.type==SDL_QUIT)u.quit=true;
            else if(e.type==SDL_KEYDOWN){
                switch(e.key.keysym.sym){
                case SDLK_ESCAPE: if(u.field!=NONE)field(&u,NONE);else u.quit=true;break;
                case SDLK_RETURN: edit(&u,0xff0d);break;
                case SDLK_BACKSPACE: edit(&u,0xff08);break;
                case SDLK_F1: field(&u,ADDRESS);break;
                case SDLK_F2: toolbar_action(&u,u.layout.mode==DS_OVERVIEW?5:4);break;
                default: break;
                }
            }else if(e.type==SDL_CONTROLLERBUTTONDOWN&&u.pad&&e.cbutton.which==SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(u.pad))){
                const int p=u.layout.mode==DS_OVERVIEW?u.layout.swap:1;
                switch(e.cbutton.button){
                case SDL_CONTROLLER_BUTTON_DPAD_UP: scroll(&u,p,320,160,-90);break;
                case SDL_CONTROLLER_BUTTON_DPAD_DOWN: scroll(&u,p,320,160,90);break;
                case SDL_CONTROLLER_BUTTON_DPAD_LEFT: ds_pan(&u.layout,-40,0);u.dirty=true;break;
                case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: ds_pan(&u.layout,40,0);u.dirty=true;break;
                case SDL_CONTROLLER_BUTTON_START: field(&u,ADDRESS);break;
                case SDL_CONTROLLER_BUTTON_BACK: toolbar_action(&u,6);break;
                case SDL_CONTROLLER_BUTTON_GUIDE: u.quit=true;break;
                default: break;
                }
            }else if(e.type==SDL_TEXTINPUT)insert(&u,e.text.text);
            else if(e.type==SDL_FINGERDOWN||e.type==SDL_FINGERMOTION||e.type==SDL_FINGERUP){
                int p=by_id(&u,e.tfinger.windowID);
                if(p<0&&SDL_GetMouseFocus()==u.win[1])p=1;
                if(p>=0)pointer(&u,p,e.type==SDL_FINGERDOWN?0:e.type==SDL_FINGERMOTION?1:2,
                                 (int)(e.tfinger.x*640),(int)(e.tfinger.y*480));
            }else if((e.type==SDL_MOUSEBUTTONDOWN||e.type==SDL_MOUSEBUTTONUP)&&e.button.which!=SDL_TOUCH_MOUSEID){
                int p=by_id(&u,e.button.windowID);
                if(p>=0&&e.button.button==SDL_BUTTON_LEFT)pointer(&u,p,e.type==SDL_MOUSEBUTTONDOWN?0:2,e.button.x,e.button.y);
            }else if(e.type==SDL_MOUSEMOTION&&e.motion.which!=SDL_TOUCH_MOUSEID){
                int p=by_id(&u,e.motion.windowID);
                if(p>=0)pointer(&u,p,1,e.motion.x,e.motion.y);
            }else if(e.type==SDL_MOUSEWHEEL){
                int p=by_id(&u,e.wheel.windowID),x,y;
                SDL_GetMouseState(&x,&y);
                if(p>=0)scroll(&u,p,x,y,-e.wheel.y*44);
            }
        }
        if(u.dirty)draw(&u);
        SDL_Delay(8);
    }
    g_signal_handlers_disconnect_by_data(session,&u);
    if(u.download){
        g_signal_handlers_disconnect_by_data(u.download,&u);
        webkit_download_cancel(u.download);
        g_clear_object(&u.download);
    }
    clear_map(&u);
    g_object_unref(u.web);webkit_user_content_filter_unref(u.filter);g_object_unref(display);
    if(u.pad)SDL_GameControllerClose(u.pad);
    for(int p=0;p<2;++p){SDL_DestroyRenderer(u.renderer[p]);SDL_DestroyWindow(u.win[p]);}
    TTF_CloseFont(u.font);TTF_Quit();SDL_Quit();return smoke?smoke_result:0;
setup_error:
    fprintf(stderr,"Browser startup failed: %s\n",SDL_GetError());
    for(int p=0;p<2;++p){if(u.renderer[p])SDL_DestroyRenderer(u.renderer[p]);if(u.win[p])SDL_DestroyWindow(u.win[p]);}
    if(u.font)TTF_CloseFont(u.font);
    TTF_Quit();SDL_Quit();return 1;
}
