#!/usr/bin/env python3
"""Private, checksum-gated graphics patch installer. Never downloads ROMs."""
import argparse
import ctypes
import errno
import fcntl
import hashlib
import io
import json
import os
from pathlib import Path
import re
import resource
import shutil
import subprocess
import stat
import struct
import signal
import time
import tempfile
import urllib.parse
import urllib.request
import zipfile
import zlib

SYSTEMS = {"gb", "gbc", "gba"}
MAX_ROM = 32 * 1024 * 1024
MAX_DOWNLOAD = 8 * 1024 * 1024
MAX_CACHE = 64 * 1024 * 1024
ALLOWED_HOSTS = {
    "www.marcrobledo.com", "marcrobledo.com",
    "raw.githubusercontent.com", "github.com", "objects.githubusercontent.com",
    "release-assets.githubusercontent.com", "user-images.githubusercontent.com",
}
HEX = re.compile(r"^[0-9a-f]+$")

def sha1(data):
    return hashlib.sha1(data).hexdigest()

def sha256(data):
    return hashlib.sha256(data).hexdigest()

def crc(data):
    return f"{zlib.crc32(data):08x}"

def checked_hex(value, length):
    return isinstance(value, str) and len(value) == length and HEX.fullmatch(value)

def load_catalog(path):
    with open(path, encoding="utf-8") as f:
        c = json.load(f)
    if c.get("schema") != 1 or not isinstance(c.get("verified"), list):
        raise ValueError("bad catalog schema")
    for row in c["verified"]:
        for key, length in (("source_sha1",40), ("source_crc32",8), ("patch_sha256",64), ("target_crc32",8)):
            if not checked_hex(row.get(key), length):
                raise ValueError(f"missing pinned {key}")
        if "archive_sha256" in row and not checked_hex(row["archive_sha256"],64):
            raise ValueError("missing pinned archive hash")
        if "target_sha256" in row and not checked_hex(row["target_sha256"],64):
            raise ValueError("missing pinned output hash")
        if not (row["source_system"] in SYSTEMS and row["output_system"] in SYSTEMS and row["format"] in ("ips","bps") and 0 < row["source_size"] <= MAX_ROM):
            raise ValueError("invalid platform, patch type or ROM size")
        if row["format"] == "ips" and "target_sha256" not in row:
            raise ValueError("IPS requires exact expected output hash")
        if row.get("member") and "archive_sha256" not in row:
            raise ValueError("ZIP requires pinned archive hash")
        check_url(row["url"])
        if not isinstance(row.get("title"),str) or not isinstance(row.get("source_name"), str):
            raise ValueError("invalid catalog name")
    return c

def check_url(url):
    parsed = urllib.parse.urlsplit(url)
    if parsed.scheme != "https" or parsed.hostname not in ALLOWED_HOSTS or parsed.username or parsed.password or parsed.port not in (None,443):
        raise ValueError("unapproved HTTPS patch host")
    return parsed

class PatchRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        check_url(newurl)
        return super().redirect_request(req, fp, code, msg, headers, newurl)

def get_download(url):
    check_url(url)
    opener = urllib.request.build_opener(PatchRedirect())
    req = urllib.request.Request(url, headers={"User-Agent":"MikeOS Color Hacks/1"})
    with opener.open(req,timeout=15) as res:
        check_url(res.geturl())
        size = res.headers.get("Content-Length")
        if size and int(size) > MAX_DOWNLOAD:
            raise ValueError("download too large")
        b = res.read(MAX_DOWNLOAD+1)
    if len(b) > MAX_DOWNLOAD:
        raise ValueError("download too large")
    return b

def read_bounded(path, cap):
    with open(path, "rb") as f:
        b = f.read(cap+1)
    if len(b)>cap:
        raise ValueError("file exceeds size limit")
    return b

def valid_cached(path, expected, limit):
    try:
        st=path.lstat()
        if not stat.S_ISREG(st.st_mode) or st.st_size>limit:
            return None
        b=read_bounded(path,limit)
        if sha256(b)==expected:
            return b
    except OSError:
        pass
    return None

