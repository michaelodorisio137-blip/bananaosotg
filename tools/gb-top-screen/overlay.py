#!/usr/bin/env python3
"""Apply a GB/GBC-only top-panel overlay to the released combined RG DS rootfs."""
from pathlib import Path
import hashlib
import os
import re
import stat
import sys

LAUNCH_DIR = "usr/libexec/banana/"
FILES = {
    LAUNCH_DIR + "run-gameman",
    LAUNCH_DIR + "run-bananafront",
    LAUNCH_DIR + "run-retroarch",
    "usr/share/azeez-cart/cartridge.py",
}

def replace(text, anchor, replacement):
    if text.count(anchor) != 1:
        raise RuntimeError("GB top-screen patch mismatch: " + anchor)
    return text.replace(anchor, replacement, 1)

def transform(name, text):
    if name.endswith("/run-gameman"):
        return replace(text, "export SDL_VIDEODRIVER=kmsdrm\n", """# BananaSDL otherwise lists the RG DS bottom panel first.
export SDL_KMSDRM_FIRST="${BANANA_TOP:-DSI-2}"
export GAMEMAN_DISPLAY=0
export SDL_VIDEODRIVER=kmsdrm
""")
    if name.endswith("/run-bananafront"):
        return replace(text, 'MON=$(ra_cfg video_monitor_index)\n', """MON=$(ra_cfg video_monitor_index)
case "${BANANA_SYSTEM:-}" in gb|gbc) MON=2 ;; esac
""")
    if name.endswith("/run-retroarch"):
        # Leave a preselected DRM lease alone. GameMan menu entries don't
        # request one; normal fallback gets an isolated per-launch override.
        force = '''    AZ_GB_TOP=0
    AZ_GB_SAVED_MON=$MON
    case "${BANANA_SYSTEM:-}" in gb|gbc) AZ_GB_TOP=1; MON=2 ;; esac
'''
        text = replace(text, '    . /usr/libexec/banana/one-panel\n    case ${MON:-2}', force+'    . /usr/libexec/banana/one-panel\n    case ${MON:-2}')
        append = '    [ "$AZ_GB_TOP" = 0 ] || printf \'video_monitor_index = "2"\\n\' >> "$L"\n'
        text = replace(text, '    L=/run/banana/retroarch-stdin.cfg\n    printf \'stdin_cmd_enable = "true"\\n\' > $L\n',
                       '    L=/run/banana/retroarch-stdin.cfg\n    printf \'stdin_cmd_enable = "true"\\n\' > $L\n'+append)
        return replace(text, '    fix stdin_cmd_enable false\n    one_panel_restore',
                       '''    if [ "$AZ_GB_TOP" = 1 ]; then
        if [ -n "$AZ_GB_SAVED_MON" ]; then
            fix video_monitor_index "$AZ_GB_SAVED_MON"
        else
            fix_d="$fix_d/^video_monitor_index = /d;"
        fi
    fi
    fix stdin_cmd_enable false
    one_panel_restore''')
    return replace(text, '            env["SDL_VIDEODRIVER"]="kmsdrm"\n',
                   '''            env["SDL_VIDEODRIVER"]="kmsdrm"
            if not link and system in ("gb", "gbc"):
                env["SDL_KMSDRM_FIRST"] = env.get("BANANA_TOP") or "DSI-2"
                env["GAMEMAN_DISPLAY"] = "0"
''')

def manifest(root):
    result={}
    for path in root.rglob("*"):
        st=path.lstat()
        if path.is_symlink(): value=os.readlink(path)
        elif stat.S_ISREG(st.st_mode):
            with path.open("rb") as f: value=hashlib.file_digest(f,"sha256").digest()
        elif path.is_dir(): value=None
        else: value=st.st_rdev
        result[str(path.relative_to(root))]=(st.st_mode,st.st_uid,st.st_gid,value)
    return result

def verify(before, after):
    a,b=manifest(before),manifest(after)
    changed={name for name in a.keys() | b.keys() if a.get(name)!=b.get(name)}
    assert FILES <= changed <= FILES | {"etc/banana/version"}, changed
    for name in FILES:
        assert (after/name).read_text()==transform(name,(before/name).read_text()),name
    print("PASS: only the GB/GBC launch routes and OTA version changed")

def main(args):
    if len(args)==4 and args[1]=="--verify":
        verify(*map(Path,args[2:]))
    elif len(args)==2:
        root=Path(args[1])
        conf=(root/"etc/banana/systems.conf").read_text()
        for system in ("gb","gbc"):
            stanza=conf.split(f"[{system}]\n",1)[1].split("\n[",1)[0]
            assert re.search(r"(?m)^run = /usr/libexec/banana/run-gameman gambatte %ROM%$", stanza), system
        changes={}
        for name in FILES:
            path=root/name
            assert path.is_file() and not path.is_symlink(),name
            changes[path]=transform(name,path.read_text())
        for path,text in changes.items(): path.write_text(text)
    else:
        raise SystemExit("Usage: overlay.py ROOT | overlay.py --verify OLD_ROOT NEW_ROOT")

if __name__=="__main__":
    main(sys.argv)
