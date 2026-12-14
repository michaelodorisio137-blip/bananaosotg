#!/usr/bin/env python3
from pathlib import Path
import sys
r=Path(sys.argv[1])
def edit(p,a,b):
    p=r/p;s=p.read_text()
    assert s.count(a)==1,(p,a,s.count(a))
    p.write_text(s.replace(a,b,1))
p='ui/src/settings.cpp'
h=r/'ui/src/settings.h';s=h.read_text()
import re
s,n=re.subn(r'(enum Entry\s*\{[^}]+)(\}\s*entry\s*=)',lambda m:m.group(1).rstrip()+', ENTRY_CAST_TOP_HOST '+m.group(2),s,count=1)
assert n==1, "Entry enum missing"
h.write_text(s)
edit(p,'{ "net_share", "File sharing", "share" },','{ "net_share", "File sharing", "share" },\n                { "net_cast_top", "Wireless display" },')
edit(p,'// the Bluetooth page (Network > Bluetooth)','''if(access("/usr/bin/azeez-cast", X_OK)==0) {
            add(W, "phone", "Wireless display", "Mirror the physical top screen only over a trusted Wi-Fi network. Bottom touchscreen remains local.", "", "net_cast_top", {}, {}, Item::PAGE);
            const char* WC = "Wireless display";
            add(WC, "phone", "Receiver IP address", "Enter the IPv4 address of the television or computer running a UDP video receiver on port 5000.", "", "cast_top_address", {}, {}, Item::PAGE);
            add(WC, "phone", "Output resolution", "Top panel only; native aspect ratio preserved.", menu, "cast_top_height", { "480p", "720p", "1080p" }, { "480", "720", "1080" });
            items.back().def = "480";
            add(WC, "phone", "Video encoder", "Hardware preferred. Software fallback can reduce gameplay performance.", menu, "cast_top_encoder", { "Auto", "Hardware only", "Software" }, { "auto", "hardware", "software" });
            items.back().def = "auto";
            add(WC, "phone", "Rotation", "Rotate the top panel's captured image if needed.", menu, "cast_top_rotation", { "0 degrees", "90 degrees", "180 degrees", "270 degrees" }, { "0", "90", "180", "270" });
            items.back().def = "0";
            add(WC, "phone", "Start casting", "A twice starts the top-screen stream. Receiver: VLC udp://@:5000. Unencrypted video, trusted LAN only.", "", "cast_top_start", { "" }, { "" }, Item::ACTION);
            add(WC, "phone", "Stop casting", "A twice stops all capture and encoding; leaves both local panels unchanged.", "", "cast_top_stop", { "" }, { "" }, Item::ACTION);
            add(WC, "phone", "Status", "Capture/encoder status. A twice refreshes status; see banana/logs/wireless-display.log for diagnostics.", "", "cast_top_status", { "" }, { "" }, Item::ACTION);
        }
        // the Bluetooth page (Network > Bluetooth)''')
edit(p,'if (it.key == "share_account") { startEntry','''if (it.key == "cast_top_address") { startEntry(ENTRY_CAST_TOP_HOST, "Wireless display", "Receiver IPv4 address", LIST, getConfValue(data + "/settings.conf", "cast_top_host", "")); return MOVED; }
            if (it.key == "share_account") { startEntry''')
edit(p,'if (it.key == "switch")\n','''if (it.key == "cast_top_start" || it.key == "cast_top_stop" || it.key == "cast_top_status") {
                armed = -1;
                if (it.key == "cast_top_status") {
                    message = readLine("/run/banana/azeez-cast-top/status");
                    if (message.empty()) message = "Stopped";
                } else {
                    if (it.key == "cast_top_start" && !wifiOn()) { message = "Enable Wi-Fi first."; return MOVED; }
                    spawn("/usr/libexec/banana/cast-top", it.key == "cast_top_start" ? "start" : "stop");
                    message = it.key == "cast_top_start" ? "Start requested; check Status." : "Stop requested; check Status.";
                }
                return MOVED;
            }
            if (it.key == "switch")
''')
edit(p,'else if (it.kind == Item::PAGE && it.key == "share_account")','''else if (it.kind == Item::PAGE && it.key == "cast_top_address") {
                v = getConfValue(data + "/settings.conf", "cast_top_host", "Not set");
                if(v.empty()) v = "Not set";
            }
            else if (it.kind == Item::PAGE && it.key == "share_account")''')
edit(p,'case ENTRY_DS_NAME:\n','''case ENTRY_CAST_TOP_HOST:
        {
            std::string host = trim(pw);
            int parts=0, octet=0, digits=0;
            bool valid=!host.empty();
            for(char c:host+".") {
                if(c>='0'&&c<='9') {
                    if(++digits>3) { valid=false; break; }
                    octet=octet*10+c-'0';
                } else if(c=='.' && digits && octet<=255) {
                    ++parts; digits=0; octet=0;
                } else { valid=false; break; }
            }
            if(!valid || parts!=4) { message="Enter four IPv4 numbers from 0 to 255."; return MOVED; }
            setConfValue(data + "/settings.conf", "cast_top_host", host);
            pw.clear(); page=entryBack; message.clear(); return CHANGED;
        }
        case ENTRY_DS_NAME:
''')
edit(p,': entry == ENTRY_DS_NAME ? "A types',': entry == ENTRY_CAST_TOP_HOST ? "Enter the receiver IPv4 address. START saves it. The stream is sent to UDP port 5000."\n            : entry == ENTRY_DS_NAME ? "A types')
print("PASS: wireless display menu, top-only controller, receiver keyboard and status action")
