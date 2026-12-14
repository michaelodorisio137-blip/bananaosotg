#!/usr/bin/env python3
"""Exercise the shipped launchers with host stubs, not physical DRM hardware."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile

root=Path(sys.argv[1])
launch=root/"usr/libexec/banana"
for name in ("run-gameman","run-retroarch","run-bananafront"):
    subprocess.run(["sh","-n",str(launch/name)],check=True)
compile((root/"usr/share/azeez-cart/cartridge.py").read_text(),"cartridge.py","exec")

with tempfile.TemporaryDirectory() as d:
    d=Path(d)
    (d/"data/banana").mkdir(parents=True)
    fallback=d/"fallback"
    engine=d/"gameman"
    engine.write_text('#!/bin/sh\nprintf "native:%s:%s:%s\\n" "$SDL_KMSDRM_FIRST" "$GAMEMAN_DISPLAY" "$2"\nexit "${TEST_EXIT:-0}"\n')
    fallback.write_text('#!/bin/sh\nprintf "legacy:%s:%s\\n" "$1" "$2"\n')
    perf=d/"perf"; perf.write_text("#!/bin/sh\n:")
    for file in (engine,fallback,perf): file.chmod(0o755)
    path=d/"launch"
    source=(launch/"run-gameman").read_text()
    source=source.replace("/usr/libexec/banana/run-retroarch",str(fallback))
    source=source.replace("/usr/bin/gameman",str(engine)).replace("/usr/bin/banana-perf",str(perf))
    source=source.replace("/data/",str(d/"data")+"/").replace("    sync\n","    :\n")
    path.write_text(source)
    log=d/"data/banana/launch-logs/gameman.log"
    for name,env in [("Original.gb",{}),("Color.GBC",{"BANANA_TOP":"DSI-1"})]:
        subprocess.run(["sh",str(path),"gambatte",name],env=dict(os.environ,**env),check=True)
        assert f'native:{env.get("BANANA_TOP","DSI-2")}:0:240' in log.read_text()
    for name,env in [("Compressed.zip",{}),("Failed.gbc",{"TEST_EXIT":"1"})]:
        task=subprocess.run(["sh",str(path),"gambatte",name],env=dict(os.environ,**env),check=True,capture_output=True,text=True)
        assert task.stdout.strip()==f"legacy:gambatte:{name}"
    (d/"data/banana/gameman.disable").touch()
    task=subprocess.run(["sh",str(path),"gambatte","Disabled.gb"],check=True,capture_output=True,text=True)
    assert task.stdout.strip()=="legacy:gambatte:Disabled.gb"

def evaluate(fragment, leading, trailing, **env):
    return subprocess.run(["sh","-ec",leading+"\n"+fragment+"\n"+trailing],
                          env=dict(os.environ,**env),check=True,capture_output=True,text=True).stdout.strip()

bf=(launch/"run-bananafront").read_text()
fragment=bf[bf.index("MON=$(ra_cfg video_monitor_index)"):bf.index("# commands on stdin here too",bf.index("MON=$(ra_cfg video_monitor_index)"))]
fragment=fragment.replace(". /usr/libexec/banana/one-panel",":")
ra=(launch/"run-retroarch").read_text()
config=ra[ra.index("    AZ_GB_TOP=0"):ra.index("    if [ -n \"$AZ_GPU_LOG\" ]; then",ra.index("    AZ_GB_TOP=0"))]
config=config.replace(". /usr/libexec/banana/one-panel",":")
config="\n".join(line for line in config.splitlines() if not any(t in line for t in ("FIFO=", "rm -f $FIFO", "L=/run/banana/")))
for system,panel,index in (("gb","top","2"),("gbc","top","2"),("gba","bottom",""),("nds","bottom","")):
    assert evaluate(fragment,'ra_cfg() { echo 1; }; one_panel_dark() { :; }', 'echo "$S"',BANANA_SYSTEM=system)==panel
    with tempfile.TemporaryDirectory() as t:
        cfg=str(Path(t)/"ra.cfg")
        out=evaluate(config,'MON=1; ONCE=0; GBASAVE=; L="$CFG"; one_panel_dark() { echo "$1"; }', 'cat "$CFG"', BANANA_SYSTEM=system,CFG=cfg)
        assert out.splitlines()[0]==panel
        assert (f'video_monitor_index = "{index}"' in Path(cfg).read_text())==bool(index)
print("PASS: shipped menu routes DMG/CGB and all legacy fallbacks top; GBA/DS route unchanged.")
