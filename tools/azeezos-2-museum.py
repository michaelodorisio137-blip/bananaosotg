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


# Native magazine fast path. Apply after Museum so shared anchors remain stable.
p=ui/"azeez_magazines.h"
s=p.read_text().replace("#include <deque>","#include <deque>\n#include <thread>\n#include <mutex>\n#include <condition_variable>\n#include <map>\n#include <atomic>")
a=s.index("struct PdfCache {")
b=s.index("inline Guide read(const std::string& manifest)",a)
s=s[:a]+r'''inline const char* pdfEnv(){return "LC_ALL=C LD_LIBRARY_PATH=/usr/lib/azeez-pdf FONTCONFIG_FILE=/usr/share/azeez-pdf/fonts.conf ";}
struct PdfCache {
    struct Job {std::string pdf,file;size_t page;int size;};
    std::string dir;
    unsigned serial=0;
    std::mutex mu;
    std::condition_variable cv;
    std::deque<Job> jobs;
    std::deque<std::string> files;
    std::map<std::string,int> state;
    std::atomic<unsigned> revision{0};
    bool stopping=false;
    std::thread worker;
    PdfCache(){
        char p[]="/tmp/azeez-pdf-XXXXXX";if(char* d=mkdtemp(p))dir=d;
        if(!dir.empty())worker=std::thread([this]{run();});
    }
    ~PdfCache(){
        {std::lock_guard<std::mutex> l(mu);stopping=true;jobs.clear();}
        cv.notify_one();if(worker.joinable())worker.join();
        for(const auto& f:files)unlink(f.c_str());
        if(!dir.empty())rmdir(dir.c_str());
    }
    void run(){
        for(;;){
            Job j;
            {std::unique_lock<std::mutex> l(mu);cv.wait(l,[&]{return stopping||!jobs.empty();});
             if(stopping)return;j=jobs.front();jobs.pop_front();}
            std::string n=std::to_string(j.page+1), tmp=j.file+".part";
            std::string cmd=std::string(pdfEnv())+"/bin/busybox timeout 45 /usr/libexec/banana/pdftoppm -f "+n+" -l "+n+" -singlefile -scale-to "+std::to_string(j.size)+" -png "+quote(j.pdf)+" "+quote(tmp)+" >/dev/null 2>&1";
            bool ok=system(cmd.c_str())==0&&regular(tmp+".png",16*1024*1024)&&rename((tmp+".png").c_str(),j.file.c_str())==0;
            unlink((tmp+".png").c_str());
            {std::lock_guard<std::mutex> l(mu);
             state[j.file]=ok?2:3;
             if(ok){files.push_back(j.file);
               while(files.size()>18){auto old=files.front();files.pop_front();unlink(old.c_str());state.erase(old);}
             }}
            ++revision;
        }
    }
    bool request(const std::string& pdf,size_t page,const std::string& file,int size,bool urgent){
        if(dir.empty()||file.compare(0,dir.size()+1,dir+"/")!=0)return false;
        std::lock_guard<std::mutex> l(mu);
        if(regular(file,16*1024*1024))return true;
        auto i=state.find(file);
        if(i!=state.end()){
            if(i->second==1&&urgent){
                auto q=std::find_if(jobs.begin(),jobs.end(),[&](const Job& j){return j.file==file;});
                if(q!=jobs.end()){Job j=*q;jobs.erase(q);jobs.push_front(j);}
            }
            return false;
        }
        if(jobs.size()>=24){state.erase(jobs.back().file);jobs.pop_back();}
        state[file]=1;
        Job j{pdf,file,page,size};if(urgent)jobs.push_front(j);else jobs.push_back(j);
        cv.notify_one();return false;
    }
};
inline PdfCache& pdfCache(){static PdfCache c;return c;}
inline Guide readPdf(const std::string& path){
    Guide g;
    if(path.empty()||path[0]!='/'||!regular(path,8LL*1024*1024*1024))return g;
    auto& cache=pdfCache();if(cache.dir.empty())return g;
    std::string cmd=std::string(pdfEnv())+"/bin/busybox timeout 30 /usr/libexec/banana/pdfinfo "+quote(path)+" 2>/dev/null";
    FILE* f=popen(cmd.c_str(),"r");if(!f)return g;
    char line[512];int pages=0,n=0;
    while(fgets(line,sizeof line,f))if(sscanf(line,"Pages: %d",&n)==1)pages=n;
    if(pclose(f)!=0||pages<1||pages>2048)return g;
    std::string prefix=cache.dir+"/"+std::to_string(++cache.serial)+"-";
    for(int i=1;i<=pages;i++){g.pages.push_back(prefix+std::to_string(i)+".png");g.links.emplace_back();}
    return g;
}
inline bool pageReady(const std::string& manifest,size_t at,const std::string& file){
    if(!isPdf(manifest))return regular(file,16*1024*1024);
    return pdfCache().request(manifest,at,file,1920,true);
}
inline void prefetch(const std::string& path,const std::vector<std::string>& pages,size_t at){
    if(!isPdf(path))return;
    for(size_t i=at+1;i<pages.size()&&i<=at+3;i++)pdfCache().request(path,i,pages[i],1920,false);
}
inline std::string coverPath(const std::string& path){
    unsigned long long h=14695981039346656037ull;
    for(unsigned char c:path){h^=c;h*=1099511628211ull;}
    struct stat st{};if(stat(path.c_str(),&st)!=0)return "";
    return pdfCache().dir+"/cover-"+std::to_string(h)+"-"+std::to_string(st.st_mtime)+"-"+std::to_string(st.st_size)+".png";
}
inline bool coverReady(const std::string& path,const std::string& file){
    return !file.empty()&&pdfCache().request(path,0,file,360,false);
}
''' + s[b:]
p.write_text(s)
# Reader redraws only when a background result changes. Keep already uploaded textures.
sub("settings.cpp",'#include "azeez_magazines.h"','#include "azeez_magazines.h"') if False else None
p=ui/"settings.cpp";s=p.read_text()
s=s.replace('#include "settings.h"','#include "settings.h"\n#include "azeez_magazines.h"',1)
p.write_text(s)
sub("settings.h","bool magazineReading() const { return page==MAGAZINE; }",'''bool magazineReading() const { return page==MAGAZINE; }
        unsigned magazineRevision=0;
        bool magazineGrid=false, magazineFromGrid=false, magazineExitGrid=false;
        size_t magazineGridAt=0;
        std::vector<std::string> magazineGridPaths,magazineGridTitles;
        rnds::TexPtr magazineCovers[6];
        std::string magazineCoverKeys[6];
        void openMagazineGrid(const std::vector<std::string>& paths,const std::vector<std::string>& titles);
        void magazineGridDraw(int screen);
        Result magazineGridPress(Key k);
        bool magazineGridExit(){bool v=magazineExitGrid;magazineExitGrid=false;return v;}''')
