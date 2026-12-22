#!/usr/bin/env python3
"""Staged RetroArch-only mod route; alternate frontends are never silently used."""
from pathlib import Path
from adapters import change
import sys

def apply(s):
    flag='''mod_save=
if [ "$#" -eq 4 ] && [ "$3" = --isolated-mod-saves ]; then
    mod_save=$4
    name=${mod_save##*/}
    [ "$mod_save" = "/data/banana/rom-mods/saves/$name" ] || exit 2
    case "$name" in ""|.|..|*[!0-9a-fA-F-]*) exit 2 ;; esac
    [ -d "$mod_save" ] && [ ! -L "$mod_save" ] || exit 2
    [ "$(realpath "$mod_save")" = "$mod_save" ] || exit 2
    case "$BANANA_SYSTEM" in gb|gbc|nes|snes|megadrive|genesis|mastersystem|gamegear|ngp|ngpc|pce) ;; *) exit 2 ;; esac
fi
set -- "$1" "$2"
'''
    s=change(s,"#!/bin/sh\n","#!/bin/sh\n"+flag)
    board='case "$BANANA_SYSTEM:$AZ_GBA_GPU:$AZ_OTHER" in'
    shipped=board in s
    if shipped:
        s=change(s,board,'case "$mod_save:$BANANA_SYSTEM:$AZ_GBA_GPU:$AZ_OTHER" in\n[!:]*:*) ;;').replace('\nn64:*|psx:*|saturn:*|psp:*|virtualboy:*|:*|gba:1:*|*:*:1) ;;','\n:n64:*|:psx:*|:saturn:*|:psp:*|:virtualboy:*|::*|:gba:1:*|:*:*:1) ;;')
        marker='[ -f "$CORE" ] || { echo "no core $1" >&2; exit 1; }'
        s=change(s,marker,'[ -z "$mod_save" ] || CORE=/usr/lib/libretro/$1_libretro.so\n'+marker)
    else:
        s=change(s,"case $BANANA_SYSTEM in\nn64|psx|\"\") ;;","case \"$mod_save:$BANANA_SYSTEM\" in\n?*:*|:n64|:psx|:) ;;")
        s=change(s,'if [ -n "$BANANA_SYSTEM" ]; then','if [ -z "$mod_save" ] && [ -n "$BANANA_SYSTEM" ]; then')
    s=change(s,'[ -x /usr/libexec/banana/saves-flat ] &&','[ -z "$mod_save" ] && [ -x /usr/libexec/banana/saves-flat ] &&')
    s=change(s,'[ -f /run/banana/resume-once ] &&','[ -z "$mod_save" ] && [ -f /run/banana/resume-once ] &&')
    # Tail config is deliberate: previous option files must not win for mod sessions.
    anchor='    [ -n "$GBASAVE" ] && printf'
    if s.count(anchor)!=2:
        raise ValueError("missing pinned RA save config anchor")
    setup='''    if [ -n "$mod_save" ]; then
        printf 'cheevos_enable = "false"\\ncheevos_hardcore_mode_enable = "false"\\nconfig_save_on_exit = "false"\\nsavestate_auto_load = "false"\\nsavestate_auto_save = "false"\\n' >> "$L"
        mod_cfg="$RA$BA$RBA|$L"
    else
        mod_cfg="$L|$RA$BA$RBA"
    fi
'''
    s=s.replace(anchor,setup+anchor)
    launch_cfg='$L|$RA$RBA$BA|$AZ_FAST' if shipped else '$L|$RA$BA$RBA'
    if shipped:
        s=s.replace('$RA$BA$RBA|$L','$RA$RBA$BA|$AZ_FAST|$L').replace('$L|$RA$BA$RBA',launch_cfg)
    assert s.count('--appendconfig "'+launch_cfg+'"') in (2,3)
    s=s.replace('--appendconfig "'+launch_cfg+'"','--appendconfig "$mod_cfg"')
    assert s.count('-L "$CORE" "$2"') in (2,3)
    # Do not append any empty parameters in the normal route; expansion is
    # field-split only for the fixed opt names; validated save paths lack spaces.
    return s.replace('-L "$CORE" "$2"', '-L "$CORE" "$2" ${mod_save:+--save $mod_save --savestate $mod_save}')

if __name__=="__main__":
    p=Path(sys.argv[1])
    p.write_text(apply(p.read_text()))
