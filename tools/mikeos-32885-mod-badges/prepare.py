import sys,shutil,re
from pathlib import Path
ui,board=map(Path,sys.argv[1:])
here=Path(__file__).resolve().parent
def replace(file,a,b):
    p=ui/file
    if not p.exists():p=board/file
    s=p.read_text()
    if s.count(a)!=1:raise RuntimeError((str(file),a,s.count(a)))
    p.write_text(s.replace(a,b,1))
def rep(f,a,b):replace(f,a,b)
shutil.copy(here/"mod-badges.h",ui/"src/mod-badges.h")
shutil.copy(here/"mod-status.py",board/"usr/libexec/banana/plaza/mod_status.py")
rep("src/library.h","void scan();","void scan();\n\t\tbool refreshModBadges();")
rep("src/library.h","std::set<std::string> hidden;","std::set<std::string> modBadges;\n\t\tstd::set<std::string> hidden;")
rep("src/library.cpp",'#include "library.h"','#include "library.h"\n#include "mod-badges.h"')
rep("src/library.cpp","\tvoid Library::scan()","\tbool Library::refreshModBadges(){auto next=modbadge::read(dataDir);if(next==modBadges)return false;modBadges=std::move(next);return true;}\n\tvoid Library::scan()")
rep("src/library.cpp","\t\tforgetIconNames();","\t\trefreshModBadges();\n\t\tforgetIconNames();")
rep("src/library.cpp","if (!systemOf(i).exts.empty()) r.playedJewel = g.plays > 0 ? 2 : 1;","if (!systemOf(i).exts.empty()) {r.playedJewel = g.plays > 0 ? 2 : 1; r.modJewel=modBadges.count(g.path)>0;}")
rep("rnds/RndsUI.h","int playedJewel = 0;","bool modJewel = false; // exact verified compatible mod\n\t\tint playedJewel = 0;")
rep("rnds/PlayedJewel.h","\t// 10-pixel jewel","\tinline void drawModJewel(Backend& b,float x,float y,float scale,float opacity=1){\n\t\tstatic constexpr const char* px[]={\"  oo  \",\" oHHo \",\"oHMMMo\",\"oMMMlo\",\" oLLo \",\"  oo  \"};\n\t\tfor(int r=0;r<6;r++)for(int c=0;c<6;c++){char p=px[r][c];if(p==\' \')continue;Color ink=Color::hex(p==\'o\'?0x173522:p==\'H\'?0xc9ff9c:p==\'M\'?0x23df55:0x108e37);ink.a=opacity;float x0=std::round(x+c*scale),y0=std::round(y+r*scale),x1=std::round(x+(c+1)*scale),y1=std::round(y+(r+1)*scale);if(x1>x0&&y1>y0)b.fill(x0,y0,x1-x0,y1-y0,ink);}\n\t}\n\t// 10-pixel jewel")
rep("src/layout.cpp",'if (f == "playedJewel")','if (f == "modJewel") { out = EV(g.modJewel?1.0:0.0); return true; }\n\t\t\tif (f == "playedJewel")')
rep("src/layout.cpp","\t\t\t\t\t\trnds::drawPlayedJewel(*m->be, (lx - 12 * f.k) * s,","\t\t\t\t\t{\n\t\t\t\t\t\tEV mod;\n\t\t\t\t\t\tif(c.sc->lookup(\"item.modJewel\",mod)&&mod.truthy())rnds::drawModJewel(*m->be,(lx-10*f.k)*s,(ly+L.st.font->normalLineHeight(L.st.size)/2+7*f.k)*s,f.k*s,f.opacity);\n\t\t\t\t\t\trnds::drawPlayedJewel(*m->be, (lx - 12 * f.k) * s,")
rep("src/layout.cpp","f.k * s, status.n == 2, f.opacity);","f.k * s, status.n == 2, f.opacity);\n\t\t\t\t\t}")
rep("rnds/RndsUI.cpp","drawPlayedJewel(*be, X(77), X(by + 9), X(1), game(ui->mGame).playedJewel == 2);","{drawPlayedJewel(*be, X(77), X(by + 9), X(1), game(ui->mGame).playedJewel == 2);\n\t\t\t\tif(game(ui->mGame).modJewel)drawModJewel(*be,X(89),X(by+11),X(1));}")
# Avoid any dependency on the downloader's row names or labels.
rep("src/settings.h","MOD_CANCEL, MOD_KEY","MOD_CANCEL, MOD_KEY, GAME_MODS")
rep("src/settings.h","PG_ACH, PG_TEST_SAVE","PG_ACH, PG_MODS, PG_TEST_SAVE")
rep("src/settings.cpp","if (deletableRom(path)) pgRows.push_back(PG_DELETE);","if (!path.empty() && !system.empty()) pgRows.insert(pgRows.begin()+(pgRows.empty()?0:1),PG_MODS);\n\t\tif (deletableRom(path)) pgRows.push_back(PG_DELETE);")
rep("src/settings.cpp","if (k == Key::A && row == PG_ART)","if (k == Key::A && row == PG_MODS) { close(); return GAME_MODS; }\n\t\t\tif (k == Key::A && row == PG_ART)")
rep("src/settings.cpp","pgRows[r] == PG_DELETE || pgRows[r] == PG_ACH","pgRows[r] == PG_DELETE || pgRows[r] == PG_MODS || pgRows[r] == PG_ACH")
rep("src/settings.cpp",": row == PG_DELETE ? (!message.empty()",": row == PG_MODS ? \"Search verified compatible mods or enter the Plaza API key. Normal game launch never opens this page.\"\n\t\t\t\t: row == PG_DELETE ? (!message.empty()")
rep("src/settings.cpp",': r == PG_DELETE ? "Delete game..."',': r == PG_MODS ? "Mods" : r == PG_DELETE ? "Delete game..."')
rep("src/settings.cpp",": r == PG_NAME ? nameValue",': r == PG_MODS ? "Browse" : r == PG_NAME ? nameValue')
rep("src/settings.cpp",': row == PG_DELETE ? "Delete this game"',': row == PG_MODS ? "Mods for this game" : row == PG_DELETE ? "Delete this game"')
rep("src/settings.cpp","bool typed = pgRows[r] == PG_NAME","bool typed = pgRows[r] == PG_MODS || pgRows[r] == PG_NAME")
rep("src/settings.cpp",': row == PG_ART ? "Find"',': row == PG_MODS ? "Browse" : row == PG_ART ? "Find"')
# Actual A never invokes chooser; only explicit X/Mods does. Preserve one-shot
# downloaded-save/viewport paths even if the downloader was applied first.
f=ui/"src/main.cpp";s=f.read_text()
start=s.index("            else if(g!=modBypass || path!=modBypassRom){")
end=s.index("            modBypass=-1;modBypassRom.clear();",start)
old=s[start:end]
route=old[old.index("                const bool bf="):old.index("                    std::lock_guard<std::mutex> lock(worker.uiLock);")]
route=route.replace("settings[","settings[") # executed under existing UI lock
route=route.replace("if(access(modTool.c_str(),R_OK)==0 &&", "if(access(modTool.c_str(),R_OK)==0 &&")
case="""        case Settings::GAME_MODS: {
            const int g=ui->gameIndex();
            if(g<0||g>=lib.gameCount())break;
            if(lib.shelf(lib.currentShelf()).viewportTest||lib.shelf(lib.currentShelf()).colorHacks){
                modPhase=MOD_INFO; settingsView.openModChoices("Open Mods from the normal game list",{"Back"});break;
            }
            const auto path=lib.gameAt(g).path; const auto& id=lib.systemOf(g).id;
            const auto dot=path.rfind('.');
            std::string ext=dot==std::string::npos?"":path.substr(dot);
            std::transform(ext.begin(),ext.end(),ext.begin(),[](unsigned char c){return std::tolower(c);});
            resetMods(); modLaunch.clear(); modBypass=-1; modBypassRom.clear();
"""+route+"""                    modRom=path;modTitle=lib.gameAt(g).title;modRoute=nativeHandheld?id:raReady?(bf?"bf:":"ra:")+raCore:id;
                    chooseMods();
                }else{
                    modPhase=MOD_INFO;
                    settingsView.openModChoices("No supported mod route for this ROM",{"Back"});
                }
            break;
        }
"""
s=s[:start]+"            else if(g!=modBypass || path!=modBypassRom)modLaunch.clear();\n"+s[end:]
anchor="\t\tcase Settings::MOD_CANCEL: resetMods(); break;"
assert s.count(anchor)==1
s=s.replace(anchor,case+anchor)
# Avoid unsupported info Back showing a chooser without ROM.
s=s.replace("if(modTask)resetMods();else chooseMods();break;","if(modTask||modRom.empty())resetMods();else chooseMods();break;")
s=s.replace("if(colorSync.reap())colorSync.due=nowMs()+30*60*1000;","if(colorSync.reap()){colorSync.due=nowMs()+30*60*1000;std::lock_guard<std::mutex> lock(worker.uiLock);if(lib.refreshModBadges()){ui->dataChanged();dirty=true;}}")
s=s.replace("                modTask.reset();\n                const auto* results=", "                modTask.reset();\n                if(lib.refreshModBadges())ui->dataChanged();\n                const auto* results=")
# headless follows the same game X settings transition, without invoking live API.
head="                if (r == Settings::GENRE_PICK || r == Settings::GENRE_CANCEL)"
# original uses tabs in source, locate substring independent whitespace
match="if (r == Settings::GENRE_PICK || r == Settings::GENRE_CANCEL) genreResult(settings, lib, ui, r == Settings::GENRE_CANCEL);"
assert s.count(match)==1
s=s.replace(match,"if(r==Settings::GAME_MODS){settings.openModChoices(lib.gameAt(ui.gameIndex()).title,modnative::phoneModChoices());logf(\"explicit Mods opened\");}\n                "+match)
f.write_text(s)
# Exact Plaza file listings; title-only search hits never claim a mod.
p="usr/libexec/banana/plaza/plaza_cli.py"
rep(p,"from launch import launch","from launch import launch\nfrom mod_status import stamp,record")
rep(p,"    digest=identity(args.rom)","    before=stamp(args.rom)\n    digest=identity(args.rom)")
rep(p,'    print(json.dumps({"rows":rows}, ensure_ascii=True))','    if args.action=="files" and rows or args.action=="search" and not rows:\n        record(state.parent/"mod-badges",args.rom,before,digest,"plaza",bool(rows))\n    print(json.dumps({"rows":rows}, ensure_ascii=True))')
# Color catalog's preexisting exact source hash verification; write only after match,
# and retain badge for exact generated target identity after verified install.
p="usr/libexec/banana/color_hacks.py"
rep(p,"def known_target_exists(root,row):","def known_target_exists(root,row,state=None):")
rep(p,'            data=read_rom(path,member)\n            if len(data)==size and crc(data)==row["target_crc32"] and sha256(data)==expected:return True','            before=badge_stamp(path)\n            data=read_rom(path,member)\n            if len(data)==size and crc(data)==row["target_crc32"] and sha256(data)==expected:\n                if state is not None:badge_record(state.parent/"mod-badges",path,before,sha1(data),"color-target")\n                return True')
rep(p,"if known_target_exists(root,row):","if known_target_exists(root,row,state):")
rep(p,"def scan(catalog,roots,state,dry_run=False,fetch=cached_download):","from plaza.mod_status import stamp as badge_stamp, record as badge_record\ndef scan(catalog,roots,state,dry_run=False,fetch=cached_download):")
rep(p,"                src=read_rom(path,member)","                badge_before=badge_stamp(path)\n                src=read_rom(path,member)")
rep(p,'                    if crc(src)!=row["source_crc32"]: continue','                    if crc(src)!=row["source_crc32"]: continue\n                    badge_record(state.parent/"mod-badges",path,badge_before,row["source_sha1"],"color-source")')
rep(p,"                    created=install_new(target,output)","                    created=install_new(target,output)\n                    # install_new verifies atomic output; recheck actual bytes before labeling.\n                    target_stamp=badge_stamp(target)\n                    if read_bounded(target,MAX_ROM)==output:badge_record(state.parent/\"mod-badges\",target,target_stamp,sha1(output),\"color-target\")")