# Result is declared later in Settings, so declare the grid input method next to the existing reader method.
p=ui/"settings.h";s=p.read_text().replace("        Result magazineGridPress(Key k);\n","")
s=s.replace("Result magazinePress(Key k);","Result magazinePress(Key k);\n        Result magazineGridPress(Key k);",1);p.write_text(s)
sub("settings.cpp","int Settings::nextWake(double t) const\n\t{","int Settings::nextWake(double t) const\n\t{\n        if(mOpen && page==MAGAZINE)return 100;")
sub("settings.cpp","if (!mOpen) return false;\n\t\tbool scrapeChanged",'''if (!mOpen) return false;
        if(page==MAGAZINE) {
            unsigned v=azmag::pdfCache().revision.load();
            if(v!=magazineRevision){
                magazineRevision=v;
                if(!magazineTexture)magazineLoaded=false;
                for(int i=0;i<2;i++)if(!magazineBookTexture[i])magazineBookIndex[i]=size_t(-1);
                return true;
            }
            return false;
        }
        bool scrapeChanged''')
sub("settings.cpp","if(page==MAGAZINE) {\n            if(museumMode)","if(page==MAGAZINE) {\n            if(magazineGrid){magazineGridDraw(0);magazineGridDraw(1);return;}\n            if(museumMode)")
sub("settings_gamepanel.cpp","open();museumMode=false;museumInfo.clear();magazineOpen(manifest);page=MAGAZINE;magazineBook=true;","open();museumMode=false;museumInfo.clear();magazineGrid=false;magazineOpen(manifest);page=MAGAZINE;magazineBook=true;")
sub("settings_gamepanel.cpp","open();magazineOpen(manifest);page=MAGAZINE;magazineBook=false;museumMode=true;","open();magazineGrid=false;magazineFromGrid=false;magazineOpen(manifest);page=MAGAZINE;magazineBook=false;museumMode=true;")
sub("settings_gamepanel.cpp","if(k==Key::B) { magazineRemember();magazineTexture.reset();magazineBookClear();close();return CLOSED; }",'''if(magazineGrid)return magazineGridPress(k);
        if(k==Key::B) { magazineRemember();magazineTexture.reset();magazineBookClear();
            if(magazineFromGrid){magazineGrid=true;magazineFromGrid=false;return MOVED;}
            close();return CLOSED; }''')
