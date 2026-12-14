#!/usr/bin/env python3
"""Use single-press actions and live status, not destructive-action confirmations."""
from pathlib import Path
import sys
r=Path(sys.argv[1]);p=r/'ui/src/settings.cpp';s=p.read_text()
def change(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b,1)
# Extract the actual callbacks from the old confirmation-only block.
a=s.index('if (it.key == "miracast_scan" ||')
b=s.index('if (it.key == "switch")',a)
callbacks=s[a:b]
assert 'cast_top_start' in callbacks and 'spawn(' in callbacks
s=s[:a]+s[b:]
# Dispatch directly before Item::ACTION confirmation logic.
anchor='Settings::Result Settings::change(int dir)\n\t{\n\t\tItem& it = items[sel];'
change(anchor,anchor+'\n        if(dir>0) {\n'+callbacks+'\n        }')
# Single tap activates these rows even when not already selected.
a='if (i != sel) { sel = i; armed = -1; return MOVED; }'
change(a,'''if (i != sel) {
                sel = i; armed = -1;
                if(items[i].kind==Item::ACTION && (items[i].key.compare(0,9,"miracast_")==0 || items[i].key.compare(0,9,"cast_top_")==0)) return change(1);
                return MOVED;
            }''')
# Action callbacks report immediate requests. Actual state is refreshed by the worker.
s=s.replace('A twice scans','A scans').replace('A twice pairs','A pairs').replace('A twice ends','A ends').replace('A twice refreshes','A refreshes').replace('A twice starts','A starts').replace('A twice stops','A stops')
# Show current backend status in the existing row, and full detail in help.
a='else if (it.kind == Item::ACTION) v = armed == i ? "Press A again" : "";'
change(a,'''else if (it.key=="miracast_status" || it.key=="cast_top_status") {
                v=readLine(it.key=="miracast_status"?"/run/banana/miracast/status":"/run/banana/azeez-cast-top/status");
                if(v.empty()) v="Stopped";
                nameValue=true;
            }
            else if (it.kind == Item::ACTION) v = armed == i ? "Press A again" : "";''')
a='if ((cur.key == "switch" || cur.key == "ra_reset" || cur.key.compare(0, 10, "nds-reset-") == 0) && !message.empty()) help = message;'
change(a,a+'''
        if(cur.section=="Wireless display") {
            const bool mir=cur.key.compare(0,9,"miracast_")==0;
            std::string live=readLine(mir?"/run/banana/miracast/status":"/run/banana/azeez-cast-top/status");
            if(live.empty()) live="Stopped";
            help=help+" | "+(mir?"Miracast: ":"UDP: ")+live;
            if(!message.empty()) help=message+" | "+help;
        }''')
# Poll status only while the wireless screen is visible; no blocking on a scan.
a='bool changed0 = false;'
change(a,a+'''
        if(page==LIST && !inGroups && sel>=0 && sel<(int)items.size() && items[sel].section=="Wireless display") {
            static double castPoll=0;
            static std::string oldMir,oldUdp;
            if(t>=castPoll) {
                castPoll=t+400;
                auto mir=readLine("/run/banana/miracast/status");
                auto udp=readLine("/run/banana/azeez-cast-top/status");
                if(mir!=oldMir || udp!=oldUdp) { oldMir=mir; oldUdp=udp; message.clear(); changed0=true; }
            }
        }''')
a='int Settings::pageWake(double t) const\n\t{'
change(a,a+'''
        if(page==LIST && !inGroups && sel>=0 && sel<(int)items.size() && items[sel].section=="Wireless display") return 400;
''')
p.write_text(s)
print("PASS: single activation, live status and full wireless action feedback")
