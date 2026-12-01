#!/usr/bin/env python3
from pathlib import Path
import shutil,sys
root=Path(sys.argv[1]);src=Path(__file__).parent
for name in ("run-azdesktop","desktop-session"):
    p=root/"usr/libexec/banana"/name;shutil.copyfile(src/name,p);p.chmod(0o755)
conf=root/"etc/banana/systems.conf";s=conf.read_text()
for key,label in (("firefox","Firefox"),("archive","Internet Archive"),("files","Deep File Browser"),("editor","Text Editor"),("instagram","Instagram")):
    id="azdesktop_"+key
    if "["+id+"]" in s:raise SystemExit("Duplicate desktop entry: "+id)
    p=root/"usr/share/banana/apps"/id;p.mkdir(parents=True,exist_ok=True);(p/(label+".app")).touch()
    s+="\n["+id+"]\nname = "+label+"\nmaker = AzeezOS\nfolder = /usr/share/banana/apps/"+id+"\next = app\nrun = /usr/libexec/banana/run-azdesktop "+key+"\nperf = performance\nalways = yes\n"
conf.write_text(s)