sub("settings_gamepanel.cpp","if(!magazineBook) return screen==1?touch(x,y,down):NONE;",'''if(magazineGrid){
            float cx=x/s,cy=y/s;
            if(down){magazineFinger=true;magazineFingerScreen=screen;magazineFingerX=cx;magazineFingerY=cy;return NONE;}
            if(!magazineFinger||magazineFingerScreen!=screen)return NONE;
            magazineFinger=false;
            if(cx<0||cx>=640||cy<0||cy>=480)return NONE;
            if(cy>=430)return magazineGridPress(cx<213?Key::L:cx<426?Key::R:Key::B);
            if(cy<40)return NONE;
            size_t i=(magazineGridAt/6)*6+size_t(screen*3)+size_t(cx/213.34f);
            if(i<magazineGridPaths.size()){magazineGridAt=i;return magazineGridPress(Key::A);}
            return NONE;
        }
        if(!magazineBook){
            if(museumMode)return screen==1?touch(x,y,down):NONE;
            if(down){magazineFinger=true;magazineFingerScreen=screen;magazineFingerX=x/s;magazineFingerY=y/s;return NONE;}
            if(!magazineFinger||magazineFingerScreen!=screen)return NONE;
            magazineFinger=false;float cx=x/s,cy=y/s;
            if(cx<0||cx>=640||cy<0||cy>=480)return NONE;
            if(cy>=430)return magazinePress(cx<160?Key::L:cx<320?Key::R:cx<480?Key::Y:Key::B);
            if(cx-magazineFingerX>65||cx-magazineFingerX< -65){magazineStep(cx>magazineFingerX?-1:1);return MOVED;}
            magazineZoom=magazineZoom==1?2:magazineZoom;magazinePanX=cx>=320;magazinePanY=cy>=224;return MOVED;
        }''')
