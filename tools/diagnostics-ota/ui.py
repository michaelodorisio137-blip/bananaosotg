#!/usr/bin/env python3
"""Add a real, separate action to the native System > Updates page."""
from pathlib import Path
import sys

root = Path(sys.argv[1]) / "ui/src"
def once(s,a,b):
    if s.count(a) != 1:
        raise SystemExit(f"Expected one Updates anchor: {a[:100]!r} (found {s.count(a)})")
    return s.replace(a,b,1)

p=root/"settings.h";s=p.read_text()
s=once(s,"wifi::Job checkJob;","wifi::Job checkJob, diagnosticsJob;\n\t\tstd::string diagnosticsMessage;")
p.write_text(s)
p=root/"settings.cpp";s=p.read_text()
s=once(s,"changed |= checkDone();\n\t\tchanged |= betaDone();","""changed |= checkDone();
        changed |= betaDone();
        std::string diagOut;
        if (diagnosticsJob.take(diagOut)) {
            diagnosticsMessage = trim(diagOut);
            if (diagnosticsMessage.empty()) diagnosticsMessage = "Diagnostics service did not answer.";
            changed |= page == UPDATES;
        }""")
start=s.index("\t\tif (page == UPDATES)\n\t\t{\n\t\t\tif (downY")
end=s.index("\n\t\tif (inGroups)",start)
touch=once(s[start:end],"utop + r < 2 + (int)pkgs.size()","utop + r < 3 + (int)pkgs.size()")
s=s[:start]+touch+s[end:]
start=s.index("Settings::Result Settings::pressUpdates(Key k)")
end=s.index("// ---- the credits",start)
b=s[start:end]
b=once(b,"int n = 2 + (int)pkgs.size();","int n = 3 + (int)pkgs.size();")
b=once(b,"if (usel == 1) return pressBeta();","""if (usel == 1) return pressBeta();
            if (usel == 2) {
                if (diagnosticsJob.running()) return NONE;
                diagnosticsMessage.clear();
                diagnosticsJob.start("/usr/libexec/banana/mikeos-diagnostics send-now 2>/dev/null", sync);
                if (sync) {
                    std::string out;
                    if (diagnosticsJob.take(out)) diagnosticsMessage = trim(out);
                }
                return MOVED;
            }""")
for a,c in (("usel - 2","usel - 3"),("usel >= 2","usel >= 3"),("usel < 2","usel < 3"),
            ("1 + (int)pkgs.size()","2 + (int)pkgs.size()"),("utop + r < 2 + (int)pkgs.size()","utop + r < 3 + (int)pkgs.size()"),
            ("pkgs[i - 2]","pkgs[i - 3]"),("+ i - 2","+ i - 3")):
    b=b.replace(a,c)
b=once(b,'else if (pkgs.empty()) help =', '''else if (usel == 2)
        {
            if (diagnosticsJob.running()) help = "Preparing the selected diagnostic reports...";
            else if (!diagnosticsMessage.empty()) help = diagnosticsMessage;
            else help = "A sends queued emulator diagnostics to your private receiver. No ROMs, saves, BIOS files, game names, or raw logs are sent.";
        }
        else if (pkgs.empty()) help =''')
b=once(b,"const Pkg& k = pkgs[i - 3];","const Pkg& k = pkgs[i - 3];")
anchor='''			else
			{
				const Pkg& k = pkgs[i - 3];'''
b=once(b,anchor,'''            else if (i == 2)
            {
                name = "Send diagnostics";
                hot = diagnosticsJob.running();
                tag = hot ? "Preparing..." : "";
            }
'''+anchor)
b=once(b,'''			: armed == 1000 + usel - 3 ? "Confirm" : "Update";''','''            : usel == 2 ? (diagnosticsJob.running() ? "" : "Send")
			: armed == 1000 + usel - 3 ? "Confirm" : "Update";''')
b=once(b,'''38, 226, p.muted);''','''38, 290, p.muted);''')
s=s[:start]+b+s[end:]
p.write_text(s)
