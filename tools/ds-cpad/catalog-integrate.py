#!/usr/bin/env python3
from pathlib import Path
import shutil,sys
root=Path(sys.argv[1])/"bananads/src"
shutil.copyfile(Path(__file__).with_name("catalog.h"),root/"az-cpad-catalog.h")
def rep(file,old,new):
 p=root/file
 s=p.read_text()
 assert s.count(old)==1,(file,old)
 p.write_text(s.replace(old,new,1))
rep("cheats.h","    int enabled() const;", """    int enabled() const;
    void load_analog(const std::string& rom, const std::string& dir);
    bool analog(int i) const {return i>=analog_start_;}
    int analog_start_=2147483647, analog_active_=-1;
    std::string analog_file_;
""")
rep("cheats.h","std::vector<melonDS::ARCode> list() const { return codes_; }", "std::vector<melonDS::ARCode> list() const;")
rep("cheats.cpp",'#include "cheats.h"','#include "cheats.h"\n#include "az-cpad-catalog.h"\n#include <cstdint>\n#include "az-cpad.h"')
rep("cheats.cpp","    codes_.clear();","    codes_.clear();\n    analog_file_.clear(); analog_start_=2147483647; analog_active_=-1;")
rep("cheats.cpp","int Cheats::enabled() const {",'''void Cheats::load_analog(const std::string& rom,const std::string& dir) {
    std::string key;
    auto found=azcatalog::load(rom,"/data/bananads/usrcheat-analog.dat",key);
    if(found.empty()) return;
    analog_file_=dir+"/cpad-"+key+".selection";
    std::string saved;
    std::ifstream state(analog_file_);
    std::getline(state,saved);
    analog_start_=count();
    for(auto& entry:found) {
        const bool enable=analog_active_<0 && entry.name==saved;
        if(enable) analog_active_=count();
        codes_.push_back({nullptr,std::move(entry.name),"Applies on next game launch",enable,std::move(entry.words)});
    }
}
std::vector<melonDS::ARCode> Cheats::list() const {
    auto out=codes_;
    for(int i=0;i<int(out.size());++i) {
        if(analog(i)) out[i].Enabled=i==analog_active_;
        else if(analog_active_>=0 && azcpad::detect(std::vector<melonDS::ARCode>{out[i]})!=azcpad::Off)
            out[i].Enabled=false;
    }
    return out;
}
int Cheats::enabled() const {''')
rep("cheats.cpp","    codes_[i].Enabled = on;",'''    if(analog(i)) {
        mkdir(analog_file_.substr(0,analog_file_.find_last_of('/')).c_str(),0755);
        const std::string tmp=analog_file_+".new";
        std::ofstream f(tmp);
        if(on) f<<codes_[i].Name<<'\\n';
        f.close();
        if(!f || rename(tmp.c_str(),analog_file_.c_str())!=0) return;
        for(int j=analog_start_;j<count();++j) codes_[j].Enabled=on && j==i;
        return;
    }
    codes_[i].Enabled = on;''')
rep("cheats.cpp","    for (const auto& c : codes_) {",'''    for(size_t i=0;i<codes_.size() && i<size_t(analog_start_);++i) {
        const auto& c=codes_[i];''')
rep("frontend_kms.cpp","    if (g_cheat_emu) g_cheat_emu->set_cheats(g_cheats.list());","    if (g_cheat_emu && !g_cheats.analog(i)) g_cheat_emu->set_cheats(g_cheats.list());")
rep("frontend_kms.cpp",'cfg.str("cheats.system_dir", "/usr/share/libretro/cheats/Nintendo - Nintendo DS")});','''cfg.str("cheats.system_dir", "/usr/share/libretro/cheats/Nintendo - Nintendo DS")});
        if(!emu.is_dsi()) g_cheats.load_analog(emu.rom_path(), cfg.str("cheats.dir", std::string(data && *data ? data : "/data/bananads") + "/cheats"));''')
