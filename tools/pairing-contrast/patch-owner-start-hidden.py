from pathlib import Path
import sys,re
root=Path(sys.argv[1])
def edit(file, old, new):
    p=root/file
    s=p.read_text()
    assert s.count(old)==1,(file,old,s.count(old))
    p.write_text(s.replace(old,new,1))
edit('ui-lifecycle.h','static inline bool rf_ui_idle(','''static inline void rf_ui_begin(struct rf_ui *ui,uint64_t ms){
    ui->tap_ms=ui->drag_ms=0;
    ui->tap_x=ui->tap_y=0;
    ui->tap_valid=ui->swallow=ui->held=false;
    ui->view=RF_WATER;
    ui->activity_ms=ms;
}
static inline bool rf_ui_idle(''')
edit('native-session.c','s->w=w;s->h=h;s->ui.activity_ms=ms;',
     's->w=w;s->h=h;rf_ui_begin(&s->ui,ms);')
edit('mirror-lifetime.h','if(resilient&&!drawn){ui->activity_ms=ms;ui->view=RF_CONTROLS;}',
     'if(resilient&&!drawn&&ui->view==RF_CONTROLS){ui->activity_ms=ms;}')
# While awaiting the first GPU frame, the CPU owner is not permitted to flash a control menu.
# If the producer is unsupported or failed and mirror was freed, the normal controls remain accessible.
p=root/'main.cpp';s=p.read_text()
a=s.index('rf_session* mirror = mirrorFd>=0')
b=s.index('if (pidFd >= 0) ::close(pidFd);',a)
segment=s[a:b]
pattern=r'settingsView\.gameRender\(\);(\s*const uint32_t\* scr\[2\])'
assert len(re.findall(pattern,segment))==1
segment=re.sub(pattern,'''if (mirror && !mirrorActive) {
                        be.beginScreen(panelScreen);
                        be.fill(0,0,disp.width(),disp.height(),rnds::Color::hex(0x000000));
                        be.endScreen();
                    } else settingsView.gameRender();\\1''',segment,count=1)
old='if (mirrorActive && !mirrorStopping && (ev.type==InputEvent::TOUCH_DOWN||ev.type==InputEvent::TOUCH_MOVE||ev.type==InputEvent::TOUCH_UP))'
assert segment.count(old)==1
segment=segment.replace(old,old.replace('mirrorActive','mirror'),1)
p.write_text(s[:a]+segment+s[b:])
