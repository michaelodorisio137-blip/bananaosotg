#!/usr/bin/env python3
"""Apply opt-in experimental native reflection to pinned banana-ui source.
Apply after existing menu overlays; do not apply to a release image.
Link native-session.c, kms-output.c and egl-import.c with EGL, GLESv2 and GBM.
"""
from pathlib import Path
import shutil, sys
root = Path(sys.argv[1])
here = Path(__file__).resolve().parent

def edit(path, replacements):
    source = (root/path).read_text()
    for old,new in replacements:
        if source.count(old) != 1:
            raise RuntimeError(f"{path}: expected exactly one {old!r}")
        source = source.replace(old,new,1)
    (root/path).write_text(source)

for name in ('launch-link.h','frame-transport.h','ui-lifecycle.h',
             'native-session.c','kms-output.c','egl-import.c'):
    shutil.copyfile(here/name,root/name)

header = """#pragma once
#include <stdint.h>
#include "ui-lifecycle.h"
extern "C" {
struct rf_session;
// Consumes its socket regardless of return value. cookie belongs to Display.
rf_session* rf_session_make(int drm,int socket,uint32_t crtc,uint32_t w,uint32_t h,
                            uint64_t ms,const char* fragment,int* cookie);
int rf_session_frame(rf_session*,uint64_t ms,bool cpu_busy,bool dirty,const uint32_t* pixels);
bool rf_session_input(rf_session*,int ev,uint64_t ms,int x,int y);
void rf_session_free(rf_session*);
}
"""
(root/'reflection-owner.h').write_text(header)
source = (root/'native-session.c').read_text()
source = source.replace('int socket, flip_cookie;', 'int socket, *flip_cookie;\n    uint32_t* hud_staging; bool hud_dirty; uint64_t last_source;')
source = source.replace('!s->flip_cookie','!*s->flip_cookie').replace('&s->flip_cookie','s->flip_cookie')
source = source.replace('s->flip_cookie=1','*s->flip_cookie=1').replace('if(s->flip_cookie)','if(*s->flip_cookie)')
source = source.replace('int rf_session_tick(struct rf_session* s,uint64_t ms,bool hud_visible,const void* hud_pixels)', 'int rf_session_tick(struct rf_session* s,uint64_t ms,bool cpu_busy,bool hud_visible,const void* hud_pixels)')
source = source.replace('if(s->loan.serial&&!s->ack){','if(s->loan.serial&&!s->ack){\n        if(cpu_busy)return s->drawn?1:0;')
source = source.replace('if(s->flip_cookie)return','if(*s->flip_cookie)return')
source = source.replace('s->loan=pkt;','s->loan=pkt; s->last_source=ms;')
source = source.replace('if(hud_pixels)glTexImage2D','if(hud_pixels){s->hud_dirty=false;glTexImage2D').replace('GL_UNSIGNED_BYTE,hud_pixels);','GL_UNSIGNED_BYTE,hud_pixels);}')
source += """
struct rf_session* rf_session_make(int drm,int socket,uint32_t crtc,uint32_t w,uint32_t h,
                                    uint64_t ms,const char* fragment,int* cookie){
    struct rf_session* s=calloc(1,sizeof *s);
    if(!s){close(socket);return NULL;}
    if(!rf_session_open(s,drm,socket,crtc,w,h,ms,fragment)){close(socket);free(s);return NULL;}
    s->flip_cookie=cookie;
    s->hud_staging=calloc((size_t)s->w*s->h,sizeof *s->hud_staging);
    if(!s->hud_staging){rf_session_drop(s);free(s);return NULL;}
    return s;
}
int rf_session_frame(struct rf_session* s,uint64_t ms,bool busy,bool dirty,const uint32_t* pixels){
    rf_ui_idle(&s->ui,ms,true);
    if(s->last_source && ms>s->last_source+1000)return -1;
    bool visible=s->ui.view==RF_CONTROLS;
    if(dirty && pixels){
        for(size_t i=0,n=(size_t)s->w*s->h;i<n;++i){
            uint32_t v=pixels[i];
            // XRGB CPU menu only. Preserve controls; no gameplay readback.
            s->hud_staging[((s->h-1)-(i/s->w))*s->w+i%s->w]=0xb0000000u|((v&255u)<<16)|(v&0xff00u)|((v>>16)&255u);
        }
        s->hud_dirty=true;
    }
    return rf_session_tick(s,ms,busy,visible,visible && s->hud_dirty?s->hud_staging:NULL);
}
bool rf_session_input(struct rf_session* s,int ev,uint64_t ms,int x,int y){
    return rf_session_touch(s,(enum rf_event)ev,ms,x,y);
}
void rf_session_free(struct rf_session* s){
    if(s){rf_session_drop(s);free(s->hud_staging);free(s);}
}
"""
(root/'native-session.c').write_text('#include <stdlib.h>\n'+source)
shader=(here/'water.frag').read_text()
(root/'water-source.h').write_text('static const char mirrorWater[]=R"MIKEOS_WATER('+shader+')MIKEOS_WATER";\n')
edit('kms.h', [('int pollFd() const { return fd; }', '''int pollFd() const { return fd; }
        int mirrorCookie = 0;
        uint32_t mirrorCrtc(int s) const {
            return s>=0&&s<2&&s!=leased&&leased>=0 ? p[s].crtc : 0;
        }
        void mirrorRestore(int s);''')])