def cached_download(row, state):
    expected = row.get("archive_sha256",row["patch_sha256"])
    cache = state / ("patch-" + expected + ".cache")
    body = valid_cached(cache, expected, MAX_DOWNLOAD)
    if body is None:
        body=get_download(row["url"])
        if sha256(body)!=expected:
            raise ValueError("downloaded patch/archive checksum mismatch")
        # Cache only approved patch archives, and bound the total across revisions.
        stored=0
        for item in state.glob("patch-*.cache"):
            st=item.lstat()
            if stat.S_ISREG(st.st_mode): stored+=st.st_size
        if stored+len(body)<=MAX_CACHE:
            atomic_bytes(cache,body,".patch-")
    if row.get("member"):
        with zipfile.ZipFile(io.BytesIO(body)) as z:
            matches=[m for m in z.infolist() if m.filename==row["member"] and not m.is_dir()]
            if len(matches)!=1 or matches[0].file_size>MAX_DOWNLOAD:
                raise ValueError("missing or oversized approved patch member")
            with z.open(matches[0]) as f:
                patch=f.read(MAX_DOWNLOAD+1)
        if len(patch)>MAX_DOWNLOAD:
            raise ValueError("patch member too large")
    else:
        patch=body
    if sha256(patch)!=row["patch_sha256"]:
        raise ValueError("patch SHA256 mismatch")
    return patch

def ips_apply(src, patch):
    if not patch.startswith(b"PATCH"):
        raise ValueError("not an IPS patch")
    at=5
    out=bytearray(src)
    while True:
        if at+3>len(patch):
            raise ValueError("truncated IPS")
        if patch[at:at+3]==b"EOF":
            at+=3
            if at==len(patch):
                return bytes(out)
            if len(patch)-at!=3:
                raise ValueError("invalid IPS footer")
            size=int.from_bytes(patch[at:at+3],"big")
            if size>MAX_ROM:
                raise ValueError("IPS target too large")
            return bytes(out[:size])+b"\0"*max(0,size-len(out))
        off=int.from_bytes(patch[at:at+3],"big")
        at+=3
        if at+2>len(patch): raise ValueError("truncated IPS record")
        size=int.from_bytes(patch[at:at+2],"big"); at+=2
        if size:
            if at+size>len(patch): raise ValueError("truncated IPS data")
            data=patch[at:at+size];at+=size
        else:
            if at+3>len(patch): raise ValueError("truncated IPS RLE")
            size=int.from_bytes(patch[at:at+2],"big")
            if not size: raise ValueError("zero IPS RLE")
            data=patch[at+2:at+3]*size;at+=3
        end=off+size
        if end>MAX_ROM: raise ValueError("IPS target too large")
        if end>len(out): out.extend(b"\0"*(end-len(out)))
        out[off:end]=data

