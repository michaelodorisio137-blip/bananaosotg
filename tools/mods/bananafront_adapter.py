#!/usr/bin/env python3
"""Prepare an explicitly selected BananaFront route with isolated save and state directories."""
import sys
from pathlib import Path
from adapters import change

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
    s=change(s,'if [ -n "$BANANA_SYSTEM" ] && [ "${1#/}" = "$1" ]; then',
             'if [ -z "$mod_save" ] && [ -n "$BANANA_SYSTEM" ] && [ "${1#/}" = "$1" ]; then')
    s=change(s,'[ -x /usr/libexec/banana/saves-flat ] &&','[ -z "$mod_save" ] && [ -x /usr/libexec/banana/saves-flat ] &&')
    s=change(s,'if [ "$BANANA_SYSTEM" = gba ]; then','''if [ -n "$mod_save" ]; then
    set -- --save-dir "$mod_save" --states "$mod_save" "$@"
elif [ "$BANANA_SYSTEM" = gba ]; then''')
    s=change(s,'[ "$(ra_cfg savestate_auto_save)" = true ] &&','[ -z "$mod_save" ] && [ "$(ra_cfg savestate_auto_save)" = true ] &&')
    s=change(s,'if [ -f /run/banana/resume-once ] &&','if [ -z "$mod_save" ] && [ -f /run/banana/resume-once ] &&')
    s=change(s,'if [ -n "$u" ] &&','if [ -z "$mod_save" ] && [ -n "$u" ] &&')
    return change(s,'export BANANAFRONT_DATA=/data/bananafront','''if [ -n "$mod_save" ]; then
    unset BANANAFRONT_RA_USER BANANAFRONT_RA_PASSWORD BANANAFRONT_RA_TOKEN BANANAFRONT_RA_HARDCORE
fi
export BANANAFRONT_DATA=/data/bananafront''')

if __name__=="__main__":
    p=Path(sys.argv[1])
    p.write_text(apply(p.read_text()))
