from pathlib import Path
import sys
ui=Path(sys.argv[1])
p=ui/'src/settings.cpp'
s=p.read_text()
old='''        const auto pairCode = cur.section=="Remote assistance" ? readLine("/run/banana/mikeos-assist/transport-code") : std::string();
        if (mikeos_pairing::paint(pairCode,44,208,[&](int x,int y,int w,int h,bool ink) {
            be->fill(std::round(X(x)),std::round(X(y)),std::round(X(w)),std::round(X(h)),Color::hex(ink?0xffffff:0x000000));
        })) {
            helpText("Private pairing code. Send to Dawnie only.", 274, HELP_BOTTOM, p.muted);
        }'''
new='''        // The bridge already atomically creates a private QR PNG with the same
        // 128-bit one-time code. Show it only while awaiting pairing, never
        // cache it in ordinary thumbnail storage or display a stale session.
        const std::string assistDir="/run/banana/mikeos-assist/";
        const auto pairCode = cur.section=="Remote assistance" &&
            readLine(assistDir+"transport-status")=="Waiting for private code"
            ? readLine(assistDir+"transport-code") : std::string();
        rnds::TexPtr pairQr;
        int qrModules=0;
        if (mikeos_pairing::valid(pairCode)) {
            struct stat qrStat{};
            const std::string qrPath=assistDir+"pair-qr.png";
            if (lstat(qrPath.c_str(),&qrStat)==0 && S_ISREG(qrStat.st_mode) &&
                qrStat.st_size>0 && qrStat.st_size<=8192 && (qrStat.st_mode&077)==0) {
                auto qr=rnds::decodeFile(qrPath);
                // The encoder uses four pixels per module, including the
                // four-module white quiet zone. Only integer module scaling.
                if (!qr.empty() && qr.w==qr.h && qr.w%4==0 &&
                    qr.w>=116 && qr.w<=148 &&
                    readLine(assistDir+"transport-code")==pairCode &&
                    readLine(assistDir+"transport-status")=="Waiting for private code") {
                    qrModules=qr.w/4;
                    pairQr=be->upload(qr,false);
                }
            }
        }
        const bool privateCodeReady = mikeos_pairing::valid(pairCode) &&
            readLine(assistDir+"transport-code")==pairCode &&
            readLine(assistDir+"transport-status")=="Waiting for private code";
        if (privateCodeReady && mikeos_pairing::paint(pairCode,44,pairQr?350:208,[&](int x,int y,int w,int h,bool ink) {
            be->fill(std::round(X(x)),std::round(X(y)),std::round(X(w)),std::round(X(h)),Color::hex(ink?0xffffff:0x000000));
        })) {
            if(pairQr) {
                const int k=std::max(1,int(std::floor(X(198)/qrModules)));
                const int w=k*qrModules;
                const int x=std::round(X(320))-w/2;
                const int y=std::round(X(242))-w/2;
                be->draw(pairQr,x,y,w,w,Color(1,1,1,1));
                helpText("Send a photo of this QR to Dawnie only.", 408, HELP_BOTTOM, p.muted);
            } else helpText("Private pairing code. Send to Dawnie only.", 274, HELP_BOTTOM, p.muted);
        }'''
assert s.count(old)==1
p.write_text(s.replace(old,new))
p=ui/'src/main.cpp'
s=p.read_text()
anchor='''        else if (op == "textureoptiontest" && getenv("MIKEOS_TEXTURE_UI_TEST"))'''
new='''        else if (op == "assistqrtest" && getenv("MIKEOS_ASSIST_QR_TEST"))
        {
            // Test-only entry to the actual Settings page and same renderer.
            settings.openSection("Remote assistance");
            settings.render();
            if(!save(0,o.headless+"assist-qr-top.png"))return 61;
            settings.press(Key::DOWN);
            settings.render();
            if(!save(0,o.headless+"assist-qr-status.png"))return 62;
        }
'''+anchor
assert s.count(anchor)==1
p.write_text(s.replace(anchor,new))
