#!/usr/bin/env python3
"""Layer panel injector; apply onto the final native owner AFTER existing overlays."""
from pathlib import Path
import sys,re,shutil
r=Path(sys.argv[1])
here=Path(__file__).resolve().parent
def edit(name,old,new):
 p=r/name;s=p.read_text()
 if s.count(old)!=1:raise RuntimeError(f"{name}: expected one {old!r}, got {s.count(old)}")
 p.write_text(s.replace(old,new,1))
shutil.copyfile(here/'classic-layer-session.h',r/'classic-layer-session.h')
edit('main.cpp','#include "launch-link.h"','#include "launch-link.h"\n#include "classic-layer-session.h"')
p=r/'main.cpp';s=p.read_text()
decl=re.findall(r'auto gamePanel = \[&\]\([^\n]*\)',s)
call=re.findall(r'(?m)^\s*gamePanel\(pid, [^\n]*\);',s)
if len(decl)!=1 or len(call)!=1:raise RuntimeError('unknown game panel signature')
s=s.replace(decl[0],decl[0][:-1]+', const std::string& classicLayerDir)',1)
s=s.replace(call[0],call[0][:-2]+', classicLink.dir());',1)
p.write_text(s)
edit('main.cpp','settingsView.gameOpen(title, sysName, panelScreen, input.hasTouch(panelScreen));',
     'settingsView.gameOpen(title, sysName, panelScreen, input.hasTouch(panelScreen));\n            settingsView.classicOpen(classicLayerDir);')
edit('main.cpp','MirrorLink mirrorLink;', '''classic_layer::Link classicLink;
        classicLink.begin(panel && gameScreen==0,sd.id,o.data+"/classic-layers");
        MirrorLink mirrorLink;''')
edit('main.cpp','mirrorLink.execChild();','mirrorLink.execChild();\n            classicLink.child();')
edit('main.cpp','else if (op == "gtouch")','''else if (op == "classicpanel")
        {
            // Headless verification of the actual game panel input and drawing.
            std::string dir;
            std::getline(cs >> std::ws,dir);
            settings.gameOpen("Classic layer test","Classic",1,true);
            settings.classicOpen(dir);
            settings.gameUpdate(now);
            logf("classicpanel: ready %d status %s view %s trace %d",settings.classicReady(),settings.classicStatus(),settings.gamePanelView().c_str(),getenv("MIKEOS_TEST_CLASSIC_TOUCH")!=nullptr);
        }
        else if (op == "gtouch")''')
edit('main.cpp','settings.gameTouch(x * k, y * k, true);','if (getenv("MIKEOS_TEST_CLASSIC_TOUCH")) logf("classic before touch: ready %d status %s k %.3f",settings.classicReady(),settings.classicStatus(),k);\n            settings.gameTouch(x * k, y * k, true);')
p=r/'settings.h';p.write_text('#include "classic-layer-session.h"\n'+p.read_text())
edit('settings.h','\t\tvoid gameRender();', '''        classic_layer::Panel classicLayers;
        bool classicPage=false, classicEntryDrawn=false;
        int classicDown=-1;
        void classicOpen(const std::string& dir) { classicPage=false; classicEntryDrawn=false; classicDown=-1; classicLayers.begin(dir,data+"/classic-layers"); classicLayers.poll(now); }
        bool classicReady() const { return classicLayers.ready(); }
        const char* classicStatus() const { return classicLayers.status(); }
        void classicFrame(const SPal& p);
        int classicHit(float lx,float ly) const;
        void gameRender();''')
edit('settings_gamepanel.cpp','void Settings::gameClose()\n\t{',
     'void Settings::gameClose()\n\t{\n        classicLayers.clear(); classicPage=false; classicEntryDrawn=false; classicDown=-1;')
edit('settings_gamepanel.cpp','std::string Settings::gamePanelView() const\n\t{',
     'std::string Settings::gamePanelView() const\n\t{\n        if (classicPage) return "layers";')
edit('settings_gamepanel.cpp','if (gbaPanel.update(t)) changed = true;', 
     'if (classicLayers.poll(t)) changed = true;\n        if (gbaPanel.update(t)) changed = true;')
edit('settings_gamepanel.cpp','Settings::GameAction Settings::gameTouch(float x, float y, bool down)\n\t{','''Settings::GameAction Settings::gameTouch(float x, float y, bool down)
    {
        const float cx=x/s,cy=y/s;
        if (getenv("MIKEOS_TEST_CLASSIC_TOUCH")) fprintf(stderr,"classic-touch raw %.2f %.2f scale %.2f logical %.2f %.2f down %d ready %d keys %d ach %d page %d prev %d\\n",x,y,s,cx,cy,down,classicLayers.ready(),gKeysOpen,gAchOpen,classicPage,classicDown);
        if (classicPage) {
            int ch=classicHit(cx,cy);
            if (down) { classicDown=ch; return G_NONE; }
            int was=classicDown;
            classicDown=-1;
            if (was!=ch || ch<0) return G_NONE;
            if (ch==100) classicPage=false;
            else if (ch==101) classicLayers.reset();
            else classicLayers.choose((unsigned)ch/3,(unsigned)ch%3);
            return G_NONE;
        }
        if (classicEntryDrawn && classicLayers.ready() && !gKeysOpen && !gAchOpen && cx>=470 && cx<622 && cy>=428 && cy<472) {
            if (down) classicDown=102;
            else { if (classicDown==102) { classicPage=true; gDown=gFlash=-1; } classicDown=-1; }
            return G_NONE;
        }
        if (!down) classicDown=-1;
        /* Existing game-panel controls follow unmodified. */''')
