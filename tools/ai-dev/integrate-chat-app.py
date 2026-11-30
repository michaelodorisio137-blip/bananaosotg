#!/usr/bin/env python3
"""Native chat-only app using the existing API client; no build or device permissions."""
from pathlib import Path
import sys
root=Path(sys.argv[1]);ui=root/"ui/src"
def sub(name,a,b):
    p=ui/name;s=p.read_text()
    if b in s:return
    if s.count(a)!=1:raise SystemExit("Chat anchor mismatch: "+name+" "+repr(a[:100]))
    p.write_text(s.replace(a,b,1))
sub("settings.h","void openBshare();","void openBshare();\n        void openChat();")
sub("settings.h","SPEAKEREQ, ACHIEVEMENTS } page = LIST;","SPEAKEREQ, ACHIEVEMENTS, AZCHAT } page = LIST;")
sub("settings.h","ENTRY_BSHARE_MYPIN, ENTRY_SERVER } entry","ENTRY_BSHARE_MYPIN, ENTRY_SERVER, ENTRY_AZCHAT } entry")
sub("settings.h","void renderBshare();",'''void renderBshare();
        std::shared_ptr<void> azChatJob;
        std::string azChatHistory, azChatReply, azChatPrompt, azChatStatus;
        int azChatScroll=0;
        Result pressChat(Key k);
        void renderChat();
        bool pollChat();''')
sub("settings.cpp",'#include "settings.h"','#include "settings.h"\n#include "azeez_dev_client.h"')
sub("settings.cpp","if (page == BSHARE) return pressBshare(k);","if (page == AZCHAT) return pressChat(k);\n        if (page == BSHARE) return pressBshare(k);")
sub("settings.cpp","if (page == BSHARE) return touchBshare(cx, cy);",'''if (page == AZCHAT) {
            if (downY >= 418 && downY <= 478)
                return pressChat(downX<160?Key::B:downX<320?Key::A:downX<480?Key::X:Key::Y);
            return pressChat(cy<downY-35?Key::DOWN:cy>downY+35?Key::UP:Key::NONE);
        }
        if (page == BSHARE) return touchBshare(cx, cy);''')
sub("settings.cpp","if (page == BSHARE) { renderBshare(); return; }","if (page == AZCHAT) { renderChat(); return; }\n        if (page == BSHARE) { renderBshare(); return; }")
sub("settings.cpp","if (bs && page == BSHARE && updateBshare(t)) changed = true;","if (azChatJob && pollChat()) changed = true;\n        if (bs && page == BSHARE && updateBshare(t)) changed = true;")
sub("settings.cpp","int Settings::pageWake(double t) const\n\t{","int Settings::pageWake(double t) const\n\t{\n        if (azChatJob) return 100;")
sub("settings.cpp","entryMax = e == ENTRY_FOLDER","entryMax = e == ENTRY_AZCHAT ? 800 : e == ENTRY_FOLDER")
sub("settings.cpp","Settings::Result Settings::finishEntry()\n\t{\n\t\tswitch (entry)\n\t\t{",'''Settings::Result Settings::finishEntry()
    {
        switch (entry)
        {
        case ENTRY_AZCHAT:
            if(pw.empty()) { message="Enter a message first."; return MOVED; }
            if(azChatJob) { message="A response is already pending."; return MOVED; }
            azChatPrompt=pw;
            azChatJob=azdev::chat(pw,azChatHistory,false,true);
            azChatStatus="Waiting for reply...";
            azChatScroll=0; pw.clear(); page=AZCHAT; message.clear(); return MOVED;''')