sub("settings_gamepanel.cpp","if(cx<64) {magazineZoom=magazineZoom==1?2:1;return MOVED;}","if(cx<64) {magazineZoom=magazineZoom==1?2:magazineZoom==2?3:1;return MOVED;}\n        if(cx>580){return magazinePress(Key::B);}")
# Do not resize PDFs a second time; retain the full 1920-pixel raster for zoom.
sub("settings_gamepanel.cpp","if(k<1.f) src=rnds::resize(src,std::max(1,int(src.w*k)),std::max(1,int(src.h*k)));","if(k<1.f && !azmag::isPdf(magazineManifest)) src=rnds::resize(src,std::max(1,int(src.w*k)),std::max(1,int(src.h*k)));")
sub("settings_gamepanel.cpp","size_t at=left==0?(screen==0?size_t(-1):0):left+size_t(screen);","size_t at=left==0?(screen==0?size_t(-1):0):left+size_t(screen);\n        if(screen==1)azmag::prefetch(magazineManifest,magazinePages,left+1);")
sub("settings_gamepanel.cpp",'text("Magazine page unavailable",true,22,24,190,p.ink);','text(azmag::isPdf(magazineManifest)&&!magazinePages.empty()?"Rendering PDF page...":"Magazine page unavailable",true,22,24,190,p.ink);')
sub("settings_gamepanel.cpp","if(k==Key::Y) {magazineZoom=magazineZoom==1?2:1;return MOVED;}","if(k==Key::Y) {magazineZoom=azmag::isPdf(magazineManifest)?(magazineZoom==1?2:magazineZoom==2?3:1):(magazineZoom==1?2:1);return MOVED;}")
sub("settings_gamepanel.cpp","void Settings::magazineBookDraw(int screen)",r'''void Settings::openMagazineGrid(const std::vector<std::string>& paths,const std::vector<std::string>& titles){
        open();page=MAGAZINE;magazineGrid=true;magazineFromGrid=false;museumMode=false;
        magazineGridPaths=paths;magazineGridTitles=titles;magazineGridAt=0;magazineFinger=false;
        for(int i=0;i<6;i++){magazineCovers[i].reset();magazineCoverKeys[i].clear();}
    }
    Settings::Result Settings::magazineGridPress(Key k){
        size_t n=magazineGridPaths.size();
        if(k==Key::B){magazineGrid=false;magazineExitGrid=true;close();return CLOSED;}
        if(!n)return NONE;
        if(k==Key::A){magazineFromGrid=true;openMagazine(magazineGridPaths[magazineGridAt]);return MOVED;}
        if(k==Key::LEFT&&magazineGridAt>0)--magazineGridAt;
        if(k==Key::RIGHT&&magazineGridAt+1<n)++magazineGridAt;
        if(k==Key::UP&&magazineGridAt>=3)magazineGridAt-=3;
        if(k==Key::DOWN)magazineGridAt=std::min(n-1,magazineGridAt+3);
        if(k==Key::L)magazineGridAt=magazineGridAt>=6?magazineGridAt-6:0;
        if(k==Key::R)magazineGridAt=std::min(n-1,magazineGridAt+6);
        return MOVED;
    }
    void Settings::magazineGridDraw(int screen){
        SPal p=pal(light);be->beginScreen(screen);box("screen",false,0,0,640,480);
        text("MAGAZINES | COVER VIEW",true,22,12,8,p.accent);
        size_t base=(magazineGridAt/6)*6;
        for(int c=0;c<3;c++){
            int slot=screen*3+c;size_t at=base+size_t(slot);float x=8.f+c*210.f;
            if(at>=magazineGridPaths.size()){magazineCovers[slot].reset();magazineCoverKeys[slot].clear();continue;}
            const auto& path=magazineGridPaths[at];
            if(magazineCoverKeys[slot]!=path){magazineCoverKeys[slot]=path;magazineCovers[slot].reset();}
            box("slot",at==magazineGridAt,x,45,202,375);
            if(!magazineCovers[slot]){
                std::string file;
                if(azmag::isPdf(path)){file=azmag::coverPath(path);if(!azmag::coverReady(path,file))file.clear();}
                else {auto g=azmag::read(path);if(!g.pages.empty())file=g.pages[0];}
                int iw=0,ih=0;
                if(!file.empty()&&azmag::regular(file,16*1024*1024)&&rnds::imageSize(file,iw,ih)&&iw>0&&ih>0&&iw<=4096&&ih<=4096&&static_cast<long long>(iw)*ih<=8000000){
                    auto b=rnds::decodeFile(file);if(!b.empty())magazineCovers[slot]=be->upload(b,true);
                }
            }
            const auto& t=magazineCovers[slot];
            if(t&&t->w>0&&t->h>0){float k=std::min(190.f/t->w,298.f/t->h),w=t->w*k,h=t->h*k;
                be->draw(t,X(x+(202-w)/2),X(53+(298-h)/2),X(w),X(h),Color(1,1,1,1));}
            else text("PDF",true,22,x+70,185,p.accent);
            wrapped(magazineGridTitles[at],15,x+6,355,190,3,p.ink);
        }
        const char* labels[]={"Previous","Next","Back"};
        for(int i=0;i<3;i++){box("slot",false,4+i*213,430,205,44);text(labels[i],true,18,12+i*213,442,p.ink);}
        be->endScreen();
    }
    void Settings::magazineBookDraw(int screen)''')
sub("main.cpp","int g = lib.pendingLaunch();\n        if (g >= 0)",'''if(settingsView.magazineGridExit()){
            std::lock_guard<std::mutex> l(worker.uiLock);
            ui->setHome(lib.currentShelf());dirty=true;
        }
        if(!settingsView.isOpen() && ui->view()==rnds::UI::LIBRARY &&
           lib.currentShelf()>=0 && lib.currentShelf()<lib.systemCount() &&
           lib.shelf(lib.currentShelf()).def.id=="magazines" && lib.pendingLaunch()<0){
            std::lock_guard<std::mutex> l(worker.uiLock);
            std::vector<std::string> paths,titles;
            for(const auto& item:lib.shelf(lib.currentShelf()).games){paths.push_back(item.path);titles.push_back(item.title);}
            settingsView.openMagazineGrid(paths,titles);dirty=true;rep.key=Key::NONE;
        }
        int g = lib.pendingLaunch();
        if (g >= 0)''')
