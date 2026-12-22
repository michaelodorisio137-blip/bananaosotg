#!/usr/bin/env python3
"""Apply only after the production genre picker patches."""
import sys
from pathlib import Path
src=Path(sys.argv[1])/"ui/src"
(src/"mod_native.h").write_text(Path(__file__).with_name("native.h").read_text())

def sub(f,a,b):
    p=src/f
    s=p.read_text()
    assert s.count(a)==1,(f,a,s.count(a))
    p.write_text(s.replace(a,b,1))

sub("settings.h","GENRE_PICK, GENRE_CANCEL","GENRE_PICK, GENRE_CANCEL, MOD_PICK, MOD_CANCEL, MOD_KEY")
sub("settings.h","std::string genreChoice;","""std::string genreChoice;
        void openModChoices(const std::string&,const std::vector<std::string>&);
        void openModKey();
        bool modKeyStored = false;
        int modChoice = 0;
        bool modMenu = false;""")
sub("settings.h","ENTRY_BETA_PASS,","ENTRY_MOD_KEY, ENTRY_BETA_PASS,")
sub("settings.cpp",'void Settings::openGenres(','''void Settings::openModChoices(const std::string& title,const std::vector<std::string>& labels)
    {
        if(labels.empty())return;
        std::vector<std::pair<std::string,int>> choices;
        for(size_t i=1;i<labels.size();++i)choices.emplace_back(labels[i],0);
        openGenres(title,std::move(choices),0);
        genreChoices[0].first=labels[0];
        modMenu=true;
    }
    void Settings::openModKey()
    {
        open();
        startEntry(ENTRY_MOD_KEY,"Romhack Plaza API key","Type your private key",LIST,"");
        entryMax=1024;
        entryHelp="Create a key in Romhack Plaza Settings > API Keys with entries:read and entries:download. Press START to save. Never share this key.";
    }
    void Settings::openGenres(''')
sub("settings.cpp","genreTitle = title;","modMenu = false;\n\t\tgenreTitle = title;")
sub("settings.cpp","{ close(); return GENRE_CANCEL; }","{ const bool mods=modMenu; close(); return mods ? MOD_CANCEL : GENRE_CANCEL; }")
sub("settings.cpp","genreChoice = genreSel == 0",'''if (modMenu) { modChoice=genreSel; close(); return MOD_PICK; }
            genreChoice = genreSel == 0''')
sub("settings.cpp",'text("Genres", true, 22, 38, 28, p.ink);','text(modMenu ? "Game launch" : "Genres", true, 22, 38, 28, p.ink);')
sub("settings.cpp",'text(std::to_string(genreChoices[i].second),','if (!modMenu) text(std::to_string(genreChoices[i].second),')
sub("settings.cpp",'std::string shown = fitEnd(pw, true, 22, 480);','std::string shown = fitEnd(entry == ENTRY_MOD_KEY ? std::string(pw.size(),\'*\') : pw, true, 22, 480);')
sub("settings.cpp",'std::string t = fitEnd(pw, true, 24, room);','std::string t = fitEnd(entry == ENTRY_MOD_KEY ? std::string(pw.size(),\'*\') : pw, true, 24, room);')
sub("settings.cpp","case ENTRY_SEARCH:\n\t\t\tsearchText",'''case ENTRY_MOD_KEY:
            modKeyStored = modnative::saveKey(data + "/rom-mods",pw);
            pw.clear();
            close();
            return MOD_KEY;
        case ENTRY_SEARCH:
            searchText''')
for f in ("settings.cpp","main.cpp"):
    p=src/f
    p.write_text('#include "mod_native.h"\n'+p.read_text())
sub("main.cpp","auto applySettings = [&](Settings::Result r)",'''enum ModPhase { MOD_NONE, MOD_START, MOD_ENTRIES, MOD_FILES, MOD_INFO };
    ModPhase modPhase=MOD_NONE;
    std::string modRom,modTitle,modRoute,modLaunch;
    int modEntry=0;
    int modBypass=-1;
    std::string modBypassRom;
    std::vector<int> modEntries;
    std::vector<std::string> modFiles;
    std::shared_ptr<modnative::Task> modTask;
    const std::string modTool="/usr/libexec/banana/plaza/plaza_cli.py";
    const std::string modState=o.data+"/rom-mods";
    const auto modCmd="/usr/bin/python3 "+shellQuote(modTool)+" --state "+shellQuote(modState)+" ";
    auto resetMods=[&]{modPhase=MOD_NONE;modTask.reset();modRom.clear();modRoute.clear();};
    auto chooseMods=[&]{
        modPhase=MOD_START;
        settingsView.openModChoices(modTitle,{"Boot Normally","Search Mods","Enter Plaza API key"});
    };
    auto beginModRequest=[&](ModPhase phase,const std::string& query){
        modPhase=phase;
        modTask=modnative::request(modCmd+query+" 2>/dev/null");
        settingsView.openModChoices("Searching Romhack Plaza",{"Cancel"});
    };
    auto applySettings = [&](Settings::Result r)''')
