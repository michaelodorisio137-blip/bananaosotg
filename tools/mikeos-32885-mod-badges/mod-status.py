"""Local exact-ROM badge records, never a title guess or network request."""
import hashlib,json,os,stat,time,tempfile
from pathlib import Path

def stamp(path):
    s=os.stat(path)
    if not stat.S_ISREG(s.st_mode) or s.st_size<=0:
        raise ValueError("not a regular ROM")
    return [str(s.st_dev),str(s.st_ino),str(s.st_size),str(s.st_mtime_ns),str(s.st_ctime_ns)]

def record(directory,path,before,sha1,kind,available=True):
    # Called only AFTER exact catalog or patched-byte proof. Reject changes
    # between hashing/verification and writing the cache, including same-size.
    try:
        path=os.path.abspath(path)
        if stamp(path)!=before:return
        directory=Path(directory)
        directory.mkdir(parents=True,exist_ok=True)
        if directory.is_symlink():return
        key=hashlib.sha256(os.fsencode(path)).hexdigest()
        dst=directory/(key+"-"+kind+".json")
        if not available:
            dst.unlink(missing_ok=True)
            return
        out={"path":path,"stamp":before,"sha1":sha1,"kind":kind,
             "expires":int(time.time())+7*86400 if kind=="plaza" else 0}
        fd,tmp=tempfile.mkstemp(prefix=".badge-",dir=directory)
        try:
            with os.fdopen(fd,"w") as f:json.dump(out,f,ensure_ascii=True)
            os.replace(tmp,dst)
        finally:
            if os.path.exists(tmp):os.unlink(tmp)
    except (OSError,ValueError):
        pass  # badges must never affect patching or normal launches
