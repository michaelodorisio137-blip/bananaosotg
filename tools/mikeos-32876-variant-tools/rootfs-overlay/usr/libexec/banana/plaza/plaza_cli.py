#!/usr/bin/env python3
"""Romhack Plaza staging connector. Prints bounded rows only; never prints credentials."""
import argparse
import getpass
import json
import os
import re
import stat
from pathlib import Path
import sys
import warnings
from plaza import files, identity, matches, read_key, set_key
from launch import launch

def main(argv=None):
    parser=argparse.ArgumentParser()
    parser.add_argument("--state", required=True)
    parser.add_argument("--key-state", help="Owner-only key directory, separate from shared mod data")
    sub=parser.add_subparsers(dest="action", required=True)
    sub.add_parser("set-key")
    search=sub.add_parser("search")
    search.add_argument("title")
    search.add_argument("rom")
    variants=sub.add_parser("files")
    variants.add_argument("rom")
    variants.add_argument("entry", type=int)
    run=sub.add_parser("launch")
    run.add_argument("rom")
    run.add_argument("entry",type=int)
    run.add_argument("uuid")
    run.add_argument("route")
    args=parser.parse_args(argv)
    state=Path(args.state)
    key_state=Path(args.key_state) if args.key_state else state
    key_path=key_state/"plaza.key"
    if args.action=="set-key":
        key_state.mkdir(mode=0o700,parents=True,exist_ok=True)
        st=key_state.lstat()
        if not stat.S_ISDIR(st.st_mode) or st.st_uid!=os.geteuid() or st.st_mode&0o077:
            raise ValueError("API key directory must be private")
        with warnings.catch_warnings():
            warnings.simplefilter("error",getpass.GetPassWarning)
            value=getpass.getpass("Romhack Plaza API key: ").encode("ascii")
        set_key(key_path,value)
        return 0
    st=key_state.lstat()
    if not stat.S_ISDIR(st.st_mode) or st.st_uid!=os.geteuid() or st.st_mode&0o077:
        raise ValueError("API key directory must be private")
    if args.action=="launch":
        routes={"gb":"/usr/libexec/banana/run-gameman","gbc":"/usr/libexec/banana/run-gameman","gba":"/usr/libexec/banana/run-t2mgba","nds":"/usr/libexec/banana/run-bananads"}
        core=""
        if args.route in routes:
            exe=routes[args.route]
            if args.route in {"gb","gbc"}:core="gambatte"
        elif re.fullmatch(r"(?:ra|bf):[a-z0-9_]{1,48}", args.route):
            core=args.route[3:]
            if not os.path.isfile("/usr/lib/libretro/"+core+"_libretro.so"):
                raise ValueError("Selected RetroArch core unavailable")
            exe=("/usr/libexec/banana/run-mod-bananafront" if args.route.startswith("bf:") else "/usr/libexec/banana/run-mod-retroarch")
        else:
            raise ValueError("Unsupported game patch launch route")
        def invocation(exe, image, save):
            return [exe,*([core] if core else []),str(image),"--isolated-mod-saves",str(save)]
        return launch(args.rom,"",lambda:read_key(key_path),args.entry,args.uuid,state,
                      "/run/banana",exe,invocation,profile=args.route)
    key=read_key(key_path)
    digest=identity(args.rom)
    rows=matches(key,args.title,digest) if args.action=="search" else files(key,args.entry,digest)
    print(json.dumps({"rows":rows}, ensure_ascii=True))
    return 0

if __name__=="__main__":
    try:
        sys.exit(main())
    except (ValueError, OSError, getpass.GetPassWarning):
        print("Romhack Plaza unavailable. Check connectivity, private API key (entries:read and entries:download), and ROM compatibility.",file=sys.stderr)
        sys.exit(1)
