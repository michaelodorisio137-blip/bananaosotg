from adapters import gba,nds
from pathlib import Path
import subprocess
import sys
import tempfile

with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    data=root/"data"
    save=data/"banana/rom-mods/saves"/("a"*40+"-1-1")
    save.mkdir(parents=True)
    for directory in ("saves/gba","saves/nds","states/nds","banana","bios"):
        (data/directory).mkdir(parents=True,exist_ok=True)
    original_gba=data/"saves/gba/Test.srm"
    original_nds=data/"saves/nds/Test.sav"
    original_gba.write_bytes(b"real-gba"); original_nds.write_bytes(b"real-ds")
    tools=root/"tools"
    tools.mkdir()
    def script(name,body):
        path=tools/name
        path.write_text("#!/bin/sh\n"+body+"\n")
        path.chmod(0o755)
    script("t2mgba", 'test "$2" = "'+str(save)+'/game.srm" && printf patched-gba > "$2"')
    script("bananads", 'test "$BANANADS_SAVE_DIR" = "'+str(save)+'" && test "$BANANADS_STATE_DIR" = "$BANANADS_SAVE_DIR" && printf patched-ds > "$BANANADS_SAVE_DIR/Test.sav"')
    for name in ("banana-perf","azeez-perf-snapshot","nds-buttons","nds-game-option","nds-game-shader"):
        script(name, "exit 0")
    script("nds-saves", f"touch '{root}/normal-sync-ran'")
    script("kv-env", "kv_export() { :; }")
    for kind,adapt,path in (("gba",gba,sys.argv[1]),("nds",nds,sys.argv[2])):
        rom=root/f"Test.{kind}"
        rom.write_bytes(b"synthetic ROM")
        source=adapt(Path(path).read_text()).replace("/data",str(data)).replace("/run/banana",str(root/"run"))
        for f in tools.iterdir():
            for prefix in ("/usr/libexec/banana/", "/usr/bin/"):
                source=source.replace(prefix+f.name,str(f))
        launcher=root/("launch-"+kind)
        launcher.write_text(source)
        subprocess.run(["sh",str(launcher),str(rom),"--isolated-mod-saves",str(save)],check=True,capture_output=True)
        bad=subprocess.run(["sh",str(launcher),str(rom),"--isolated-mod-saves",str(data/"saves")],capture_output=True)
        assert bad.returncode==2
    assert original_gba.read_bytes()==b"real-gba" and original_nds.read_bytes()==b"real-ds"
    assert (save/"game.srm").read_bytes()==b"patched-gba"
    assert (save/"Test.sav").read_bytes()==b"patched-ds"
    assert not (root/"normal-sync-ran").exists()
print("PASS: real GBA and melonDS launch shell routes isolate saves; reject arbitrary save paths")
