#!/usr/bin/python3
"""Opt-in MikeOS diagnostics. Uploads bounded numeric reports, never files."""
import contextlib
import fcntl
import json
import math
import os
from pathlib import Path
import re
import signal
import ssl
import stat
import subprocess
import sys
import tempfile
import time
from urllib.error import HTTPError
from urllib.parse import urlsplit
from urllib.request import HTTPSHandler, HTTPRedirectHandler, ProxyHandler, Request, build_opener
import uuid

BASE = Path("/data/banana/diagnostics")
VERSION = Path("/etc/banana/version")
LOGROOT = Path("/data/banana/launch-logs")
RUNDIR = Path("/run/banana")
MAX_REPORTS = 64
MAX_AGE = 7 * 86400
MAX_BODY = 4096
APPS = frozenset("64dd-library activity azdesktop bananads bananafront bank cartridge dodakvarter drastic gameman gw mac68k mgba-vulkan n64-standalone nds our-appstore pico8 port ps1 retroarch store store-app t2mgba".split())
SPLIT_METRICS = frozenset(("cpu_io_ms", "rsp_est_ms", "rsp_samples", "rsp_eligible"))
PROFILE_METRICS = frozenset("frames wall guest_other rsp_idle_batches gl resolve gl_overlap display audio_queue audio_wait pace other emu_pct fields_per_second cpu_steps_per_second rsp_steps_per_second lcd_fps cpu_peak_khz gpu_clock_hz".split())
METRICS = PROFILE_METRICS | SPLIT_METRICS
STATUS = frozenset("queued sent retry pairing_required off storage_unavailable".split())
LOGS = {"n64-standalone": ("n64-experimental.log", "n64-64dd.log"),
        "64dd-library": ("n64-64dd.log", "n64-experimental.log"),
        "nds": ("nds-performance.log",), "bananads": ("nds-performance.log",),
        "drastic": ("nds-performance.log",), "t2mgba": ("gba-performance.log",),
        "mgba-vulkan": ("gba-performance.log",)}
CPU_CLOCK = re.compile(r"/sys/devices/system/cpu/cpufreq/policy[0-9]{1,3}/scaling_cur_freq=([0-9]{1,10})\Z")
GPU_CLOCK = re.compile(r"/sys/class/devfreq/[0-9a-f]+\.gpu/cur_freq=([0-9]{1,10})\Z")

def log_names(app):
    if app == "retroarch" and os.environ.get("BANANA_SYSTEM") == "gba":
        return ("gba-performance.log",)
    return LOGS.get(app, ())
NUM = r"[0-9]{1,12}(?:\.[0-9]{1,6})?"
PROFILE = re.compile(r"^\[profile ms/interval\] (.*)$")
SPLIT_PROFILE = re.compile(
    r"^\[cpu/rsp ms/interval\] frames=([0-9]{1,12}) cpu_io_ms=(" + NUM + r"|-1)"
    r" rsp_est_ms=(" + NUM + r"|-1) rsp_samples=([0-9]{1,12}) rsp_eligible=([0-9]{1,12})$")
STATS = re.compile(r"^LCD (" + NUM + r") FPS.*? VI (" + NUM + r") fields/s CPU (" + NUM + r") steps/s RSP (" + NUM + r") inst/s(?: |$)")
TOKEN = re.compile(r"[A-Za-z0-9_-]{32,120}\Z")
REPORT_ID = re.compile(r"[0-9a-f]{32}\Z")
FW = re.compile(r"[0-9]{1,4}(?:\.[0-9]{1,4}){1,3}\Z")

def encoded(value):
    return json.dumps(value, separators=(",", ":"), allow_nan=False).encode()

def atomic(path, value):
    data = encoded(value)
    if len(data) > MAX_BODY:
        raise ValueError("report too large")
    with tempfile.NamedTemporaryFile(dir=path.parent, prefix=".tmp-", delete=False) as fp:
        try:
            fp.write(data)
            fp.flush()
            os.fsync(fp.fileno())
            os.replace(fp.name, path)
        finally:
            with contextlib.suppress(FileNotFoundError):
                os.unlink(fp.name)

