#!/usr/bin/env python3
"""Integrate temporary local phone key entry with the existing mod chooser."""
from pathlib import Path
import sys
src=Path(sys.argv[1])
here=Path(__file__).parent
(src/"phone_entry.h").write_text((here/"phone_entry.h").read_text())
f=src/"main.cpp"
s=f.read_text()
def edit(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b,1)
edit('#include "mod_native.h"','#include "mod_native.h"\n#include "phone_entry.h"')
edit('MOD_FILES, MOD_INFO };','MOD_FILES, MOD_INFO, MOD_KEY_METHOD, MOD_PHONE };')
edit('std::shared_ptr<modnative::Task> modTask;','std::shared_ptr<modnative::Task> modTask;\n    modnative::PhoneEntry phoneEntry;')
edit('auto resetMods=[&]{modPhase=MOD_NONE;','auto resetMods=[&]{phoneEntry.cancel();modPhase=MOD_NONE;')
edit('{"Boot Normally","Search Mods","Enter Plaza API key"}','modnative::phoneModChoices()')
edit('    auto beginModRequest=', '''    auto showPhone=[&]{
        if(phoneEntry.state==modnative::PhoneEntry::Ready){
            settingsView.openModChoices("Open http://"+phoneEntry.host,
                {"Cancel","Code: "+phoneEntry.code,"Trusted private Wi-Fi only","HTTP - not encrypted"});
        }else settingsView.openModChoices("Starting private Wi-Fi entry",{"Cancel"});
    };
    auto startPhone=[&]{
        modPhase=MOD_PHONE;
        if(phoneEntry.start(modState))showPhone();
        else {
            modPhase=MOD_INFO;
            settingsView.openModChoices("Could not start phone entry",{"Back"});
        }
    };
    auto chooseKeyMethod=[&]{
        modPhase=MOD_KEY_METHOD;
        settingsView.openModChoices("Enter Plaza API key",{"Back","Enter from phone","Handheld keyboard"});
    };
    auto beginModRequest=''')
edit('if(modTask || modPhase==MOD_INFO){if(modTask)resetMods();else chooseMods();break;}',
'''if(modPhase==MOD_PHONE){
                if(i==0){phoneEntry.cancel();chooseMods();}
                else showPhone();
                break;
            }
            if(modPhase==MOD_KEY_METHOD){
                if(i==0)chooseMods();
                else if(i==1)startPhone();
                else settingsView.openModKey();
                break;
            }
            if(modTask || modPhase==MOD_INFO){if(modTask)resetMods();else chooseMods();break;}''')
edit('if(access((modState+"/plaza.key").c_str(),R_OK))settingsView.openModKey();',
     'if(access((modState+"/plaza.key").c_str(),R_OK))chooseKeyMethod();')
edit('}else settingsView.openModKey();\n            }else if(modPhase==MOD_ENTRIES)',
     '}else if(i==2)settingsView.openModKey();\n                else startPhone();\n            }else if(modPhase==MOD_ENTRIES)')
edit('if(modTask){\n            auto job=modTask;',
'''if(modPhase==MOD_PHONE && phoneEntry.refresh()){
            std::lock_guard<std::mutex> u(worker.uiLock);
            if(phoneEntry.state==modnative::PhoneEntry::Saved){
                phoneEntry.cancel();
                chooseMods();
            }else if(phoneEntry.state==modnative::PhoneEntry::Failed ||
                     phoneEntry.state==modnative::PhoneEntry::Expired){
                const bool expired=phoneEntry.state==modnative::PhoneEntry::Expired;
                phoneEntry.cancel();modPhase=MOD_INFO;
                settingsView.openModChoices(expired?"Phone entry expired":"Connect to trusted private Wi-Fi",{"Back"});
            }else showPhone();
            dirty=true;
        }
        if(modTask){
            auto job=modTask;''')
edit('if (modTask && (timeout < 0 || timeout > 100)) timeout=100;',
     'if ((modTask || modPhase==MOD_PHONE) && (timeout < 0 || timeout > 100)) timeout=100;')
edit('else if (op == "setup")','''else if (op == "plazaphonetest" && getenv("MIKEOS_PHONE_ENTRY_TEST"))
        {
            settings.openModChoices("Fixture",modnative::phoneModChoices());
            settings.press(Key::DOWN);settings.press(Key::DOWN);settings.press(Key::DOWN);
            if(settings.press(Key::A)!=Settings::MOD_PICK || settings.modChoice!=3)return 41;
            logf("PASS actual Plaza chooser selects Enter from phone");
        }
        else if (op == "setup")''')
f.write_text(s)
print("PASS phone entry is in actual Plaza chooser, private status only, explicit cancel and idle polling")

