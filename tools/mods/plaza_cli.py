#!/usr/bin/env python3
"""Romhack Plaza staging connector. Prints bounded rows only; never prints credentials."""
import argparse
import getpass
import json
from pathlib import Path
import sys
import warnings
from plaza import files, identity, matches, read_key, set_key
from launch import launch

def main(argv=None):
    parser=argparse.ArgumentParser()
    parser.add_argument("--state", required=True)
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
    run.add_argument("route",choices=["gba","nds"])
    args=parser.parse_args(argv)
    state=Path(args.state)
    key_path=state/"plaza.key"
    if args.action=="set-key":
        state.mkdir(mode=0o700,parents=True,exist_ok=True)
        with warnings.catch_warnings():
            warnings.simplefilter("error",getpass.GetPassWarning)
            value=getpass.getpass("Romhack Plaza API key: ").encode("ascii")
        set_key(key_path,value)
        return 0
    if args.action=="launch":
        routes={"gba":"/usr/libexec/banana/run-t2mgba","nds":"/usr/libexec/banana/run-bananads"}
        def invocation(exe, image, save):
            return [exe,str(image),"--isolated-mod-saves",str(save)]
        return launch(args.rom,"",lambda:read_key(key_path),args.entry,args.uuid,state,
                      "/run/banana",routes[args.route],invocation)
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
