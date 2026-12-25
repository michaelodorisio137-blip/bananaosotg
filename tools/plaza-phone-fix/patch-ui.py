#!/usr/bin/env python3
import pathlib,sys
ui=pathlib.Path(sys.argv[1])/'src'
def replace(file,old,new):
 p=ui/file
 text=p.read_text()
 assert text.count(old)==1,(file,old,text.count(old))
 p.write_text(text.replace(old,new))
replace('mod_native.h','inline bool saveKey(const std::string& state,const std::string& key){','''// The RG DS data partition is normally exFAT (fmask/dmask=0000). Never
// write an API secret there if the filesystem cannot enforce owner-only mode.
// Existing owner-only POSIX stores remain usable. The runtime fallback is
// private and survives game exits, but not reboot; mod patches/saves stay on data.
inline bool privateKeyDir(const std::string& state){
    int fd=open(state.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0)return false;
    struct stat st{};
    bool ok=!fstat(fd,&st)&&st.st_uid==geteuid()&&!(st.st_mode&077);
    close(fd);return ok;
}
inline std::string keyState(const std::string& persistent,const std::string& fallback="/run/banana/plaza-private"){
    if((!mkdir(persistent.c_str(),0700)||errno==EEXIST)&&privateKeyDir(persistent))return persistent;
    if(mkdir(fallback.c_str(),0700)&&errno!=EEXIST)return fallback;
    return fallback; // both writers and readers separately validate privacy
}
inline bool keyAvailable(const std::string& state){
    if(!privateKeyDir(state))return false;
    struct stat st{};
    return !lstat((state+"/plaza.key").c_str(),&st)&&S_ISREG(st.st_mode)&&st.st_uid==geteuid()&&!(st.st_mode&077)&&st.st_size>0&&st.st_size<=1024;
}
inline bool saveKey(const std::string& state,const std::string& key){''')
replace('main.cpp','''    const std::string modState=o.data+"/rom-mods";
    const auto modCmd="/usr/bin/python3 "+shellQuote(modTool)+" --state "+shellQuote(modState)+" ";''','''    const std::string modState=o.data+"/rom-mods";
    const std::string modKeyState=modnative::keyState(modState);
    const auto modCmd="/usr/bin/python3 "+shellQuote(modTool)+" --state "+shellQuote(modState)+" --key-state "+shellQuote(modKeyState)+" ";''')
replace('main.cpp','phoneEntry.start(modState)','phoneEntry.start(modKeyState)')
replace('main.cpp','if(access((modState+"/plaza.key").c_str(),R_OK))chooseKeyMethod();','if(!modnative::keyAvailable(modKeyState))chooseKeyMethod();')
replace('settings.cpp','modnative::saveKey(data + "/rom-mods",pw)','modnative::saveKey(modnative::keyState(data + "/rom-mods"),pw)')
replace('settings.cpp','entryHelp="Create a key in Romhack Plaza Settings > API Keys with entries:read and entries:download. Press START to save. Never share this key.";','''entryHelp="Create a key in Romhack Plaza Settings > API Keys with entries:read and entries:download. Press START to save. Never share this key.";
        if(modnative::keyState(data+"/rom-mods")=="/run/banana/plaza-private")
            entryHelp+=" Private until reboot (shared-format storage).";''')
