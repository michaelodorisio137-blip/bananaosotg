#!/usr/bin/env python3
"""Exact-source patch for approved RGDS optional feature retirement."""
from pathlib import Path
import hashlib
import sys
root=Path(sys.argv[1])
expected={
"main.cpp":"b0539122159dc73bc72b8c46fe2a0e1082c09b8b36938f1e48be9895d0e13aa9",
"library.cpp":"eac91847497ff978871db493d81fa5ce90f62d2818c79d91aa4209ac9a1c2d27",
"settings.cpp":"cac100f1c917b11edbf5fc00c2278f07c414f1f2deb5edb05ed04ebe5366c3d2",
"settings_bshare.cpp":"00abfc741c015a6a0189fc03cfc81d1432134a5982df4e608cb3e9ef97f921b1",
"settings_gamepanel.cpp":"9098cdd2634e667167751fed612f552bebb4515d9683a045188f2d3330c92f31",
"azeez_magazines.h":"3377567569b5645be7a357558b2c26cfab3964c8376a5fd6159b18dc3de3ded7",
}
buf={}
for name,h in expected.items():
    b=(root/name).read_bytes();assert hashlib.sha256(b).hexdigest()==h,name
    buf[name]=b.decode()
def sub(n,a,b):
    s=buf[n];assert s.count(a)==1,(n,a[:100],s.count(a));buf[n]=s.replace(a,b,1)
def cut(n,a,b,replacement=""):
    s=buf[n];assert s.count(a)==1 and s.count(b)==1,(n,a,b)
    i=s.index(a);j=s.index(b,i);buf[n]=s[:i]+replacement+s[j:]
sub("library.cpp",'id == "instagram") { cur = nullptr; continue; }',
    'id == "instagram" || id == "magazines" || id == "bshare" || id == "rocknixdsstore" ||\n                    id == "ourappstore" || id == "storeapps") { cur = nullptr; continue; }')
