#!/usr/bin/env python3
"""Native Museum Mode: searchable physical exhibits; never launch an emulator."""
from pathlib import Path
import sys
root=Path(sys.argv[-1])
fs=root if sys.argv[1]=="--rootfs" else root/"system/rootfs"
conf=fs/"etc/banana/systems.conf"
s=conf.read_text()
if "[museum]" not in s:
    conf.write_text(s.rstrip()+"\n\n[museum]\nname = Museum Mode\nmaker = My Collection / GAMEYE\nfolder = museum\next = museum\nrun = banana-museum\nalways = yes\n")
doc=fs/"usr/share/banana/museum/README.txt"
doc.parent.mkdir(parents=True,exist_ok=True)
doc.write_text("Museum Mode: import your GAMEYE CSV using museum-import.py into the ROM root's museum directory. Keep your collection data local. Select an exhibit for catalog information and photos. Left/right or L/R changes photos; Y zooms, B exits. Reference photos are not photographs of your own items. No ROMs or emulator changes are required.\n")
if sys.argv[1]=="--rootfs": sys.exit(0)
ui=root/"ui/src"
def sub(name,a,b):
    p=ui/name;s=p.read_text()
    if b in s: return
    if s.count(a)!=1: raise SystemExit("Museum anchor mismatch: "+name+" "+repr(a[:90]))
    p.write_text(s.replace(a,b,1))
sub("settings.h","void openMagazine(const std::string& manifest);",'''void openMagazine(const std::string& manifest);
        void openMuseum(const std::string& manifest);
        bool museumMode=false;
        std::vector<std::string> museumInfo;''')
sub("settings_gamepanel.cpp","open();magazineOpen(manifest);page=MAGAZINE;magazineBook=true;",'''open();museumMode=false;museumInfo.clear();magazineOpen(manifest);page=MAGAZINE;magazineBook=true;''')
sub("settings_gamepanel.cpp","void Settings::openMagazine(const std::string& manifest)",'''void Settings::openMuseum(const std::string& manifest) {
        open();magazineOpen(manifest);page=MAGAZINE;magazineBook=false;museumMode=true;
        museumInfo.clear();
        const std::string info=manifest+".txt";
        if(azmag::regular(info,16384)) {
            std::ifstream in(info);std::string line;
            while(museumInfo.size()<10 && std::getline(in,line)) {
                if(!line.empty() && line.back()=='\\r') line.pop_back();
                museumInfo.push_back(line.substr(0,512));
            }
        }
        magazineDefaultRom.clear();magazineLinks.clear();
    }
    void Settings::openMagazine(const std::string& manifest)''')
sub("settings.cpp","if(magazineBook) { magazineBookDraw(0); magazineBookDraw(1); return; }",'''if(museumMode) {
                SPal p=pal(light);
                be->beginScreen(0);box("screen",false,0,0,640,480);
                text("MUSEUM MODE | MY COLLECTION",true,22,16,12,p.accent);
                if(museumInfo.empty()) text("Catalog information unavailable",true,20,16,58,p.ink);
                for(size_t i=0;i<museumInfo.size();i++)
                    text(fit(museumInfo[i],true,18,608),true,18,16,52+36*i,p.ink);
                text("Reference photographs are not ownership evidence.",true,15,16,448,p.accent);
                be->endScreen();magazineDraw(1,false);return;
            }
            if(magazineBook) { magazineBookDraw(0); magazineBookDraw(1); return; }''')
sub("settings_gamepanel.cpp","if(k==Key::X) { magazineBook=!magazineBook;magazineZoom=1;magazineBookClear();return MOVED; }",'''if(museumMode && (k==Key::X || k==Key::A)) { magazineZoom=magazineZoom==1?2:1;return MOVED; }
        if(k==Key::X) { magazineBook=!magazineBook;magazineZoom=1;magazineBookClear();return MOVED; }''')
sub("settings_gamepanel.cpp",'const char* read[]={"Previous","Next","Play game","Back"};', '''const char* read[]={"Previous","Next",museumMode?"Zoom":"Play game","Back"};''')
sub("settings_gamepanel.cpp",'else text(azmag::isPdf(magazineManifest)?"PDF page unavailable":"Guide page unavailable",true,22,24,190,p.ink);','''else text(museumMode?"No exhibit photo available":(azmag::isPdf(magazineManifest)?"PDF page unavailable":"Guide page unavailable"),true,22,24,190,p.ink);''')
sub("settings_gamepanel.cpp",'text("Magazines  |  Page "+std::to_string(magazinePages.empty()?0:magazinePage+1)+" / "+std::to_string(magazinePages.size()),true,16,12,3,p.accent);','''text(std::string(museumMode?"Museum | Photo ":"Magazines  |  Page ")+std::to_string(magazinePages.empty()?0:magazinePage+1)+" / "+std::to_string(magazinePages.size()),true,16,12,3,p.accent);''')
sub("settings_gamepanel.cpp","magazineLoaded=true;const auto& path=magazinePages[magazinePage];\n            if(azmag::pageReady(magazineManifest,magazinePage,path)) {","""magazineLoaded=true;const auto& path=magazinePages[magazinePage];
            int iw=0,ih=0;
            if(azmag::pageReady(magazineManifest,magazinePage,path) && rnds::imageSize(path,iw,ih) && iw>0 && ih>0 &&
                iw<=4096 && ih<=4096 && static_cast<long long>(iw)*ih<=8000000) {""")
sub("main.cpp",'if(lib.systemOf(g).id=="magazines") {','''if(lib.systemOf(g).id=="museum") {
                std::lock_guard<std::mutex> l(worker.uiLock);
                settingsView.openMuseum(lib.gameAt(g).path);dirty=true;rep.key=Key::NONE;
                continue;
            }
            if(lib.systemOf(g).id=="magazines") {''')
print("PASS: Museum Mode shelf, exhibit information and bounded photo viewer")
