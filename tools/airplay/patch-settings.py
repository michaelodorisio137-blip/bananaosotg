#!/usr/bin/env python3
"""Add actual AirPlay controls to the exact currently shipped native Settings source."""
import pathlib,sys
root=pathlib.Path(sys.argv[1])
h=root/'src/settings.h'
p=root/'src/settings.cpp'
s=p.read_text()
def one(a,b):
    global s
    if s.count(a)!=1:raise SystemExit('unexpected Settings anchor '+repr(a))
    s=s.replace(a,b)
def many(a,b,n):
    global s
    if s.count(a)!=n:raise SystemExit('unexpected Settings multi anchor '+repr(a))
    s=s.replace(a,b)
hs=h.read_text()
assert hs.count('ENTRY_CAST_TOP_HOST } entry')==1
hs=hs.replace('ENTRY_CAST_TOP_HOST } entry','ENTRY_CAST_TOP_HOST, ENTRY_AIRPLAY_PIN } entry')
h.write_text(hs)
anchor='            const char* WC = "Wireless display";'
one(anchor,anchor+'''
            if(access("/usr/libexec/banana/airplay/control.py",X_OK)==0 && access("/usr/libexec/banana/airplay/doubletake",X_OK)==0 && access("/usr/libexec/banana/airplay/grab",X_OK)==0 && access("/usr/libexec/banana/airplay/display",X_OK)==0) {
                add(WC, "phone", "Scan for AirPlay TVs", "Scan your current Wi-Fi network for AirPlay televisions.", "", "airplay_scan", { "" }, { "" }, Item::ACTION);
                add(WC, "phone", "Select next AirPlay TV", "Cycle through discovered TVs. The selected name is shown in the status.", "", "airplay_next", { "" }, { "" }, Item::ACTION);
                add(WC, "phone", "Pair selected AirPlay TV", "Start pairing. Enter the code from your TV below if asked. Pairing lasts until reboot.", "", "airplay_pair", { "" }, { "" }, Item::ACTION);
                add(WC, "phone", "Enter AirPlay PIN", "Enter the numeric code from the selected television. It is not stored on the card.", "", "airplay_pin", { "" }, { "" }, Item::ACTION);
                add(WC, "phone", "Start AirPlay (60 FPS)", "Higher motion rate, when supported by the TV and handheld. Check status; use 30 FPS if slow. Bottom screen stays local.", "", "airplay_start60", { "" }, { "" }, Item::ACTION);
                add(WC, "phone", "Start AirPlay (30 FPS)", "Compatibility mode. Send top panel and speaker audio only. Pair first if the TV needs a code.", "", "airplay_start", { "" }, { "" }, Item::ACTION);
                add(WC, "phone", "Stop AirPlay", "Stop capture and disconnect the encrypted AirPlay session.", "", "airplay_stop", { "" }, { "" }, Item::ACTION);
                add(WC, "phone", "AirPlay status", "Current scan, pairing and streaming state.", "", "airplay_status", { "" }, { "" }, Item::ACTION);
            }''')