sub("main.cpp",'if (page == "bshare") { st.openBshare(); return true; }','if (page == "bshare") return false;')
sub("main.cpp",'\tif (settingsView.bshareReceiving()) Settings::bshareServe(true);\t// (Bshare\'s Receive on: seen from the start)','\t// Bshare retired: no background receiver is launched.')
sub("main.cpp",'\t\tif (bsNotice.check(now)) { logf("notice: %s", bsNotice.title.c_str()); dirty = true; }','\t\t// Bshare retired: no transfer notice polling.')
# No magazine/museum launch or reader opening in frontend.
cut("main.cpp",'\t\tstd::string magPath,magRom;','        int g = lib.pendingLaunch();','\t\t// Magazine and museum viewers retired.\n')
cut("main.cpp",'            if(lib.systemOf(g).id=="museum") {','            std::string page = internalPage(lib.systemOf(g));','            if(lib.systemOf(g).id=="museum" || lib.systemOf(g).id=="magazines") continue;\n')
# Remove all menu paths to the legacy DS engine and its per-game controls.
cut("settings.cpp",'\t\tadd(N, "nds", "Emulator",','\t\tif(access("/usr/bin/bananads-vulkan", X_OK)==0) {','\t\t// MichaelDS is the sole DS emulator.\n')
sub("settings.cpp",'\t\tadd(N, "nds", "SuperDrastic", "SuperDrastic\'s own settings: picture, speed, sound and its hotkeys.", "", "nds_superdrastic", {}, {}, Item::PAGE);\n','')
cut("settings.cpp",'\t\t// the SuperDrastic page (Nintendo DS > SuperDrastic):','\t\t// Other systems (RetroArch):')
sub("settings.cpp",'\t\t\t\t{ "nds_superdrastic", "SuperDrastic" },\n','')
sub("settings.cpp",'\t\t\t\t{ "hotkeys_sd", "SuperDrastic hotkeys" },\n','')
cut("settings.cpp", '\t\t\trows("SuperDrastic hotkeys", "nds", {','\t\t\trows("MichaelDS hotkeys", "nds", {')
sub("settings.cpp",'In a DS game, in both emulators, as Nintendo DS > Buttons has it now; that page gives it another job.','In a DS game, as Nintendo DS > Buttons has it now; that page gives it another job.')
sub("settings.cpp",'\t\t\t{ "SuperDrastic", { "Shader", "3D resolution", "CPU clock", "Frame pacing", "Threaded 3D", "Microphone", "Low latency (experimental)", "Hotkeys", "Reset buttons", "Reset DraStic" } },\n','')
sub("settings.cpp",'{ "Nintendo DS", { "Emulator", "Buttons", "SuperDrastic", "MichaelDS", "Quick resume", "DS language", "DS name" } }','{ "Nintendo DS", { "Buttons", "MichaelDS", "Quick resume", "DS language", "DS name" } }')
sub("settings.cpp",'else if (it.kind == Item::PAGE && (it.key == "nds_superdrastic" || it.key == "nds_bananads"))','else if (it.kind == Item::PAGE && it.key == "nds_bananads")')
sub("settings.cpp",'const Item* e = itemByKey("nds_emulator");\n\t\t\t\tif (e && e->at < (int)e->values.size() && "nds_" + e->values[e->at] == it.key) v = "In use";','v = "In use";')
sub("settings.cpp",'if (nds) pgRows = { PG_EMU, PG_3D, PG_MIC, PG_TIMING, PG_CPU };','if (nds) pgRows = { PG_MIC, PG_TIMING, PG_CPU };')
sub("settings.cpp",'\t\tstd::string cur = gameEmulator(romName);\n\t\tpgEmu = 0;\n\t\tfor (int i = 1; i < 3; i++) if (cur == GAME_EMUS[i]) pgEmu = i;','\t\tpgEmu = 0; // Ignore retired engine overrides, retain their on-card file.')
sub("settings.cpp",'\t\tif (gameEmulator(pgRom) != GAME_EMUS[pgEmu]) setGameEmulator(pgRom, GAME_EMUS[pgEmu]);\n','')
sub("settings.cpp",'\t\tput("nds-per-game-3d.conf", GAME_3D_VALUES[pg3d]);\n','')
sub("settings.cpp",'\t\tstd::string global = getConfValue(menu, "nds_emulator", getConfValue("/etc/banana/settings.conf", "nds_emulator", "bananads"));\n\t\tif (global != "bananads") global = "superdrastic";','\t\tconst std::string global = "bananads";')
sub("settings.cpp",'for (int r = PG_EMU; r <= PG_DELETE; r++) one(std::string("Game page > ") + PG[r], gameHelpOf(r));','for (int r = PG_EMU; r <= PG_DELETE; r++) if(r!=PG_EMU && r!=PG_3D) one(std::string("Game page > ") + PG[r], gameHelpOf(r));')
# Never start a transfer service or allocate a disabled view, even if old settings select it.
cut("settings_bshare.cpp",'\tvoid Settings::bshareServe(bool want)\n','\t// the files of a send,','\tvoid Settings::bshareServe(bool) {}\n\tbool Settings::bshareReceiving() const { return false; }\n\n')
cut("settings_bshare.cpp",'\tvoid Settings::openBshare()\n','\tvoid Settings::closeBshare()','\tvoid Settings::openBshare() {}\n\n')
cut("settings_gamepanel.cpp",'    void Settings::openMuseum(const std::string& manifest) {','    Settings::Result Settings::magazinePress(Key k) {','    void Settings::openMuseum(const std::string&) {}\n    void Settings::openMagazine(const std::string&) {}\n')
cut("settings_gamepanel.cpp",'    void Settings::openMagazineGrid(const std::vector<std::string>& paths,const std::vector<std::string>& titles){','    Settings::Result Settings::magazineGridPress(Key k){','    void Settings::openMagazineGrid(const std::vector<std::string>&,const std::vector<std::string>&) {}\n')
# Remove PDF worker, subprocess calls, image cache and cover generation; leave
# inactive legacy data structures so adjacent game panel code remains intact.
cut("azeez_magazines.h",'inline const char* pdfEnv(){','inline Guide read(const std::string& manifest) {','''struct PdfCache { std::atomic<unsigned> revision{0}; };
inline PdfCache& pdfCache(){static PdfCache c;return c;}
inline Guide readPdf(const std::string&){return {};}
inline bool pageReady(const std::string& manifest,size_t,const std::string& file){return !isPdf(manifest)&&regular(file,16*1024*1024);}
inline void prefetch(const std::string&,const std::vector<std::string>&,size_t){}
inline std::string coverPath(const std::string&){return "";}
inline bool coverReady(const std::string&,const std::string&){return false;}
''')
for n,s in buf.items():(root/n).write_text(s)
print("PASS exact UI retirement of stock shelves, PDF process/cache, Bshare background and legacy DS menus")
