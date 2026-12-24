#!/usr/bin/env python3
"""Source-extracted regression: actual OSD selection and callbacks, not a reimplementation."""
from pathlib import Path
import sys, subprocess, tempfile
root = Path(sys.argv[1])
v = (root/'gfx/video_driver.c').read_text()
w = (root/'gfx/gfx_widgets.c').read_text()
c = (root/'cheevos/cheevos.c').read_text()
a=v.index('   /* MikeOS quiet OSD:')
b=v.index('   if (render_frame\n         && video_st->current_video',a)
selection=v[a:b]
a=v.index('#if HAVE_MENU',v.index('video_st->current_video->frame(',b))
b=v.index(',\n               &video_info',a)
hidden=v[a:b]
a=w.index('   /* MikeOS quiet OSD:')
b=w.index('   /* Ensure all text is flushed */',a)
widgets=w[a:b]
frame=w[w.index('void gfx_widgets_frame(void *data)'):w.index('static void gfx_widgets_free(')]
assert 'gfx_widgets_draw_regular_msg' not in frame
assert 'gfx_widgets_draw_task_msg' not in frame
assert 'gfx_widgets_draw_indicator' not in frame
assert 'widget->frame' not in frame
for preserved in ('gfx_widgets_status_text','gfx_widgets_draw_text','fps_show','framecount_show','memory_show','core_status_msg_show','gfx_widgets_flush_text','font_driver_bind_block'):
    assert preserved in frame,preserved
assert 'runloop_msg_queue_push(status_text' not in v
assert 'strlcpy(video_driver_msg, msg,' in v # lifecycle retained
assert 'msg_queue_extract(' in v and 'msg_queue_pull(' in v
assert 'AUDIO_MIXER_SYSTEM_SLOT_ACHIEVEMENT_UNLOCK' not in c # only notification sound gone
# Existing explicit networking communication and performance readouts.
assert 'gfx_widget_netplay_chat.frame' in widgets
assert 'gfx_widget_netplay_ping.frame' in widgets
src = '''#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#define MENU_ST_FLAG_SCREENSAVER_ACTIVE 1
static void strlcpy(char*d,const char*s,size_t n){if(n)snprintf(d,n,"%s",s);}
static const char *render(bool widgets_active,bool font,bool hidden,bool saver,const char *metric) {
  char status_text[128];static char video_driver_msg[256];
  struct {bool font_enable,notifications_hidden;unsigned menu_st_flags;} video_info={font,hidden,saver?1:0};
  strlcpy(video_driver_msg,"a generic RetroArch notification",sizeof(video_driver_msg));
  strlcpy(status_text,metric,sizeof(status_text));
''' + selection + '''
  return
''' + hidden + ''';
}
static int chat,ping;
static void do_chat(void*d,void*u){chat++;}
static void do_ping(void*d,void*u){ping++;}
static const struct {void (*frame)(void*,void*);} gfx_widget_netplay_chat={do_chat},gfx_widget_netplay_ping={do_ping};
static void render_widgets(void) {void *data=NULL,*p_dispwidget=NULL;
''' + widgets + '''
}
int main(void){
  assert(!strcmp(render(false,true,false,false,""),""));
  assert(!strcmp(render(false,true,false,false,"FPS: 59.94"),"FPS: 59.94"));
  assert(!strcmp(render(false,true,false,false,"FPS: 60 || MEM: 4 MB"),"FPS: 60 || MEM: 4 MB"));
  assert(!strcmp(render(false,false,false,false,"FPS: 59.94"),""));
  assert(!strcmp(render(false,true,true,false,"FPS: 59.94"),""));
#if HAVE_MENU
  assert(!strcmp(render(false,true,false,true,"FPS: 59.94"),""));
#endif
#if defined(HAVE_GFX_WIDGETS)
  assert(!strcmp(render(true,true,false,false,"FPS: 59.94"),""));
#endif
  render_widgets();
#if defined(HAVE_NETWORKING)
  assert(chat==1 && ping==1);
#else
  assert(chat==0 && ping==0);
#endif
  puts("PASS only explicit metrics rendered; generic OSD dropped; widget communication preserved");
}
'''
with tempfile.TemporaryDirectory() as d:
 p=Path(d)/'quiet.c'; p.write_text(src)
 for flags in ([],['-DHAVE_GFX_WIDGETS'],['-DHAVE_GFX_WIDGETS','-DHAVE_MENU=1','-DHAVE_NETWORKING'],['-DHAVE_MENU=1']):
  subprocess.run(['cc','-std=c99','-O2',*flags,str(p),'-o',str(p.with_suffix(''))],check=True)
  subprocess.run([str(p.with_suffix(''))],check=True)
print('PASS all four build feature combinations and source guards')
