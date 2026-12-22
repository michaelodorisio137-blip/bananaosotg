#!/usr/bin/env python3
"""Apply exactly the private KMSDRM event synchronization delta after both pinned Banana patches."""
import sys
from pathlib import Path
root=Path(sys.argv[1])/'src/video/kmsdrm'
def rep(s,a,b):
    if s.count(a)!=1: raise ValueError(f"exact anchor count {s.count(a)} for {a}")
    return s.replace(a,b,1)
p=root/'SDL_kmsdrmvideo.h';s=p.read_text()
s=rep(s,'#include <EGL/egl.h>','#include <EGL/egl.h>\n#include "SDL_kmsdrmflip.h"')
s=rep(s,'    struct gbm_device *gbm_dev;', '    struct gbm_device *gbm_dev;\n    KMSDRM_FlipQueue flips;')
s=rep(s,'    SDL_bool waiting_for_flip;', '    KMSDRM_FlipToken *flip;')
p.write_text(s)
p=root/'SDL_kmsdrmvideo.c';s=p.read_text()
s=rep(s,'        SDL_free(device->driverdata);','        SDL_VideoData *viddata=(SDL_VideoData *)device->driverdata;\n        if (viddata->drm_fd >= 0) { close(viddata->drm_fd); viddata->drm_fd=-1; }\n        KMSDRM_FlipDispose(&viddata->flips);\n        SDL_free(device->driverdata);')
s=rep(s,'    viddata->drm_fd = -1;\n\n    device->driverdata = viddata;', '    viddata->drm_fd = -1;\n    viddata->flips.mutex = SDL_CreateMutex();\n    if (!viddata->flips.mutex) goto cleanup;\n\n    device->driverdata = viddata;')
s=rep(s,'    if (viddata) {\n        SDL_free(viddata);','    if (viddata) {\n        KMSDRM_FlipDispose(&viddata->flips);\n        SDL_free(viddata);')
a=s.index('static void KMSDRM_FlipHandler(')
b=s.index('\n}',s.index('SDL_bool KMSDRM_WaitPageflip',a))+2
s=s[:a]+'''static void KMSDRM_FlipHandler(int fd, unsigned int frame, unsigned int sec, unsigned int usec, void *data)
{
    KMSDRM_FlipComplete((KMSDRM_FlipToken *)data);
}

static int KMSDRM_DispatchPageflip(int fd,void *opaque)
{
    return KMSDRM_drmHandleEvent(fd,(drmEventContext *)opaque);
}

SDL_bool KMSDRM_WaitPageflip(_THIS, SDL_WindowData *windata)
{
    SDL_VideoData *viddata = ((SDL_VideoData *)_this->driverdata);
    drmEventContext ev = { 0 };
    ev.version = DRM_EVENT_CONTEXT_VERSION;
    ev.page_flip_handler = KMSDRM_FlipHandler;
    /* MIKEOS_KMSDRM_EVENT_DISPATCH_V1: bounded shared-fd polling, one reader,
       stable event cookie, pending flag set before the queue ioctl. */
    if (!KMSDRM_FlipWait(&viddata->flips,windata->flip,viddata->drm_fd,KMSDRM_DispatchPageflip,&ev,250)) {
        SDL_LogError(SDL_LOG_CATEGORY_VIDEO,"MIKEOS_KMSDRM_EVENT_DISPATCH_V1: pageflip timeout or error");
        return SDL_FALSE;
    }
    return SDL_TRUE;
}'''+s[b:]
s=rep(s,'    /*KMSDRM_WaitPageflip(_this, windata);*/','    (void)KMSDRM_WaitPageflip(_this, windata);\n    KMSDRM_FlipRetire(&viddata->flips,&windata->flip);')
old='    SDL_free(window->driverdata);\n    window->driverdata = NULL;'
s=rep(s,old,'    KMSDRM_FlipRetire(&viddata->flips,&windata->flip);\n'+old)
p.write_text(s)
p=root/'SDL_kmsdrmopengles.c';s=p.read_text()
a=s.index('        ret = KMSDRM_drmModePageFlip(')
b=s.index('\n        /* Wait immediately',a)
s=s[:a]+'''        if (!windata->flip) {
            windata->flip = KMSDRM_FlipNew(&viddata->flips);
            if (!windata->flip) {
                SDL_OutOfMemory();
                return 0;
            }
        }
        /* The other window thread may consume the event before ioctl returns. */
        SDL_AtomicSet(&windata->flip->pending,1);
        ret = KMSDRM_drmModePageFlip(viddata->drm_fd, dispdata->crtc->crtc_id,
                                     fb_info->fb_id, flip_flags, windata->flip);
        if (ret != 0) {
            KMSDRM_FlipComplete(windata->flip);
            SDL_LogError(SDL_LOG_CATEGORY_VIDEO, "Could not queue pageflip: %d", ret);
        }
'''+s[b:]
assert 'waiting_for_flip' not in s
p.write_text(s)
(root/'SDL_kmsdrmflip.h').write_bytes((Path(__file__).parent/'SDL_kmsdrmflip.h').read_bytes())