print("PASS: asynchronous lossless PDF raster, prefetch, dual-touch magazine cover grid")

# Visible controls on either touchscreen. Keep legacy Museum and guide controls intact.
sub("settings.h","void magazineGridDraw(int screen);","void magazineGridDraw(int screen);\n        void magazineToolbar();")
p=ui/"settings_gamepanel.cpp";s=p.read_text()
a=s.index("    Settings::Result Settings::magazineScreenTouch(")
b=s.index("    void Settings::openMagazineGrid(",a)
part=s[a:b]
# Both modes use the same explicit touch targets, and retain swipe navigation.
part=part.replace("if(cy>=430)return magazinePress(cx<160?Key::L:cx<320?Key::R:cx<480?Key::Y:Key::B);","if(cy>=430 && azmag::isPdf(magazineManifest))return magazinePress(cx<128?Key::L:cx<256?Key::R:cx<384?Key::Y:cx<512?Key::X:Key::B);\n            if(cy>=430)return magazinePress(cx<160?Key::L:cx<320?Key::R:cx<480?Key::Y:Key::B);")
anchor="if(cx<0 || cx>=640 || cy<0 || cy>=480) return NONE;"
if part.count(anchor)!=1: raise SystemExit("PDF touch bounds mismatch")
part=part.replace(anchor,anchor+"\n        if(azmag::isPdf(magazineManifest) && cy>=430)return magazinePress(cx<128?Key::L:cx<256?Key::R:cx<384?Key::Y:cx<512?Key::X:Key::B);")
# Only the explicit Back control should close a PDF; zoomed panning must not exit.
part=part.replace("if(cx>580){return magazinePress(Key::B);}","if(cx>580 && !azmag::isPdf(magazineManifest)){return magazinePress(Key::B);}")
s=s[:a]+part+s[b:]
p.write_text(s)
sub("settings_gamepanel.cpp","void Settings::magazineBookDraw(int screen)",'''void Settings::magazineToolbar(){
        SPal p=pal(light);
        box("screen",false,0,430,640,50);
        const char* labels[]={"Previous","Next","Zoom","View","Back"};
        for(int i=0;i<5;i++){box("slot",false,3+i*128,432,122,44);text(labels[i],true,16,9+i*128,445,p.ink);}
    }
    void Settings::magazineBookDraw(int screen)''')
p=ui/"settings_gamepanel.cpp";s=p.read_text();a=s.index("    void Settings::magazineBookDraw(int screen)");b=s.index("    void Settings::magazineDraw(int screen,bool playing)",a)
part=s[a:b]
part=part.replace("        be->endScreen();","        if(azmag::isPdf(magazineManifest))magazineToolbar();\n        be->endScreen();",1)
# Fit within the visible area at 1x, rather than obscure the last 50 pixels.
part=part.replace("float k=magazineZoom*std::min(640.f/t->w,480.f/t->h);","float viewH=azmag::isPdf(magazineManifest)?430.f:480.f;\n            float k=magazineZoom*std::min(640.f/t->w,viewH/t->h);")
part=part.replace("float y=h<=480?(480-h)/2:(magazinePanY?480-h:0);","float y=h<=viewH?(viewH-h)/2:(magazinePanY?viewH-h:0);")
s=s[:a]+part+s[b:];p.write_text(s)
sub("settings_gamepanel.cpp","int n=playing?6:4;float step=640.f/n;","if(!playing && !museumMode && azmag::isPdf(magazineManifest)){magazineToolbar();be->endScreen();return;}\n        int n=playing?6:4;float step=640.f/n;")
p=ui/"settings.cpp";s=p.read_text()
a=s.index("if(page==MAGAZINE) {\n            if(magazineGrid)")
b=s.index("magazineDraw(1,false);return;",a)
# There are two paths: Museum and upright. Add the toolbar only to the latter.
b=s.index("magazineDraw(1,false);return;",b+1)
k=s.rfind("be->endScreen();",a,b)
if k<0: raise SystemExit("upright toolbar anchor")
s=s[:k]+"if(azmag::isPdf(magazineManifest))magazineToolbar();\n            "+s[k:]
p.write_text(s)
print("PASS: visible Previous / Next / Zoom / View / Back on both PDF screens")
