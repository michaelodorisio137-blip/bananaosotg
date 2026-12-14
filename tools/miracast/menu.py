#!/usr/bin/env python3
from pathlib import Path
import sys
p=Path(sys.argv[1])/'ui/src/settings.cpp'
s=p.read_text()
def replace(a,b):
    global s
    assert s.count(a)==1,(a,s.count(a))
    s=s.replace(a,b,1)
replace('const char* WC = "Wireless display";','''const char* WC = "Wireless display";
            if(access("/usr/libexec/banana/miracast-source", X_OK)==0) {
                add(WC, "phone", "Scan for Miracast TVs", "Open Screen Share on your TV. A twice scans for Wi-Fi Direct display receivers; check Miracast status.", "", "miracast_scan", { "" }, { "" }, Item::ACTION);
                add(WC, "phone", "Connect LG NANO75UPA", "A twice pairs with the detected LG NANO75UPA. Accept the TV's connection prompt. Top screen only; no IP address.", "", "miracast_connect", { "" }, { "" }, Item::ACTION);
                add(WC, "phone", "Disconnect Miracast", "A twice ends only the Wi-Fi Direct display session.", "", "miracast_stop", { "" }, { "" }, Item::ACTION);
                add(WC, "phone", "Miracast status", "A twice refreshes the discovery, connection and streaming status.", "", "miracast_status", { "" }, { "" }, Item::ACTION);
            }''')
replace('if (it.key == "cast_top_start" ||','''if (it.key == "miracast_scan" || it.key == "miracast_connect" || it.key == "miracast_stop" || it.key == "miracast_status") {
                armed=-1;
                if(it.key=="miracast_status") {
                    message=readLine("/run/banana/miracast/status");
                    if(message.empty()) message="Stopped";
                } else {
                    if(it.key!="miracast_stop" && !wifiOn()) { message="Enable Wi-Fi first."; return MOVED; }
                    spawn("/usr/libexec/banana/miracast-source", it.key=="miracast_scan"?"scan":it.key=="miracast_connect"?"connect":"stop");
                    message="Request sent; check Miracast status.";
                }
                return MOVED;
            }
            if (it.key == "cast_top_start" ||''')
p.write_text(s)
print("PASS: explicit LG Miracast discovery, pairing, disconnect and status menu")