sub("settings.cpp","void Settings::render()\n\t{",'''void Settings::openChat()
    {
        open(); page=AZCHAT; azChatScroll=0;
        if(azChatStatus.empty()) azChatStatus="Connect to Wi-Fi. An OpenAI API key is required.";
    }

    Settings::Result Settings::pressChat(Key k)
    {
        switch(k) {
        case Key::B: close(); return CLOSED;
        case Key::A: case Key::START:
            if(!azChatJob) startEntry(ENTRY_AZCHAT,"ChatGPT","Type your message",AZCHAT,"");
            return MOVED;
        case Key::X:
            if(!azChatJob) {azChatHistory.clear();azChatReply.clear();azChatPrompt.clear();azChatScroll=0;azChatStatus="New conversation started.";}
            return MOVED;
        case Key::Y: azChatScroll=0; return MOVED;
        case Key::UP: azChatScroll=std::max(0,azChatScroll-1);return MOVED;
        case Key::DOWN: azChatScroll=std::min(10000,azChatScroll+1);return MOVED;
        default:return NONE;
        }
    }

    bool Settings::pollChat()
    {
        auto r=std::static_pointer_cast<azdev::Result>(azChatJob);
        if(!r)return false;
        std::lock_guard<std::mutex> lock(r->lock);
        if(!r->done)return false;
        azChatReply=r->message; azChatStatus=r->ok?"Reply received":"Request failed";
        if(r->ok)azChatHistory=r->conversation;
        azChatScroll=10000;azChatJob.reset();return true;
    }

    void Settings::renderChat()
    {
        SPal p=pal(light);
        be->beginScreen(0);
        box("screen",false,0,0,640,480);
        box("hero",false,18,20,604,436);
        text("AZEEZOS  |  ChatGPT",true,24,30,35,p.accent);
        text(azChatStatus,true,17,30,71,p.muted);
        std::string body=azChatHistory.empty()?"":azChatHistory;
        if(azChatJob) body+="\nYou: "+azChatPrompt+"\nWaiting for reply...";
        else if(azChatStatus=="Request failed") body+="\nError: "+azChatReply;
        if(body.empty())body="A opens the keyboard. Ask a question or discuss your games and firmware.";
        std::vector<std::string> lines;
        std::istringstream in(body);std::string line;
        while(std::getline(in,line)){
            while(line.size()>55){
                size_t n=line.rfind(' ',55);
                if(n==std::string::npos||n==0){n=55;while(n>0&&(static_cast<unsigned char>(line[n])&0xc0)==0x80)--n;if(!n)n=55;}
                lines.push_back(line.substr(0,n));line.erase(0,n+(line[n]==' '?1:0));
            }
            lines.push_back(line);
        }
        int maxStart=std::max(0,int(lines.size())-13);
        int start=std::min(maxStart,std::max(0,azChatScroll)); azChatScroll=start;
        for(int i=start;i<int(lines.size())&&i<start+13;i++)
            textFit(lines[i],false,18,30,108+(i-start)*25,580,p.ink,false);
        text(std::to_string(start+1)+"/"+std::to_string(std::max(1,int(lines.size()))),true,15,30,435,p.muted);
        be->endScreen();
        be->beginScreen(1);
        box("screen",false,0,0,640,480);
        box("bubble",false,18,14,604,54);text("CHATGPT  /  AZEEZOS",true,24,30,28,p.accent);
        wrapped("API conversation. No automatic build, uploads or device observation. Internet access required.",20,30,100,580,5,p.ink);
        wrapped("A: type a message. Up/Down: scroll. X: new chat. B: exit.",20,30,250,580,4,p.muted);
        const char* labels[]={"Exit","Type","New chat","Top"};
        for(int i=0;i<4;i++){box("slot",false,8+i*160,425,150,48);text(labels[i],true,18,20+i*160,440,p.ink);}
        be->endScreen();
    }

    void Settings::render()
    {''')
sub("main.cpp",'if (page == "bshare") { st.openBshare(); return true; }','if (page == "azchat") { st.openChat(); return true; }\n    if (page == "bshare") { st.openBshare(); return true; }')
fs=root/"system/rootfs"
p=fs/"etc/banana/systems.conf";s=p.read_text()
if "[azchat]" not in s:p.write_text(s.rstrip()+'''
[azchat]
name = ChatGPT
maker = AzeezOS
folder = /usr/share/banana/apps/azchat
ext = app
run = banana:azchat
always = yes
''')
d=fs/"usr/share/banana/apps/azchat";d.mkdir(parents=True,exist_ok=True)
(d/"ChatGPT.app").touch()
print("Native ChatGPT API app integrated into shelf, touch keyboard and async UI.")
