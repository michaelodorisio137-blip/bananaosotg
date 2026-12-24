#!/usr/bin/env python3
"""Suppress RetroArch notification presentation, not its menu/game/control service.
Pinned source anchors intentionally fail on another upstream revision.
The render-only suppression is independent of saved/per-game settings.
"""
from pathlib import Path
import sys

root = Path(sys.argv[1])

def replace_once(s, old, new):
    if s.count(old) != 1:
        raise SystemExit(f"unexpected RetroArch anchor ({s.count(old)}): {old!r}")
    return s.replace(old, new, 1)

video = root / 'gfx/video_driver.c'
s = video.read_text()
# Preserve existing message queue lifecycle. Never show its arbitrary contents.
# Pass only explicitly enabled status metrics through the original font path.
s = replace_once(s, '''
   if (render_frame
         && video_st->current_video
         && video_st->current_video->frame)
''', '''
   /* MikeOS quiet OSD: only explicit status metrics may use the OSD font.
    * Queues keep their original lifetimes for accessibility/task bookkeeping,
    * but queued libretro, task, save-state and other notices are never shown.
    * The graphics-widget status path remains separate and unchanged. */
   video_driver_msg[0] = '\\0';
#if defined(HAVE_GFX_WIDGETS)
   if (!widgets_active)
#endif
   {
      if (video_info.font_enable)
         strlcpy(video_driver_msg, status_text, sizeof(video_driver_msg));
   }

   if (render_frame
         && video_st->current_video
         && video_st->current_video->frame)
''')
s = replace_once(s, '''
      else
#endif
      {
         /* TODO/FIXME - get rid of strlen here */
         runloop_msg_queue_push(status_text, strlen(status_text), 2, 1, true, NULL,
               MESSAGE_QUEUE_ICON_DEFAULT, MESSAGE_QUEUE_CATEGORY_INFO);
      }
''', '''
#endif
      /* Non-widget output already displays explicit status_text directly,
       * without racing unrelated notices through the queue. */
''')
video.write_text(s)

widgets = root / 'gfx/gfx_widgets.c'
s = widgets.read_text()
start = '   /* Indicators */\n   if (widgets_is_paused)'
end = '   /* Ensure all text is flushed */'
if s.count(start) != 1 or s.count(end) != 1:
    raise SystemExit('unexpected graphics widget rendering anchors')
a, b = s.index(start), s.index(end)
if not a < b:
    raise SystemExit('unexpected graphics widget range')
s = s[:a] + '''   /* MikeOS quiet OSD: no paused/fast-forward/rewind/slow-motion
    * indicators, notification widget callbacks, screenshot flashes, volume,
    * achievements, core messages, load animations or queued toasts.
    * Retain the explicitly enabled FPS/framecount/memory/core-status above.
    * Netplay chat and ping are actual communication/metrics, not toasts.
    * Do not touch queue or widget iteration lifetimes. */
#ifdef HAVE_NETWORKING
   if (gfx_widget_netplay_chat.frame)
      gfx_widget_netplay_chat.frame(data, p_dispwidget);
   if (gfx_widget_netplay_ping.frame)
      gfx_widget_netplay_ping.frame(data, p_dispwidget);
#endif

''' + s[b:]
# Remove locals used only by the suppressed indicator/task drawing blocks.
frame_start = s.index('void gfx_widgets_frame(void *data)')
frame_end = s.index('static void gfx_widgets_free(', frame_start)
frame = s[frame_start:frame_end]
for line in (
    '   size_t i;\n',
    '   bool widgets_is_paused           = (video_info->video_st_flags & VIDEO_FLAG_WIDGETS_PAUSED) ? true : false;\n',
    '   bool widgets_is_fastforwarding   = (video_info->video_st_flags & VIDEO_FLAG_WIDGETS_FAST_FORWARD) ? true : false;\n',
    '   bool widgets_is_rewinding        = (video_info->video_st_flags & VIDEO_FLAG_WIDGETS_REWINDING) ? true : false;\n',
    '   bool runloop_is_slowmotion       = video_info->runloop_is_slowmotion;\n',
):
    frame = replace_once(frame, line, '')
s = s[:frame_start] + frame + s[frame_end:]
widgets.write_text(s)

# RetroAchievements may separately play a notification jingle. The achievement
# callback, earned-state bookkeeping, screenshot capture and account behavior
# are left unchanged: only this optional UI confirmation sound is suppressed.
cheevos = root / 'cheevos/cheevos.c'
s = cheevos.read_text()
s = replace_once(s, '''#ifdef HAVE_AUDIOMIXER
   /* Play the unlock sound */
   if (settings->bools.cheevos_unlock_sound_enable)
      audio_driver_mixer_play_menu_sound(
         AUDIO_MIXER_SYSTEM_SLOT_ACHIEVEMENT_UNLOCK);
#endif
''', '''   /* MikeOS quiet OSD: suppress the achievement notification jingle. */
''')
cheevos.write_text(s)
print('Applied MikeOS quiet OSD to exact RetroArch source anchors')