sub("main.cpp","case Settings::SEARCH:\n\t\t{\n\t\t\t// the Search",'''case Settings::MOD_CANCEL: resetMods(); break;
        case Settings::MOD_KEY:
            if(modPhase!=MOD_NONE) {
                if(!settingsView.modKeyStored){
                    modPhase=MOD_INFO;
                    settingsView.openModChoices("Could not save the API key",{"Back"});
                }else chooseMods();
            }
            break;
        case Settings::MOD_PICK: {
            const int i=settingsView.modChoice;
            if(modTask || modPhase==MOD_INFO){if(modTask)resetMods();else chooseMods();break;}
            if(modPhase==MOD_START){
                if(i==0){
                    const auto rom=modRom;
                    resetMods();
                    if (launchPath(lib,rom)) {modBypass=lib.pendingLaunch();modBypassRom=rom;}
                }else if(i==1){
                    if(access((modState+"/plaza.key").c_str(),R_OK))settingsView.openModKey();
                    else beginModRequest(MOD_ENTRIES,"search "+shellQuote(modTitle)+" "+shellQuote(modRom));
                }else settingsView.openModKey();
            }else if(modPhase==MOD_ENTRIES){
                if(i==0)chooseMods();
                else if(size_t(i)<=modEntries.size()){
                    modEntry=modEntries[size_t(i-1)];
                    beginModRequest(MOD_FILES,"files "+shellQuote(modRom)+" "+std::to_string(modEntry));
                }
            }else if(modPhase==MOD_FILES){
                if(i==0)chooseMods();
                else if(size_t(i)<=modFiles.size()){
                    const auto rom=modRom;
                    const auto launch=modCmd+"launch "+shellQuote(rom)+" "+std::to_string(modEntry)+" "+
                        shellQuote(modFiles[size_t(i-1)])+" "+shellQuote(modRoute);
                    resetMods();
                    if (launchPath(lib,rom)) {modBypass=lib.pendingLaunch();modBypassRom=rom;modLaunch=launch;}
                }
            }
            break;
        }
        case Settings::SEARCH:
        {
            // the Search''')
sub("main.cpp",'const double letGo = nowMs();\n\t\tlogf("starting','if (!modLaunch.empty()) { cmd=std::move(modLaunch); modLaunch.clear(); }\n\t\tconst double letGo = nowMs();\n\t\tlogf("starting')
sub("main.cpp","while (!quit)\n\t{",'''while (!quit)
    {
        if(modTask){
            auto job=modTask;
            std::lock_guard<std::mutex> l(job->mutex);
            if(job->done){
                std::lock_guard<std::mutex> u(worker.uiLock);
                modTask.reset();
                const auto* results=job->json?job->json->get("rows"):nullptr;
                std::vector<std::string> labels{"Back"};
                modEntries.clear();
                modFiles.clear();
                if(results&&results->isArr()) for(const auto& row:results->arr){
                    if(!row||labels.size()>=17)continue;
                    if(modPhase==MOD_ENTRIES && row->isArr() && row->arr.size()==2){
                        const auto& n=row->arr[0];
                        const auto& name=row->arr[1];
                        if(n&&n->isNum()&&n->n>0&&n->n<=2147483647&&name&&name->isStr()){
                            modEntries.push_back(int(n->n));labels.push_back(name->s.substr(0,120));
                        }
                    }else if(modPhase==MOD_FILES&&row->isObj()){
                        auto id=row->str("uuid"), name=row->str("name");
                        if(id.size()==36&&!name.empty()){
                            modFiles.push_back(id); labels.push_back(name.substr(0,120));
                        }
                    }
                }
                const bool any=labels.size()>1;
                const std::string header=!job->ok ? "Check network and API key" :
                    !any ? "No verified compatible patches" : modPhase==MOD_ENTRIES ? "Choose a mod" : "Choose a patch file";
                if(!any)modPhase=MOD_INFO;
                settingsView.openModChoices(header,labels);
                dirty=true;
            }
        }
''')
sub("main.cpp","\t\t\trunGame(g);\n\t\t\tcontinue;",'''            const std::string path = lib.gameAt(g).path;
            const auto& id = lib.systemOf(g).id;
            const auto dot=path.rfind('.');
            std::string ext=dot==std::string::npos?"":path.substr(dot);
            std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return std::tolower(c);});
            if(g!=modBypass || path!=modBypassRom){
                modLaunch.clear();
                const bool bf=settings["ra_frontend"]=="bananafront";
                const auto raCore=modnative::cartridgeCore(id,ext,lib.systemOf(g).run,
                    settings["ra_frontend"],settings["core."+id]);
                const bool raReady=!raCore.empty()&&access(("/usr/lib/libretro/"+raCore+"_libretro.so").c_str(),R_OK)==0&&
                    access(bf?"/usr/bin/bananafront":"/usr/bin/retroarch",X_OK)==0&&
                    access(bf?"/usr/libexec/banana/run-mod-bananafront":"/usr/libexec/banana/run-mod-retroarch",X_OK)==0;
                if(access(modTool.c_str(),R_OK)==0 && (((id=="gba"&&ext==".gba") || (id=="nds"&&ext==".nds"))||raReady)){
                    std::lock_guard<std::mutex> lock(worker.uiLock);
                    modRom=path;modTitle=lib.gameAt(g).title;modRoute=raReady?(bf?"bf:":"ra:")+raCore:id;
                    ui->setLibrary(lib.currentShelf(),g);
                    chooseMods();dirty=true;continue;
                }
            }
            modBypass=-1;modBypassRom.clear();
            runGame(g);
            continue;''')
sub("main.cpp","int n = poll(fds, nf, timeout);","if (modTask && (timeout < 0 || timeout > 100)) timeout=100;\n\t\tint n = poll(fds, nf, timeout);")
