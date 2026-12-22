"""Prepare the RG DS displays and drop privileges before starting WebKit."""
import glob
import os
import pwd
import stat
import subprocess
import sys

def check(condition, message):
    if not condition:
        raise SystemExit("MikeOS browser: " + message)

def private(path, uid, gid):
    try:
        os.mkdir(path, 0o700)
    except FileExistsError:
        pass
    else:
        os.chown(path, uid, gid, follow_symlinks=False)
    s = os.lstat(path)
    check(stat.S_ISDIR(s.st_mode) and s.st_uid == uid and s.st_gid == gid
          and stat.S_IMODE(s.st_mode) == 0o700, "invalid private directory " + path)

def storage(uid, gid):
    data = os.lstat("/data")
    check(stat.S_ISDIR(data.st_mode) and data.st_uid == 0, "invalid data mount")
    if data.st_mode & 0o022:
        with open("/proc/mounts") as mounts:
            check(any(line.split()[1:3] in (["/data","exfat"],["/data","vfat"])
                      for line in mounts), "unsafe writable data mount")
        # FAT has no per-file ownership. Only the unprivileged browser creates
        # its public files. Never chown or follow user-controlled paths as root.
        return "/data/mikeweb"
    private("/data/mikeweb", uid, gid)
    return "/data/mikeweb"

def main():
    check(os.getuid() == 0 and len(sys.argv) == 1, "start from the system menu")
    os.chdir("/")
    os.umask(0o077)
    user = pwd.getpwnam("mikeweb")
    uid, gid = user.pw_uid, user.pw_gid
    check(uid > 0 and gid > 0, "invalid browser account")
    run = os.lstat("/run")
    check(stat.S_ISDIR(run.st_mode) and run.st_uid == 0 and not run.st_mode & 0o022,
          "unsafe /run")
    home = "/run/mikeweb"
    private(home, uid, gid)
    env = dict(PATH="/usr/bin:/bin", HOME=home, USER="mikeweb", LOGNAME="mikeweb",
               XDG_RUNTIME_DIR=home, XDG_CACHE_HOME=home+"/cache",
               XDG_CONFIG_HOME=home+"/config", XDG_DATA_HOME=home+"/share",
               RGDS_BROWSER_SAVED=storage(uid,gid), SDL_VIDEODRIVER="KMSDRM")
    drop = ["/usr/libexec/banana/mikeweb-setpriv","--reuid",str(uid),"--regid",str(gid),
            "--clear-groups","--no-new-privs","--"]
    subprocess.run(drop+["/usr/libexec/banana/mikeweb-unshare","--user","--map-root-user",
                         "/bin/true"], env=env, check=True)
    # devtmpfs on RG DS has no udev seat manager. Temporarily grant the
    # dedicated group only graphics and event nodes, retaining open fds for
    # restoration even if a USB device is replaced during the session.
    nodes = []
    try:
        for pattern in ("/dev/dri/card[0-9]*","/dev/dri/renderD[0-9]*","/dev/input/event[0-9]*"):
            for path in glob.glob(pattern):
                fd = os.open(path,os.O_PATH|os.O_NOFOLLOW)
                s = os.fstat(fd)
                check(stat.S_ISCHR(s.st_mode), "unexpected device " + path)
                handle = "/proc/self/fd/" + str(fd)
                nodes.append((fd,handle,s))
                os.chown(handle,-1,gid)
                os.chmod(handle,stat.S_IMODE(s.st_mode)|0o060)
        return subprocess.call(drop+["/usr/bin/dbus-run-session","--","/usr/bin/rgds-browser"],env=env)
    finally:
        for fd,handle,s in reversed(nodes):
            try:
                os.chmod(handle,stat.S_IMODE(s.st_mode))
                os.chown(handle,-1,s.st_gid)
            except OSError as error:
                print("Browser device restore:",error,file=sys.stderr)
            os.close(fd)

if __name__ == "__main__":
    sys.exit(main())