edit('settings_gamepanel.cpp','void Settings::gameRender()\n\t{','void Settings::gameRender()\n\t{\n        classicEntryDrawn=false;')
edit('settings_gamepanel.cpp','if (gKeysOpen) { gameKeysFrame(p); be->endScreen(); return; }',
     'if (classicPage) { classicFrame(p); be->endScreen(); return; }\n        if (gKeysOpen) { gameKeysFrame(p); be->endScreen(); return; }')
edit('settings_gamepanel.cpp','if (compOn()) compIcon();\n\t\tbe->endScreen();','''if(classicLayers.ready() && gTouch) {
            classicEntryDrawn=true;
            box("slot",false,18,428,604,44);
            text(fit("Tap a tile or hold F",false,15,430),false,15,24,438,p.muted);
            box("pick",true,470,428,152,44);
            text("Layers",true,19,505,439,p.onPickAccent);
        }
        if (compOn()) compIcon();
        be->endScreen();''')
p=r/'settings_gamepanel.cpp';s=p.read_text()
anchor='\n\tvoid Settings::gameRender()'
new='''
    int Settings::classicHit(float x,float y) const
    {
        if(y>=424&&y<472) {
            if(x>=18&&x<186)return 100;
            if(x>=432&&x<622)return 101;
        }
        for(unsigned i=0;i<classicLayers.count();i++) {
            const float top=80+i*65;
            if(y<top||y>=top+56)continue;
            for(int m=0;m<3;m++) {
                if(m==2&&!classicLayers.extended(i))continue;
                float left=190+m*142;
                if(x>=left&&x<left+132)return i*3+m;
            }
        }
        return -1;
    }
    void Settings::classicFrame(const SPal& p)
    {
        box("bubble",false,18,14,604,54);
        text("Display layers",true,24,35,25,p.ink);
        text("Saved per game",false,15,420,32,p.muted);
        const char* labels[]={"Off","Native","Extended"};
        for(unsigned i=0;i<classicLayers.count();i++) {
            float y=80+i*65;
            box("slot",false,18,y,162,56);
            text(classicLayers.name(i),true,19,29,y+18,p.ink);
            for(unsigned m=0;m<3;m++) {
                if(m==2&&!classicLayers.extended(i))continue;
                bool selected=classicLayers.mode(i)==m;
                float x=190+m*142;
                box(selected?"pick":"slot",selected,x,y,132,56);
                Color fg=selected?p.onPickAccent:p.ink;
                float w=text(labels[m],true,16,0,0,fg,false,0,true);
                text(labels[m],true,16,x+(132-w)/2,y+19,fg);
            }
        }
        box("slot",false,18,424,168,48);text("Back",true,19,75,438,p.ink);
        box("slot",false,432,424,190,48);text("Reset defaults",true,17,448,440,p.ink);
        if(classicLayers.error())text("Could not save",false,15,210,438,p.muted);
    }
'''
if s.count(anchor)!=1:raise RuntimeError("gameRender anchor")
p.write_text(s.replace(anchor,new+anchor,1))

# Show exact generated touch entry in CI, ensuring the handler isn't behind an unrelated early return.
p=r/'settings_gamepanel.cpp';s=p.read_text();a=s.index('Settings::GameAction Settings::gameTouch(float x, float y, bool down)');print(s[a:a+2000])

# Combined smooth owner: exercise the actual independent RGBA text plane in
# the headless panel test, without affecting the physical input/render path.
if 'mirrorHudPixels()' in (r/'settings.h').read_text():
 edit('main.cpp','else if (op == "classicpanel")','''else if (op == "classicmirror")
        {
            // Same native Settings HUD render used for the live reflection overlay.
            settings.mirrorHudReset(o.w,o.h);
            settings.mirrorHudStyle=true;
            settings.gameRender();
            settings.mirrorHudStyle=false;
            const uint32_t* rgba=settings.mirrorHudPixels();
            unsigned covered=0;
            if(rgba)for(int y=o.h*428/480;y<o.h*472/480;y++)
                for(int x=o.w*470/640;x<o.w*622/640;x++)
                    if((rgba[(size_t)y*o.w+x]>>24)!=0)covered++;
            logf("classicmirror: RGBA footer text pixels %u",covered);
            if(!covered)return 2;
        }
        else if (op == "classicpanel")''')