anchor='        if(dir>0) {\nif (it.key == "miracast_scan"'
one(anchor,'''        if(dir>0 && it.key.compare(0,8,"airplay_")==0) {
            armed=-1;
            auto st=readLine("/run/banana/mikeos-airplay/status");
            if(it.key=="airplay_status") {
                message=st.empty()?"Stopped":st;
            } else if(it.key=="airplay_pin") {
                if(st!="Enter the code displayed on your TV") { message="Start TV pairing first."; return MOVED; }
                startEntry(ENTRY_AIRPLAY_PIN,"Enter AirPlay PIN","Code from selected TV",LIST,"");
            } else {
                if(it.key!="airplay_stop" && !wifiOn()) { message="Enable Wi-Fi first."; return MOVED; }
                std::string action=it.key.substr(8);
                spawn("/usr/libexec/banana/airplay/control.py",action.c_str());
                message="Request sent; check AirPlay status.";
            }
            return MOVED;
        }
'''+anchor)
many("entry == ENTRY_MOD_KEY ? std::string(pw.size(),'*') : pw","(entry == ENTRY_MOD_KEY || entry == ENTRY_AIRPLAY_PIN) ? std::string(pw.size(),'*') : pw",2)
one('\t\tcase ENTRY_CAST_TOP_HOST:', '''        case ENTRY_AIRPLAY_PIN:
        {
            if(readLine("/run/banana/mikeos-airplay/status")!="Enter the code displayed on your TV") {
                pw.clear(); page=entryBack; message="Pairing is no longer waiting for a code."; return MOVED;
            }
            bool ok=pw.size()>=4 && pw.size()<=8;
            for(char c:pw) if(c<'0'||c>'9') ok=false;
            if(!ok) { message="Enter a 4–8 digit code from the TV."; return MOVED; }
            const char* path="/run/banana/mikeos-airplay/pair.pin";
            const char* temp="/run/banana/mikeos-airplay/pair.pin.new";
            int fd=::open(temp,O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW,0600);
            ok=fd>=0 && write(fd,pw.data(),pw.size())==(ssize_t)pw.size();
            if(fd>=0) ::close(fd);
            if(ok) ok=rename(temp,path)==0;
            if(!ok && fd>=0) unlink(temp);
            pw.clear();page=entryBack;
            message=ok?"Verifying TV pairing.":"Couldn't submit code (pairing may have ended).";
            return MOVED;
        }
'''+ '\t\tcase ENTRY_CAST_TOP_HOST:')
one('items[i].key.compare(0,9,"miracast_")==0 || items[i].key.compare(0,9,"cast_top_")==0','items[i].key.compare(0,8,"airplay_")==0 || items[i].key.compare(0,9,"miracast_")==0 || items[i].key.compare(0,9,"cast_top_")==0')
one('const bool mir=cur.key.compare(0,9,"miracast_")==0;', 'const bool air=cur.key.compare(0,8,"airplay_")==0;\n            const bool mir=cur.key.compare(0,9,"miracast_")==0;')
one('std::string live=readLine(mir?"/run/banana/miracast/status":"/run/banana/azeez-cast-top/status");','std::string live=readLine(air?"/run/banana/mikeos-airplay/status":mir?"/run/banana/miracast/status":"/run/banana/azeez-cast-top/status");')
one('help=help+" | "+(mir?"Miracast: ":"UDP: ")+live;', 'help=help+" | "+(air?"AirPlay: ":mir?"Miracast: ":"UDP: ")+live;')
one('else if (it.key=="miracast_status" || it.key=="cast_top_status") {','else if (it.key=="airplay_next") { v=readLine("/run/banana/mikeos-airplay/target"); if(v.empty()) v="None"; }\n            else if(it.key=="airplay_status") { v=readLine("/run/banana/mikeos-airplay/status"); if(v.empty())v="Stopped"; }\n            else if (it.key=="miracast_status" || it.key=="cast_top_status") {')
one('static std::string oldMir,oldUdp;', 'static std::string oldMir,oldUdp,oldAir;')
one('if(mir!=oldMir || udp!=oldUdp) { oldMir=mir; oldUdp=udp; message.clear(); changed0=true; }','auto air=readLine("/run/banana/mikeos-airplay/status");\n                if(mir!=oldMir || udp!=oldUdp || air!=oldAir) { oldMir=mir; oldUdp=udp; oldAir=air; message.clear(); changed0=true; }')
p.write_text(s)

# The existing headless frontend script mechanism exercises real settings navigation.
m=root/'src/main.cpp'
s=m.read_text()
one('        else if (op == "assistpairtest" && getenv("MIKEOS_ASSIST_PAIR_TEST"))', '''        else if(op=="airplaypintest" && getenv("MIKEOS_AIRPLAY_UI_TEST"))
        {
            settings.openSection("Wireless display");
            settings.press(Key::DOWN);settings.press(Key::DOWN);settings.press(Key::DOWN);
            settings.press(Key::A);
            if(!settings.typing())return 51;
            settings.typeText("1234");
        }
        else if(op=="airplaypinsubmit" && getenv("MIKEOS_AIRPLAY_UI_TEST"))
        {
            if(!settings.typing())return 52;
            settings.press(Key::START);
            if(settings.typing())return 53;
            logf("PASS real AirPlay PIN keyboard submitted");
        }
        else if (op == "assistpairtest" && getenv("MIKEOS_ASSIST_PAIR_TEST"))''')
m.write_text(s)
