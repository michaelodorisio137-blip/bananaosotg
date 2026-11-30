#!/usr/bin/env python3
"""Archive downloader destination selector for AzeezOS.
All destinations are explicitly selected within mounted ROM roots.
"""
import configparser
import os
import re
from pathlib import Path

ROOTS = {"data": Path("/data/roms"), "usb": Path("/run/sd2/roms")}
SYSTEMS = Path("/run/banana/systems.conf")
FALLBACK = Path("/etc/banana/systems.conf")

def available():
    return {k: p for k,p in ROOTS.items()
            if p.is_dir() and (k != "usb" or os.path.ismount(p.parent))}

def parts(value):
    if not isinstance(value,str) or not value or len(value)>512:
        raise ValueError("Choose a ROM folder")
    result=value.split("/")
    for p in result:
        if p in ("",".","..") or p != p.strip() or p.endswith(".") or len(p.encode("utf-8"))>200 or re.search(r'[\\:*?"<>|\x00-\x1f\x7f]',p):
            raise ValueError("Invalid folder name")
    return result

def resolve(storage, folder, create=False):
    base=available().get(storage)
    if base is None:
        raise ValueError("Storage is not mounted")
    base=base.resolve(strict=True)
    components=parts(folder)
    cur=base
    for n in components:
        cur=cur/n
        if cur.is_symlink():
            raise ValueError("Symbolic link not allowed")
        if not cur.exists():
            if not create:
                raise ValueError("Folder does not exist")
            cur.mkdir()
        if not cur.is_dir() or not cur.resolve().is_relative_to(base):
            raise ValueError("Not a ROM folder")
    if not os.access(cur,os.W_OK):
        raise ValueError("ROM folder is read-only")
    return cur

def list_folders(storage, parent=""):
    base=available().get(storage)
    if base is None:
        raise ValueError("Storage is not mounted")
    here=resolve(storage,parent) if parent else base
    entries=[]
    for p in sorted(here.iterdir(),key=lambda p:p.name.casefold()):
        if p.is_dir() and not p.is_symlink() and not p.name.startswith("."):
            entries.append({"folder":str(p.relative_to(base)),"label":p.name})
    return entries

def systems(storage):
    base=available().get(storage)
    if base is None:
        raise ValueError("Storage is not mounted")
    conf=configparser.ConfigParser(interpolation=None,strict=False)
    conf.read(SYSTEMS if SYSTEMS.exists() else FALLBACK)
    out=[]
    for s in conf.sections():
        f=conf[s].get("folder",s).strip()
        try:parts(f)
        except ValueError:continue
        out.append({"folder":f,"label":conf[s].get("name",s),"exists":(base/f).is_dir()})
    return out

def choose(storage, folder, new_folder=None):
    """No implicit default. Create only on explicit user action, then return path."""
    if new_folder is not None:
        p=parts(new_folder)
        if len(p)!=1:raise ValueError("Enter one new folder name")
        folder=folder+"/"+p[0] if folder else p[0]
        return resolve(storage,folder,create=True)
    return resolve(storage,folder)