def bps_apply(src, patch):
    if len(patch)<19 or patch[:4]!=b"BPS1":
        raise ValueError("not a BPS patch")
    source_crc,target_crc,patch_crc=struct.unpack("<III",patch[-12:])
    if zlib.crc32(src)!=source_crc or zlib.crc32(patch[:-4])!=patch_crc:
        raise ValueError("BPS source/patch CRC mismatch")
    cursor=4
    limit=len(patch)-12
    def number():
        nonlocal cursor
        result=0; shift=1
        for _ in range(6):
            if cursor>=limit: raise ValueError("truncated BPS varint")
            x=patch[cursor];cursor+=1
            result+=(x&127)*shift
            if x&128: return result
            shift <<= 7
            result+=shift
        raise ValueError("oversized BPS varint")
    def signed():
        n=number()
        return -(n>>1) if n&1 else n>>1
    srcsize,dstsize,metadata=number(),number(),number()
    if srcsize!=len(src) or dstsize>MAX_ROM or cursor+metadata>limit:
        raise ValueError("invalid BPS header")
    cursor+=metadata
    source_at=0;target_at=0;out=bytearray()
    while len(out)<dstsize:
        command=number()
        count=(command>>2)+1
        mode=command&3
        if len(out)+count>dstsize: raise ValueError("BPS target overrun")
        if mode==0:
            start=len(out)
            if start+count>len(src): raise ValueError("BPS source read overrun")
            out.extend(src[start:start+count])
        elif mode==1:
            if cursor+count>limit: raise ValueError("BPS literal overrun")
            out.extend(patch[cursor:cursor+count]); cursor+=count
        elif mode==2:
            source_at+=signed()
            if source_at<0 or source_at+count>len(src): raise ValueError("BPS source copy overrun")
            out.extend(src[source_at:source_at+count]); source_at+=count
        else:
            target_at+=signed()
            if target_at<0 or target_at>=len(out): raise ValueError("BPS invalid target copy")
            # Overlapping copies repeat existing bytes (no per-byte loop).
            initial=bytes(out[target_at:target_at+min(count,len(out)-target_at)])
            out.extend((initial*(count//len(initial)+1))[:count]); target_at+=count
    if cursor!=limit or zlib.crc32(out)!=target_crc:
        raise ValueError("BPS output CRC mismatch")
    return bytes(out)

def patch_rom(src, row, patch):
    if len(src)!=row["source_size"] or sha1(src)!=row["source_sha1"] or crc(src)!=row["source_crc32"]:
        raise ValueError("ROM source checksum mismatch")
    if sha256(patch)!=row["patch_sha256"]:
        raise ValueError("patch SHA256 mismatch")
    b=(bps_apply if row["format"]=="bps" else ips_apply)(src,patch)
    if crc(b)!=row["target_crc32"] or ("target_sha256" in row and sha256(b)!=row["target_sha256"]):
        raise ValueError("output checksum mismatch")
    if row["output_system"]=="gbc" and (len(b)<0x150 or b[0x143] not in (0x80,0xc0)):
        raise ValueError("patched ROM lacks CGB cartridge header")
    return b

def atomic_bytes(path,data,prefix):
    tmp=None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent,prefix=prefix,delete=False) as f:
            tmp=Path(f.name)
            f.write(data); f.flush(); os.fsync(f.fileno())
        os.replace(tmp,path)
    finally:
        if tmp is not None: tmp.unlink(missing_ok=True)

def install_new(path,data):
    """Atomic publish, never replace an existing ROM or user save."""
    if path.exists() or path.is_symlink():
        if not path.is_symlink() and path.is_file() and read_bounded(path,MAX_ROM)==data:
            return False
        raise FileExistsError("destination exists with different content")
    tmp=None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent,prefix=".mikeos-color-",suffix=".tmp",delete=False) as f:
            tmp=Path(f.name)
            f.write(data); f.flush(); os.fsync(f.fileno())
        libc=ctypes.CDLL(None,use_errno=True)
        renameat2=getattr(libc,"renameat2",None)
        if renameat2:
            renameat2.argtypes=(ctypes.c_int,ctypes.c_char_p,ctypes.c_int,ctypes.c_char_p,ctypes.c_uint)
            renameat2.restype=ctypes.c_int
            if renameat2(-100,os.fsencode(tmp),-100,os.fsencode(path),1)==0:
                return True
            err=ctypes.get_errno()
            if err not in (errno.ENOSYS,errno.EINVAL,errno.EOPNOTSUPP):
                raise OSError(err,os.strerror(err))
        # Fallback is also no-replace atomic on POSIX hardlink-capable FS.
        os.link(tmp,path,follow_symlinks=False)
        return True
    finally:
        if tmp is not None: tmp.unlink(missing_ok=True)

def safe_name(name):
    # Catalog names are display labels, never paths; FAT-compatible.
    name=re.sub(r'[<>:"/\\|?*\x00-\x1f]',"_",name).strip(" .")
    return name[:150] or "Game"

def seven_command(args,cap):
    """Bound both time and file output; never extract archive paths to disk."""
    exe=shutil.which("7zz")
    if not exe: raise ValueError("7z support unavailable")
    def limits():
        resource.setrlimit(resource.RLIMIT_FSIZE,(cap+1,cap+1))
    with tempfile.TemporaryFile() as out:
        try:
            proc=subprocess.run([exe,*args],stdin=subprocess.DEVNULL,stdout=out,
                   stderr=subprocess.DEVNULL,timeout=20,check=False,preexec_fn=limits,
                   env={**os.environ,"LC_ALL":"C"})
        except subprocess.TimeoutExpired as e:
            raise ValueError("7z read timed out") from e
        if proc.returncode:raise ValueError("7z read failed")
        out.seek(0);b=out.read(cap+1)
    if len(b)>cap:raise ValueError("oversized 7z result")
    return b

def seven_member(path):
    listing=seven_command(["l","-slt","-ba","--",str(path)],1024*1024)
    # Strict metadata fields. Multiple ROM entries, encrypted members and
    # nonregular members are rejected instead of guessed.
    blocks=re.split(r"\r?\n\s*\r?\n",listing.decode("utf-8"))
    rows=[]
    for block in blocks:
        fields={}
        for line in block.splitlines():
            if " = " in line:
                k,v=line.split(" = ",1)
                if k in fields: raise ValueError("ambiguous 7z listing")
                fields[k]=v
        name=fields.get("Path","")
        ext=Path(name).suffix.lower()[1:]
        if ext not in SYSTEMS:continue
        size=fields.get("Size","")
        checksum=fields.get("CRC","").lower()
        if (not name or name.startswith(("@","/",chr(92))) or ".." in name.replace(chr(92),"/").split("/") or
            any(ord(x)<32 for x in name) or fields.get("Encrypted")=="+" or fields.get("Folder")=="+" or
            fields.get("Attributes","").startswith("D") or "lrwx" in fields.get("Attributes","") or
            not size.isdigit() or not 0<int(size)<=MAX_ROM or not checked_hex(checksum,8)):
            raise ValueError("invalid 7z ROM metadata")
        rows.append((name,ext,int(size),checksum))
    if len(rows)!=1:return None
    return rows[0]

def iter_roms(root, sizes, zipkeys, include_created=False):
    # Only GB/GBC/GBA game folders. No BIOS, save, or other-system scanning.
    for sys in SYSTEMS:
        folder=root/sys
        if not folder.is_dir() or folder.is_symlink(): continue
        for here,dirs,files in os.walk(folder,followlinks=False):
            depth=len(Path(here).relative_to(folder).parts)
            dirs[:]=[d for d in dirs if depth<2 and not d.startswith(".") and d.lower() not in
                {"media","images","videos","manuals","downloaded_images","artwork"} and not (Path(here)/d).is_symlink()]
            for name in sorted(files):
                p=Path(here)/name
                if name.startswith(".") or (not include_created and "(color hack " in name.lower()) or p.is_symlink():
                    continue
                ext=p.suffix.lower()
                try:
                    st=p.stat()
                    if not stat.S_ISREG(st.st_mode):continue
                    if ext[1:] in SYSTEMS and st.st_size in sizes.get(ext[1:],set()):
                        yield p,ext[1:],None
                    elif ext==".zip" and st.st_size<=MAX_ROM+2*1024*1024:
                        with zipfile.ZipFile(p) as z:
                            members=[m for m in z.infolist() if not m.is_dir() and Path(m.filename).suffix.lower()[1:] in SYSTEMS]
                            # Ambiguous multi-ROM archives are deliberately skipped.
                            if len(members)!=1:continue
                            m=members[0]
                            ms=Path(m.filename).suffix.lower()[1:]
                            if (ms,m.file_size,f"{m.CRC:08x}") in zipkeys:
                                yield p,ms,m.filename
                    elif ext==".7z" and st.st_size<=MAX_ROM+2*1024*1024 and shutil.which("7zz"):
                        hit=seven_member(p)
                        if hit:
                            member,ms,size,checksum=hit
                            if (ms,size,checksum) in zipkeys:
                                yield p,ms,(member,size)
                except (OSError,zipfile.BadZipFile,ValueError):
                    continue

def read_rom(path,member):
    if member is None:return read_bounded(path,MAX_ROM)
    if isinstance(member,tuple):
        name,size=member
        b=seven_command(["x","-so","-y","-spd","--",str(path),name],size)
        if len(b)!=size:raise ValueError("7z ROM size mismatch")
        return b
    with zipfile.ZipFile(path) as z:
        with z.open(member) as f: b=f.read(MAX_ROM+1)
    if len(b)>MAX_ROM: raise ValueError("ROM too large")
    return b

def known_target_exists(root,row):
    # IPS outputs have a full independently tested SHA256. Detect a preexisting
    # renamed copy, including compressed files, rather than installing twice.
    size=row.get("target_size")
    expected=row.get("target_sha256")
    if not size or not expected:return False
    ext=row["output_system"]
    possible={ext}
    if ext=="gbc":possible.add("gb")
    for path,sys,member in iter_roms(root,{x:{size} for x in possible},
       {(x,size,row["target_crc32"]) for x in possible},include_created=True):
        try:
            data=read_rom(path,member)
            if len(data)==size and crc(data)==row["target_crc32"] and sha256(data)==expected:return True
        except (ValueError,OSError,zipfile.BadZipFile):continue
    return False

def scan(catalog,roots,state,dry_run=False,fetch=cached_download):
    lookup={}
    sizes={}
    zipkeys=set()
    for r in catalog["verified"]:
        k=(r["source_system"],r["source_size"],r["source_sha1"])
        lookup.setdefault(k,[]).append(r)
        sizes.setdefault(r["source_system"],set()).add(r["source_size"])
        zipkeys.add((r["source_system"],r["source_size"],r["source_crc32"]))
    result={"verified_variants":len(catalog["verified"]),"catalog_candidates":len(catalog.get("candidates",[])),
            "matching":0,"installed":0,"already_present":0,"errors":[],"rows":[]}
    seen=set()
    failed_downloads=set()
    for root in roots:
        if not root.is_dir(): continue
        root=root.resolve(strict=True)
        for path,sys,member in iter_roms(root,sizes,zipkeys):
            try:
                src=read_rom(path,member)
                for row in lookup.get((sys,len(src),sha1(src)),[]):
                    if crc(src)!=row["source_crc32"]: continue
                    key=(str(root),row["patch_sha256"],row["source_sha1"])
                    if key in seen: continue
                    seen.add(key)
                    result["matching"]+=1
                    if dry_run:
                        result["rows"].append({"title":row["title"],"status":"match"})
                        continue
                    if known_target_exists(root,row):
                        result["already_present"]+=1
                        result["rows"].append({"title":row["title"],"status":"already_present"})
                        continue
                    outsys=row["output_system"]
                    outdir=root/outsys
                    if outdir.is_symlink(): raise ValueError("output folder must not be a symbolic link")
                    outdir.mkdir(exist_ok=True)
                    base=Path(row["source_name"]).stem
                    name=safe_name(base)+" (Color Hack "+safe_name(row["title"])+")"+"."+outsys
                    target=outdir/name
                    # Check existing output using the expected content checksum.
                    if target.is_file() and not target.is_symlink():
                        current=read_bounded(target,MAX_ROM)
                        if crc(current)==row["target_crc32"] and ("target_sha256" not in row or sha256(current)==row["target_sha256"]):
                            result["already_present"]+=1
                            result["rows"].append({"title":row["title"],"status":"already_present"})
                            continue
                        raise FileExistsError("destination contains other content")
                    download_key=row.get("archive_sha256",row["patch_sha256"])
                    if download_key in failed_downloads:
                        raise ValueError("patch download deferred after an earlier failure")
                    try:
                        patch=fetch(row,state)
                    except (ValueError,OSError,RuntimeError,zipfile.BadZipFile):
                        failed_downloads.add(download_key)
                        raise
                    output=patch_rom(src,row,patch)
                    created=install_new(target,output)
                    result["installed" if created else "already_present"]+=1
                    result["rows"].append({"title":row["title"],"status":"installed" if created else "already_present"})
            except (ValueError,OSError,RuntimeError,zipfile.BadZipFile,KeyError) as e:
                # No ROM paths or private hashes in stdout/diagnostics.
                if len(result["errors"])<100:
                    if isinstance(e,ValueError): summary=str(e)[:160]
                    elif isinstance(e,OSError): summary="I/O or network error"+(" (errno "+str(e.errno)+")" if e.errno else "")
                    else: summary=type(e).__name__
                    result["errors"].append(summary)
    return result

def main(argv=None):
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--catalog",required=True,type=Path)
    p.add_argument("--rom-root",required=True,action="append",type=Path)
    p.add_argument("--state",required=True,type=Path)
    p.add_argument("--scan-only",action="store_true",help="match without downloading or writing ROMs")
    a=p.parse_args(argv)
    catalog=load_catalog(a.catalog)
    a.state.mkdir(parents=True,exist_ok=True)
    if a.state.is_symlink(): raise ValueError("invalid cache folder")
    lockfd=os.open(a.state/"lock",os.O_CREAT|os.O_NOFOLLOW|os.O_RDWR|os.O_CLOEXEC,0o600)
    try:
        try:fcntl.flock(lockfd,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except BlockingIOError:
            print(json.dumps({"status":"busy"}));return 0
        try:os.nice(10)
        except OSError:pass
        def stop(_sig,_frame): raise SystemExit(130)
        signal.signal(signal.SIGTERM,stop)
        signal.signal(signal.SIGINT,stop)
        result=scan(catalog,a.rom_root,a.state,a.scan_only)
        status={k:v for k,v in result.items() if k!="rows"}
        status["checked_at"]=int(time.time())
        status["scan_only"]=a.scan_only
        # Status is aggregate only and atomic. Failed downloads are not marked
        # complete; the next invocation retries if connected.
        atomic_bytes(a.state/"status.json",json.dumps(status,ensure_ascii=True).encode()+b"\n",".status-")
        print(json.dumps(status,ensure_ascii=True))
        return 0 if not result["errors"] else 2
    finally:os.close(lockfd)

if __name__=="__main__":
    raise SystemExit(main())
