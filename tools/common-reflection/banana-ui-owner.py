#!/usr/bin/env python3
"""Apply default-gated native reflection candidate to pinned banana-ui source.
Apply after existing menu overlays; verify on target hardware before release.
Link native-session.c, kms-output.c and egl-import.c with EGL, GLESv2 and GBM.
"""
from pathlib import Path
import re, shutil, sys
root = Path(sys.argv[1])
here = Path(__file__).resolve().parent

def edit(path, replacements):
    source = (root/path).read_text()
    for old,new in replacements:
        if source.count(old) != 1:
            raise RuntimeError(f"{path}: expected exactly one {old!r}")
        source = source.replace(old,new,1)
    (root/path).write_text(source)

for name in ('launch-link.h','frame-transport.h','ui-lifecycle.h','mirror-hud.h',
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
source = source.replace('int socket, flip_cookie;', 'int socket, *flip_cookie;\n    uint32_t* hud_staging; uint32_t* hud_rainbow; bool hud_dirty; uint64_t last_source;')
source = source.replace('!s->flip_cookie','!*s->flip_cookie').replace('&s->flip_cookie','s->flip_cookie')
source = source.replace('s->flip_cookie=1','*s->flip_cookie=1').replace('if(s->flip_cookie)','if(*s->flip_cookie)')
source = source.replace('int rf_session_tick(struct rf_session* s,uint64_t ms,bool hud_visible,const void* hud_pixels)', 'int rf_session_tick(struct rf_session* s,uint64_t ms,bool cpu_busy,bool hud_visible,const void* hud_pixels)')
source = source.replace('if(s->loan.serial&&!s->ack){','if(s->loan.serial&&!s->ack){\n        if(cpu_busy)return s->drawn?1:0;')
source = source.replace('if(s->flip_cookie)return','if(*s->flip_cookie)return')
source = source.replace('s->loan=pkt;','s->loan=pkt; s->last_source=ms;')
source = source.replace('if(hud_pixels)glTexImage2D','if(hud_pixels){s->hud_dirty=false;glTexImage2D').replace('GL_UNSIGNED_BYTE,hud_pixels);','GL_UNSIGNED_BYTE,hud_pixels);}')
source += """
static uint32_t rf_hud_rgba(uint32_t xrgb,uint32_t rainbow){
    uint32_t v=xrgb&0xffffffu;
    if(v==0xff00ff)return 0;
    if(v==0xfffffe)return rainbow;
    uint32_t a=v==0x163f73||v==0x2468ac?168:v==0x05060d?160:v==0x0b1020?224:200;
    return (a<<24)|((v&255u)<<16)|(v&0xff00u)|((v>>16)&255u);
}
struct rf_session* rf_session_make(int drm,int socket,uint32_t crtc,uint32_t w,uint32_t h,
                                    uint64_t ms,const char* fragment,int* cookie){
    struct rf_session* s=calloc(1,sizeof *s);
    if(!s){close(socket);return NULL;}
    if(!rf_session_open(s,drm,socket,crtc,w,h,ms,fragment)){close(socket);free(s);return NULL;}
    s->flip_cookie=cookie;
    s->hud_staging=calloc((size_t)s->w*s->h,sizeof *s->hud_staging);
    s->hud_rainbow=calloc(s->w,sizeof *s->hud_rainbow);
    if(!s->hud_staging||!s->hud_rainbow){rf_session_drop(s);free(s->hud_staging);free(s->hud_rainbow);free(s);return NULL;}
    // Match the existing static rainbow. Calculate just once per screen
    // column, never on the game thread or in the per-frame fragment shader.
    for(uint32_t x=0;x<s->w;++x){
        float phase=(x+.5f)*.014f;
        uint32_t r=(uint32_t)lroundf(255.f*(.70f+.30f*cosf(phase)));
        uint32_t g=(uint32_t)lroundf(255.f*(.70f+.30f*cosf(phase+2.0944f)));
        uint32_t b=(uint32_t)lroundf(255.f*(.70f+.30f*cosf(phase+4.1888f)));
        s->hud_rainbow[x]=0xff000000u|(b<<16)|(g<<8)|r;
    }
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
            s->hud_staging[((s->h-1)-(i/s->w))*s->w+i%s->w]=rf_hud_rgba(v,s->hud_rainbow[i%s->w]);
        }
        s->hud_dirty=true;
    }
    return rf_session_tick(s,ms,busy,visible,visible && s->hud_dirty?s->hud_staging:NULL);
}
bool rf_session_input(struct rf_session* s,int ev,uint64_t ms,int x,int y){
    return rf_session_touch(s,(enum rf_event)ev,ms,x,y);
}
void rf_session_free(struct rf_session* s){
    if(s){rf_session_drop(s);free(s->hud_staging);free(s->hud_rainbow);free(s);}
}
"""
(root/'native-session.c').write_text('#include <stdlib.h>\n#include <math.h>\n'+source)
shader=(here/'water.frag').read_text()
(root/'water-source.h').write_text('static const char mirrorWater[]=R"MIKEOS_WATER('+shader+')MIKEOS_WATER";\n')
edit('kms.h', [('int pollFd() const { return fd; }', '''int pollFd() const { return fd; }
        int mirrorCookie = 0;
        uint32_t mirrorCrtc(int s) const {
            return s>=0&&s<2&&s!=leased&&leased>=0 ? p[s].crtc : 0;
        }
        bool mirrorRestore(int s);''')])
edit('kms.cpp',[('void Display::restore()', '''bool Display::mirrorRestore(int s)
    {
        if (fd < 0 || !mirrorCrtc(s)) return false;
        Panel& pn = p[s];
        return drmModeSetCrtc(fd, pn.crtc, pn.buf[pn.front].fb, 0, 0, &pn.conn, 1, (drmModeModeInfo*)pn.mode)==0;
    }
    void Display::restore()''')])
main = (root/'main.cpp').read_text()
decl = re.findall(r'auto gamePanel = \[&\]\([^\n]*\)',main)
call = re.findall(r'(?m)^\s*gamePanel\(pid, [^\n]*\);',main)
if len(decl)!=1 or len(call)!=1:
    raise RuntimeError(f"Unrecognized game launch/menu signature: {decl!r}, {call!r}")
decl,call=decl[0],call[0]
legacy='const bool azIdle=azReflectionEnabled' in main
if legacy:
    # Static controls replace the old jarring CPU fallback. Preserve battery and
    # idle dim behavior when the GPU path is unavailable or disabled.
    disabled=re.sub(r'const bool azReflectionEnabled=panelScreen==1[^;]+;', 'const bool azReflectionEnabled=false;',main,count=1)
    if disabled==main: raise RuntimeError("old CPU reflection gate not found")
    (root/'main.cpp').write_text(disabled)
    # The fully layered firmware has additional idle-dim policy. Preserve
    # that policy if the exact old simple guard is not present.
    idle_anchor='if (!azReflectionEnabled) bottomIdle.tick(t);'
    if disabled.count(idle_anchor)==1:
        edit('main.cpp',[(idle_anchor,'if (!mirror) bottomIdle.tick(t);')])
    present_anchor='                const bool azIdle=azReflectionEnabled && t-azLastMenu>=5000;'
    render_prefix='                const bool azIdle=false;'
    poll_anchor='poll(fds, nf, compLink.waiting() ? 10 : ((azAlpha>0 && azAlpha<1) || (azAlpha>0 && nowMs()-azRippleAt<850) ? 50 : 100))'
    edit('main.cpp',[('if (want && !disp.flipPending())\n                {','if (want && !disp.flipPending() && !mirrorActive && (!mirror || !disp.mirrorCookie))\n                {')])
else:
    present_anchor='if (want && !disp.flipPending())\n\t\t\t\t{\n\t\t\t\t\tsettingsView.gameRender();'
    render_prefix=present_anchor.replace('!disp.flipPending()','!disp.flipPending() && !mirrorActive && (!mirror || !disp.mirrorCookie)')
    poll_anchor='poll(fds, nf, compLink.waiting() ? 10 : 100)'
edit('main.cpp',[
('#include "kms.h"', '#include "kms.h"\n#include "launch-link.h"\n#include "reflection-owner.h"\n#include "water-source.h"'),
(decl, decl[:-1]+', int mirrorFd)'),
('bool linkSeen = false, pipeWarned = false;', '''bool linkSeen = false, pipeWarned = false;
        rf_session* mirror = mirrorFd>=0 ? rf_session_make(disp.pollFd(),mirrorFd,disp.mirrorCrtc(panelScreen),
            disp.width(),disp.height(),nowMs(),mirrorWater,&disp.mirrorCookie) : nullptr;
        bool mirrorActive = false, mirrorStopping = false;
        if(mirrorFd>=0) logf("GPU mirror: %s",mirror?"lease consumer ready":"unavailable, static controls");
        double lastMirrorStart = nowMs(), mirrorStopAt = 0;
        auto stopMirror = [&] {
            if (!mirror) return;
            if(!mirrorStopping)mirrorStopAt=nowMs();
            mirrorStopping=true;
            // Allow outstanding page flips to drain while the top game keeps
            // running. On a failed display, bound the wait and use the menu's
            // existing bottom-only modeset restore. A stale cookie can still
            // block subsequent GPU sessions, not the static control panel.
            if (disp.mirrorCookie && nowMs()-mirrorStopAt<300) return;
            if (mirrorActive || disp.mirrorCookie) {
                if (!disp.mirrorRestore(panelScreen))disp.restore();
            }
            rf_session_free(mirror);
            mirror=nullptr; mirrorActive=false; mirrorStopping=false;
            be.invalidate(); want=true;
            logf("GPU mirror: restored static controls");
        };'''),
(present_anchor, "if (mirrorStopping)stopMirror();\n                if (mirror && !mirrorStopping)\n                {\n                    const bool changed = want;\n                    if (changed) { settingsView.mirrorHudStyle=true; settingsView.gameRender(); settingsView.mirrorHudStyle=false; }\n                    int state = rf_session_frame(mirror,t,disp.flipPending(),changed,be.pixels(panelScreen));\n                    if (state<0 || (state==0 && t-lastMirrorStart>1000)) { logf(\"GPU mirror: producer/import/fence unavailable, restoring static controls\"); stopMirror(); }\n                    else { if(state>0 && !mirrorActive)logf(\"GPU mirror: first fenced bottom flip queued\"); mirrorActive = state>0; }\n                    if (mirrorActive) want=false;\n                }\n" + render_prefix),
(poll_anchor,'poll(fds, nf, mirror ? 4 : ('+poll_anchor.removeprefix('poll(fds, nf, ') + ')'),
('if (ev.screen != panelScreen) return;\t// touch only on the panel', '''if (ev.screen != panelScreen) return; // touch only on the panel
                        if (mirrorActive && !mirrorStopping && (ev.type==InputEvent::TOUCH_DOWN||ev.type==InputEvent::TOUCH_MOVE||ev.type==InputEvent::TOUCH_UP))
                        {
                            const int e=ev.type==InputEvent::TOUCH_DOWN ? RF_DOWN : ev.type==InputEvent::TOUCH_MOVE ? RF_MOVE : RF_UP;
                            if (rf_session_input(mirror,e,nowMs(),ev.x,ev.y)) { bottomIdle.activity(nowMs()); want=true; return; }
                        }'''),
('if (pidFd >= 0) ::close(pidFd);\n\t\tif (gbaHost)', '''// No game process remains. Drain outstanding scanout events.
        if(mirror) {
            for(int retry=0;mirror && retry<12;++retry){
                stopMirror();
                if(!mirror)break;
                pollfd drain{disp.pollFd(),POLLIN,0};
                if(poll(&drain,1,20)>0&&(drain.revents&POLLIN))disp.handleEvents();
            }
            if(mirror){
                disp.restore(); rf_session_free(mirror); mirror=nullptr;
            }
        }
        if (pidFd >= 0) ::close(pidFd);
        if (gbaHost)'''),
('pid_t pid = fork();\n\t\t// The parent lets go', '''MirrorLink mirrorLink;
        if (!disp.mirrorCookie && gameScreen==0 &&
            getConfValue(o.data+"/settings.conf","azeez_idle_reflection","on")!="off" &&
            MirrorLink::approved(panel,sd.id,sd.run)) mirrorLink.open();
        pid_t pid = fork();
        if (pid!=0) mirrorLink.parent();
        // The parent lets go'''),
('setsid();\n\t\t\tsignal(SIGPIPE, SIG_DFL);','mirrorLink.execChild();\n\t\t\tsetsid();\n\t\t\tsignal(SIGPIPE, SIG_DFL);'),
(call, call[:-2]+', mirrorLink.takeOwner());')
])

edit('settings.h',[('\t\tvoid gameRender();', '''\t\tbool mirrorHudStyle = false; // true only within the isolated HUD draw
\t\tvoid gameRender();''')])
edit('settings.cpp',[
    ('void Settings::box(const std::string& kind, bool on, float x, float y, float w, float h)\n\t{', '''void Settings::box(const std::string& kind, bool on, float x, float y, float w, float h)
    {
        if (mirrorHudStyle) {
            auto fill=[&](int xx,int yy,int ww,int hh,unsigned rgb){
                if(ww>0&&hh>0) be->fill(xx,yy,ww,hh,Color::hex(rgb));
            };
            int xx=std::lround(X(x)), yy=std::lround(X(y));
            int ww=std::lround(X(w)), hh=std::lround(X(h));
            if(kind=="screen")fill(xx,yy,ww,hh,banana_mirror_hud::transparent);
            else banana_mirror_hud::panel(fill,xx,yy,ww,hh,on||kind=="pick");
            return;
        }'''),
    ('if (t.empty()) return 0;\n\t\trnds::TextStyle st;', '''if (t.empty()) return 0;
        if (mirrorHudStyle && t.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .:-/")==std::string::npos) {
            const int px=std::max(1,(int)std::floor(X(size<17?1:2)));
            if(!measureOnly){
                auto paint=[&](int xx,int yy,int ww,int hh,unsigned rgb){ be->fill(xx,yy,ww,hh,Color::hex(rgb)); };
                banana_mirror_hud::label(paint,t,std::lround(X(x)),std::lround(X(top)),px);
            }
            return t.size()*6*px/s;
        }
        rnds::TextStyle st;''')
])
p=root/'settings.cpp'
p.write_text('#include "mirror-hud.h"\n'+p.read_text())
edit('settings_gamepanel.cpp',[
    ('\t\t\tfor (int r = 0; r < 12; r++)\n\t\t\t\tfor (int c = 0; c < 12; c++)\n\t\t\t\t\tif (GTILES[i].icon[r][c] == \'#\')', '''            if (mirrorHudStyle) {
                auto paint=[&](int xx,int yy,int ww,int hh,unsigned rgb){ be->fill(xx,yy,ww,hh,Color::hex(rgb)); };
                for(int pass=0;pass<3;++pass)for(int rr=0;rr<12;++rr)for(int cc=0;cc<12;++cc)
                    if(GTILES[i].icon[rr][cc]=='#') banana_mirror_hud::block(paint,ix+cc*k,iy+rr*k,k,pass,0xe4efff);
            } else
            for (int r = 0; r < 12; r++)
                for (int c = 0; c < 12; c++)
                    if (GTILES[i].icon[r][c] == '#')''')
])
p=root/'settings_gamepanel.cpp'
p.write_text('#include "mirror-hud.h"\n'+p.read_text())