edit('kms.cpp',[('void Display::restore()', '''void Display::mirrorRestore(int s)
    {
        if (fd < 0 || !mirrorCrtc(s)) return;
        Panel& pn = p[s];
        drmModeSetCrtc(fd, pn.crtc, pn.buf[pn.front].fb, 0, 0, &pn.conn, 1, (drmModeModeInfo*)pn.mode);
    }
    void Display::restore()''')])
main = (root/'main.cpp').read_text()
legacy='const bool azIdle=azReflectionEnabled' in main
if legacy:
    # Legacy battery logic stays intact; the legacy renderer is suspended only
    # while the explicitly selected native consumer is connected.
    present_anchor='                const bool azIdle=azReflectionEnabled && t-azLastMenu>=5000;'
    render_prefix='                const bool azIdle=!mirror && azReflectionEnabled && t-azLastMenu>=5000;'
    poll_anchor='poll(fds, nf, compLink.waiting() ? 10 : ((azAlpha>0 && azAlpha<1) || (azAlpha>0 && nowMs()-azRippleAt<850) ? 50 : 100))'
    edit('main.cpp',[('if (want && !disp.flipPending())\n                {','if (want && !disp.flipPending() && !mirrorActive && !disp.mirrorCookie)\n                {')])
else:
    present_anchor='if (want && !disp.flipPending())\n\t\t\t\t{\n\t\t\t\t\tsettingsView.gameRender();'
    render_prefix=present_anchor.replace('!disp.flipPending()','!disp.flipPending() && !mirrorActive && !disp.mirrorCookie')
    poll_anchor='poll(fds, nf, compLink.waiting() ? 10 : 100)'
edit('main.cpp',[
('#include "kms.h"', '#include "kms.h"\n#include "launch-link.h"\n#include "reflection-owner.h"\n#include "water-source.h"'),
('int outFd, const std::string& title, const std::string& sysName)', 'int outFd, const std::string& title, const std::string& sysName, int mirrorFd)'),
('bool linkSeen = false, pipeWarned = false;', '''bool linkSeen = false, pipeWarned = false;
        rf_session* mirror = mirrorFd>=0 ? rf_session_make(disp.pollFd(),mirrorFd,disp.mirrorCrtc(panelScreen),
            disp.width(),disp.height(),nowMs(),mirrorWater,&disp.mirrorCookie) : nullptr;
        bool mirrorActive = false;
        double lastMirrorStart = nowMs();
        auto stopMirror = [&] {
            if (!mirror) return;
            if (mirrorActive || disp.mirrorCookie) disp.mirrorRestore(panelScreen);
            rf_session_free(mirror);
            mirror=nullptr; mirrorActive=false; be.invalidate(); want=true;
        };'''),
(present_anchor, "if (mirror)\n                {\n                    const bool changed = want;\n                    if (changed) settingsView.gameRender();\n                    int state = rf_session_frame(mirror,t,disp.flipPending(),changed,be.pixels(panelScreen));\n                    if (state<0 || (state==0 && t-lastMirrorStart>1000)) stopMirror();\n                    else mirrorActive = state>0;\n                    if (mirrorActive) want=false;\n                }\n" + render_prefix),
(poll_anchor,'poll(fds, nf, mirror ? 2 : ('+poll_anchor.removeprefix('poll(fds, nf, ') + ')'),
('if (ev.screen != panelScreen) return;\t// touch only on the panel', '''if (ev.screen != panelScreen) return; // touch only on the panel
                        if (mirrorActive && (ev.type==InputEvent::TOUCH_DOWN||ev.type==InputEvent::TOUCH_MOVE||ev.type==InputEvent::TOUCH_UP))
                        {
                            const int e=ev.type==InputEvent::TOUCH_DOWN ? RF_DOWN : ev.type==InputEvent::TOUCH_MOVE ? RF_MOVE : RF_UP;
                            if (rf_session_input(mirror,e,nowMs(),ev.x,ev.y)) { bottomIdle.activity(nowMs()); want=true; return; }
                        }'''),
('if (pidFd >= 0) ::close(pidFd);\n\t\tif (gbaHost)', 'stopMirror();\n\t\tif (pidFd >= 0) ::close(pidFd);\n\t\tif (gbaHost)'),
('pid_t pid = fork();\n\t\t// The parent lets go', '''MirrorLink mirrorLink;
        if (!disp.mirrorCookie && MirrorLink::approved(panel,sd.id,sd.run.substr(0,sd.run.find(' ')))) mirrorLink.open();
        pid_t pid = fork();
        if (pid!=0) mirrorLink.parent();
        // The parent lets go'''),
('setsid();\n\t\t\tsignal(SIGPIPE, SIG_DFL);','mirrorLink.execChild();\n\t\t\tsetsid();\n\t\t\tsignal(SIGPIPE, SIG_DFL);'),
('gamePanel(pid, status, gameScreen, cmdFd, outFd, lib.gameAt(game).title, sd.name);',
 'gamePanel(pid, status, gameScreen, cmdFd, outFd, lib.gameAt(game).title, sd.name, mirrorLink.takeOwner());')
])
