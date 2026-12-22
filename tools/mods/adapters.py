#!/usr/bin/env python3
"""Generate opt-in native launch adapters; original launch paths are unchanged."""
from pathlib import Path
import sys

def change(text, anchor, replacement):
    if text.count(anchor)!=1:
        raise ValueError(f"launcher revision anchor missing: {anchor}")
    return text.replace(anchor,replacement)

def inject(text):
    flag='''mod_save=
if [ "$#" -eq 3 ] && [ "$2" = --isolated-mod-saves ]; then
    mod_save=$3
    case "$mod_save" in /data/banana/rom-mods/saves/*) ;; *) exit 2 ;; esac
    id=${mod_save##*/}
    [ "$mod_save" = "/data/banana/rom-mods/saves/$id" ] || exit 2
    case "$id" in ""|.|..|*[!0-9a-fA-F-]*) exit 2 ;; esac
    [ -d "$mod_save" ] && [ ! -L "$mod_save" ] || exit 2
    [ "$(realpath "$mod_save")" = "$mod_save" ] || exit 2
    set -- "$1"
fi
'''
    return change(text,"#!/bin/sh\n","#!/bin/sh\n"+flag)

def gba(text):
    text=inject(text)
    text=change(text,'if [ ! -f "$save" ]; then','''if [ -n "$mod_save" ]; then
    save="$mod_save/game.srm"
elif [ ! -f "$save" ]; then''')
    text=change(text,'if [ -n "$pinned_cheats" ]; then\n    T2MGBA_CHEAT_FILE=', '''if [ -n "$mod_save" ]; then
    T2MGBA_CHEAT_FILE="$mod_save/game.cht"
elif [ -n "$pinned_cheats" ]; then
    T2MGBA_CHEAT_FILE=''')
    return change(text,'if [ ! -e "$T2MGBA_CHEAT_FILE" ]; then','if [ -z "$mod_save" ] && [ ! -e "$T2MGBA_CHEAT_FILE" ]; then')

def nds(text):
    text=inject(text)
    text=change(text,'[ -f /run/banana/resume-once ] &&','[ -z "$mod_save" ] && [ -f /run/banana/resume-once ] &&')
    text=change(text,'/usr/libexec/banana/nds-saves "$1"', '''if [ -z "$mod_save" ]; then /usr/libexec/banana/nds-saves "$1"; fi''')
    text=change(text,'[ -f "/data/states/nds/$G.resume.mst" ] &&', '[ -z "$mod_save" ] && [ -f "/data/states/nds/$G.resume.mst" ] &&')
    return change(text,'exec /usr/bin/bananads "$ROM"', '''if [ -n "$mod_save" ]; then
    export BANANADS_SAVES="$mod_save" BANANADS_STATES="$mod_save"
    export BANANADS_SAVE_DIR="$mod_save" BANANADS_STATE_DIR="$mod_save"
    export BANANADS_RESUME_ON_START=off BANANADS_RESUME_ON_QUIT=off
    unset BANANADS_RA_USER BANANADS_RA_PASSWORD
fi
exec /usr/bin/bananads "$ROM"''')

if __name__=="__main__":
    kind,path=sys.argv[1:]
    p=Path(path)
    p.write_text({"gba":gba,"nds":nds}[kind](p.read_text()))