def read_json(path):
    fd = os.open(path, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
    with os.fdopen(fd, "rb") as f:
        if not stat.S_ISREG(os.fstat(f.fileno()).st_mode):
            raise ValueError("not a file")
        data = f.read(MAX_BODY + 1)
    if len(data) > MAX_BODY:
        raise ValueError("file too large")
    return json.loads(data)

def valid_endpoint(value):
    if not isinstance(value, str) or len(value) > 300 or not re.fullmatch(r"https://[a-zA-Z0-9.-]+(?::[0-9]{1,5})?/v1/report", value):
        return False
    try:
        parts = urlsplit(value)
        return bool(parts.hostname and (parts.port is None or 0 < parts.port <= 65535))
    except ValueError:
        return False

def read_pair():
    try:
        pair = read_json(BASE / "pair.json")
        if (type(pair) is dict and set(pair) == {"endpoint", "token"}
            and valid_endpoint(pair["endpoint"]) and type(pair["token"]) is str
            and TOKEN.fullmatch(pair["token"])):
            return pair
    except (ValueError, OSError):
        pass

@contextlib.contextmanager
def locked():
    BASE.mkdir(mode=0o700, parents=True, exist_ok=True)
    fd = os.open(BASE / ".lock", os.O_WRONLY | os.O_CREAT | os.O_NOFOLLOW, 0o600)
    try:
        fcntl.flock(fd, fcntl.LOCK_EX)
        yield
    finally:
        os.close(fd)

def queue():
    directory = BASE / "queue"
    directory.mkdir(mode=0o700, exist_ok=True)
    now = time.time()
    active = []
    for p in directory.iterdir():
        try:
            st = p.lstat()
            if not REPORT_ID.fullmatch(p.stem) or p.suffix != ".json" or not stat.S_ISREG(st.st_mode):
                continue
            if now - st.st_mtime > MAX_AGE:
                p.unlink()
            else:
                active.append((st.st_mtime_ns, p))
        except FileNotFoundError:
            continue
    return [p for _, p in sorted(active)]

def sane_report(d):
    return (type(d) is dict and set(d) == {"schema", "id", "firmware", "app", "duration_s", "exit", "metrics"}
            and type(d["schema"]) is int and d["schema"] == 1
            and type(d["id"]) is str and REPORT_ID.fullmatch(d["id"])
            and type(d["firmware"]) is str and FW.fullmatch(d["firmware"])
            and type(d["app"]) is str and d["app"] in APPS
            and type(d["duration_s"]) is int and 0 <= d["duration_s"] <= 86400
            and type(d["exit"]) is int and -64 <= d["exit"] <= 255
            and type(d["metrics"]) is dict and d["metrics"].keys() <= METRICS
            and all(type(v) in (int,float) and 0 <= v <= 10**12 and math.isfinite(v)
                    for v in d["metrics"].values()))

def snapshot(app):
    ans = {}
    for name in log_names(app):
        p = LOGROOT / name
        with contextlib.suppress(OSError):
            st = p.lstat()
            if stat.S_ISREG(st.st_mode):
                ans[name] = (st.st_ino, st.st_mtime_ns, st.st_size)
    return ans

def metrics(app, before):
    out = {}
    new = snapshot(app)
    for name, signature in sorted(new.items(), key=lambda a: a[1][1]):
        if before.get(name) == signature:
            continue
        try:
            fd = os.open(LOGROOT / name, os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK)
            with os.fdopen(fd, "rb") as f:
                if not stat.S_ISREG(os.fstat(f.fileno()).st_mode):
                    continue
                f.seek(max(0, signature[2] - 32768))
                data = f.read(32768).decode("ascii", errors="replace")
        except OSError:
            continue
        is_console_profile = name in ("n64-experimental.log", "n64-64dd.log")
        if is_console_profile:
            for key in SPLIT_METRICS:
                out.pop(key, None)
        pending_frames = None
        for ln in data.splitlines():
            if name in ("nds-performance.log","gba-performance.log"):
                if m := CPU_CLOCK.fullmatch(ln):
                    out["cpu_peak_khz"] = max(out.get("cpu_peak_khz",0),int(m[1]))
                if m := GPU_CLOCK.fullmatch(ln):
                    out["gpu_clock_hz"] = int(m[1])
                continue
            prev_frames, pending_frames = pending_frames, None
            if m := STATS.match(ln):
                for key in SPLIT_METRICS:
                    out.pop(key, None)
                out.update(zip(("lcd_fps","fields_per_second","cpu_steps_per_second","rsp_steps_per_second"),map(float,m.groups())))
            elif m := PROFILE.fullmatch(ln):
                for key in SPLIT_METRICS:
                    out.pop(key, None)
                for pair in m[1].split():
                    key, sep, val = pair.partition("=")
                    if sep and key in PROFILE_METRICS and re.fullmatch(NUM,val):
                        out[key] = float(val)
                    if key == "frames" and re.fullmatch(r"[0-9]{1,12}", val):
                        pending_frames = int(val)
            elif is_console_profile and prev_frames is not None and (m := SPLIT_PROFILE.fullmatch(ln)):
                frames, samples, eligible = int(m[1]), int(m[4]), int(m[5])
                if frames != prev_frames or samples > eligible:
                    continue
                out.update(rsp_samples=samples, rsp_eligible=eligible)
                # -1 means the estimator did not have enough data, not zero work.
                if m[2] != "-1" and m[3] != "-1":
                    out.update(cpu_io_ms=float(m[2]), rsp_est_ms=float(m[3]))
    return out

def add_report(d, pair):
    if not sane_report(d):
        return
    with locked():
        if read_pair() != pair:
            return
        entries = queue()
        for p in entries[:max(0,len(entries)-MAX_REPORTS+1)]:
            p.unlink(missing_ok=True)
        atomic(BASE / "queue" / (d["id"] + ".json"), d)
        atomic(BASE / "status.json", {"state":"queued"})

def launch(app, args):
    pair = read_pair()
    if app not in APPS or not pair or os.environ.get("MIKEOS_DIAGNOSTICS_CHILD") == "1":
        os.execv(args[0], args)
    before, started = snapshot(app), time.monotonic()
    child = subprocess.Popen(args, env=dict(os.environ, MIKEOS_DIAGNOSTICS_CHILD="1"))
    old_handlers = {}
    def relay(sig, _frame):
        with contextlib.suppress(ProcessLookupError):
            child.send_signal(sig)
    try:
        for sig in (signal.SIGINT, signal.SIGTERM, signal.SIGHUP, signal.SIGQUIT):
            old_handlers[sig] = signal.signal(sig, relay)
        result = child.wait()
    finally:
        for sig, previous in old_handlers.items():
            signal.signal(sig, previous)
    try:
        fw = VERSION.read_text().strip()
        add_report({"schema":1,"id":uuid.uuid4().hex,"firmware":fw,"app":app,
                    "duration_s":min(86400,int(time.monotonic()-started)),
                    "exit":result,"metrics":metrics(app,before)}, pair)
    except (OSError, ValueError):
        pass
    if result < 0:
        os.kill(os.getpid(), -result)
        return 128-result
    return result

class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None

def send(d, pair):
    req = Request(pair["endpoint"], data=encoded(d), method="POST",
                  headers={"Content-Type":"application/json","Authorization":"Bearer " + pair["token"]})
    opener = build_opener(ProxyHandler({}), NoRedirect(),
                          HTTPSHandler(context=ssl.create_default_context()))
    with opener.open(req, timeout=6) as res:
        return res.status in (201, 204)

def allowed_reports():
    try:
        ids = read_json(BASE / "send-request.json")
        if type(ids) is list and len(ids) <= MAX_REPORTS and all(type(x) is str and REPORT_ID.fullmatch(x) for x in ids):
            return set(ids)
    except (OSError, ValueError):
        pass
    return set()

def request_upload():
    if not read_pair():
        return "Diagnostics is not paired. No data sent."
    with locked():
        if not read_pair():
            return "Diagnostics is not paired. No data sent."
        ids = [p.stem for p in queue()]
        if not ids:
            return "No diagnostics queued yet. Play a game, then try again."
        atomic(BASE / "send-request.json", ids)
    return "Upload requested. Offline reports retry when Wi-Fi returns."

def flush(post=send, manual=True):
    try:
        pair = read_pair()
        if not pair:
            return "off"
        with locked():
            all_entries = queue()
            ids = allowed_reports() if manual else {p.stem for p in all_entries}
            entries = [p for p in all_entries if p.stem in ids][:4]
            if not entries and manual:
                (BASE / "send-request.json").unlink(missing_ok=True)
                return "off"
        for p in entries:
            try:
                d = read_json(p)
            except FileNotFoundError:
                continue
            except (OSError, ValueError):
                p.unlink(missing_ok=True)
                continue
            if not sane_report(d) or p.stem != d["id"]:
                p.unlink(missing_ok=True)
                continue
            # Recheck consent and account before initiating each request.
            if pair != read_pair():
                return "off"
            try:
                state = "sent" if post(d,pair) else "retry"
            except HTTPError as e:
                state = "pairing_required" if e.code in (401,403) else "retry"
            except (TimeoutError, OSError, ValueError):
                state = "retry"
            with locked():
                if read_pair() != pair:
                    return "off"
                if state == "sent":
                    p.unlink(missing_ok=True)
                atomic(BASE / "status.json", {"state":state})
            if state != "sent":
                return state
        return "sent"
    except (OSError, ValueError):
        return "storage_unavailable"

def set_pair(pair=None):
    with locked():
        # Never move reports collected under one pairing to another.
        (BASE / "pair.json").unlink(missing_ok=True)
        (BASE / "send-request.json").unlink(missing_ok=True)
        for p in queue():
            p.unlink(missing_ok=True)
        if pair:
            atomic(BASE / "pair.json", pair)
        atomic(BASE / "status.json", {"state":"queued" if pair else "off"})

def status():
    if not read_pair():
        return {"state":"off","pending":0}
    try:
        with locked():
            state = read_json(BASE / "status.json").get("state")
            return {"state":state if state in STATUS else "queued","pending":len(queue())}
    except (OSError, ValueError, AttributeError, TypeError):
        return {"state":"storage_unavailable","pending":0}

def main(args):
    if args == ["status"]:
        print(encoded(status()).decode())
    elif args == ["send-now"]:
        try:
            print(request_upload())
        except (OSError, ValueError):
            print("Could not queue an upload. No data sent.")
    elif args == ["off"]:
        set_pair()
    elif len(args)==2 and args[0]=="pair" and valid_endpoint(args[1]):
        token = sys.stdin.readline(124).strip()
        if not TOKEN.fullmatch(token):
            raise SystemExit("Invalid pairing credential.")
        set_pair({"endpoint":args[1],"token":token})
    elif args == ["worker"]:
        RUNDIR.mkdir(parents=True, exist_ok=True)
        fd = os.open(RUNDIR / "diagnostics-worker.lock", os.O_CREAT | os.O_WRONLY | os.O_NOFOLLOW, 0o600)
        try:
            fcntl.flock(fd, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            return 0
        while True:
            state = flush()
            time.sleep(60 if state in ("retry","pairing_required") else 20)
    elif len(args)>=3 and args[0]=="run" and args[2].startswith("/"):
        return launch(args[1],args[2:])
    else:
        return 2
    return 0

if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
