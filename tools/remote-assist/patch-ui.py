#!/usr/bin/env python3
"""Apply after wireless display feedback and phone entry changes."""
from pathlib import Path
import sys
p=Path(sys.argv[1])/'ui/src/settings.cpp';s=p.read_text()
def change(a,b):
 global s
 assert s.count(a)==1,(a,s.count(a))
 s=s.replace(a,b,1)
change('{ "net_share", "File sharing", "share" },','{ "net_share", "File sharing", "share" },\n                { "net_assist", "Remote assistance" },')
change('// the Bluetooth page (Network > Bluetooth)', '''if(access("/usr/bin/mikeos-assist", X_OK)==0) {
            const char* AS = "Remote assistance";
            add(W, "phone", AS, "Pair with Dawnie to share both screens, diagnostics and controller input. Connect uses an end-to-end encrypted third-party relay. Disconnect ends all access.", "", "net_assist", {}, {}, Item::PAGE);
            add(AS, "phone", "Connect", "Start a private encrypted assistance session. Send the one-time pairing code to Dawnie privately; no additional code while connected.", "", "assist_start", { "" }, { "" }, Item::ACTION);
            add(AS, "phone", "Status / pairing code", "Pairing code is private. It expires if not used; do not share publicly.", "", "assist_status", { "" }, { "" }, Item::ACTION);
            add(AS, "phone", "Disconnect", "Stop remote input and screen capture and revoke this session now.", "", "assist_stop", { "" }, { "" }, Item::ACTION);
        }
        // the Bluetooth page (Network > Bluetooth)''')
a='Settings::Result Settings::change(int dir)\n\t{\n\t\tItem& it = items[sel];'
change(a,a+'''
        if(dir>0 && (it.key=="assist_start" || it.key=="assist_stop" || it.key=="assist_status")) {
            armed=-1;
            if(it.key=="assist_start") {
                if(!wifiOn()) { message="Enable Wi-Fi first."; return MOVED; }
                if(access("/run/banana/mikeos-assist", F_OK)==0) { message="Already connecting or connected."; return MOVED; }
                spawn("/usr/libexec/banana/mikeos-assist-control","start");
                message="Starting private assistance.";
            } else if(it.key=="assist_stop") {
                spawn("/usr/libexec/banana/mikeos-assist-control","stop"); message="Disconnect requested.";
            } else { message.clear(); }
            return MOVED;
        }''')
a='items[i].key.compare(0,9,"cast_top_")==0'
change(a,a+' || items[i].key.compare(0,7,"assist_")==0')
a='else if (it.kind == Item::ACTION) v = armed == i ? "Press A again" : "";'
change(a,'''else if(it.key=="assist_status") {
                v=readLine("/run/banana/mikeos-assist/status");
                if(v.compare(0,9,"Connected")!=0) {
                    v=readLine("/run/banana/mikeos-assist/transport-status");
                    if(v.empty()) v=readLine("/run/banana/mikeos-assist-last");
                }
                if(v.empty()) v="Disconnected";
                nameValue=true;
            }
            '''+a)
a='if ((cur.key == "switch" || cur.key == "ra_reset" || cur.key.compare(0, 10, "nds-reset-") == 0) && !message.empty()) help = message;'
change(a,a+'''
        if(cur.section=="Remote assistance") {
            auto code=readLine("/run/banana/mikeos-assist/transport-code");
            if(!code.empty()) help="Private code: "+code+" | Send to Dawnie only.";
            else {
                auto live=readLine("/run/banana/mikeos-assist/status");
                if(live.compare(0,9,"Connected")!=0) {
                    live=readLine("/run/banana/mikeos-assist/transport-status");
                    if(live.empty()) live=readLine("/run/banana/mikeos-assist-last");
                }
                if(!live.empty()) help=live+" | "+help;
            }
        }''')
a='bool changed0 = false;'
change(a,a+'''
        if(page==LIST && !inGroups && sel>=0 && sel<(int)items.size() && items[sel].section=="Remote assistance") {
            static double assistPoll=0;
            static std::string previous;
            if(t>=assistPoll) {
                assistPoll=t+400;
                auto state=readLine("/run/banana/mikeos-assist/status")+"|"+readLine("/run/banana/mikeos-assist/transport-status")+"|"+readLine("/run/banana/mikeos-assist/transport-code")+"|"+readLine("/run/banana/mikeos-assist-last");
                if(state!=previous) { previous=state; message.clear(); changed0=true; }
            }
        }''')
a='int Settings::pageWake(double t) const\n\t{'
change(a,a+'''
        if(page==LIST && !inGroups && sel>=0 && sel<(int)items.size() && items[sel].section=="Remote assistance") return 400;
''')
p.write_text(s)
print("PASS: explicit connect, live one-time code, disconnect, session status")
