#!/usr/bin/env python3
"""One-code device assistance, forwarding only two named local services.
No arbitrary forwarding, credentials in argv/logs, or unauthenticated WAN port.
Production starts the public E2E encrypted Fowl rendezvous only from the
user's explicit Connect action. Test mode restricts relay to localhost.
"""
import argparse,base64,contextlib,json,os, pathlib, queue,re,signal,socket,stat,struct,subprocess,sys,tempfile,threading,time,zlib

RUN=pathlib.Path("/run/banana/mikeos-assist")
CORE="/usr/bin/mikeos-assist"
HERE=pathlib.Path(__file__).resolve().parent
PYTHON=sys.executable
SITE=HERE/"site"
PROTOCOL="mikeos-assist-v1"
CODE_RE=re.compile(r"^[0-9]{1,12}(?:-[A-Za-z]{1,24}){5}$")
STOP=False
LAST=pathlib.Path("/run/banana/mikeos-assist-last")
class PairFailure(RuntimeError): pass
def state(msg):
    private_file(LAST,(msg+"\n").encode())
def shutdown(*_):
    global STOP
    STOP=True
for sig in (signal.SIGTERM, signal.SIGINT, signal.SIGHUP): signal.signal(sig,shutdown)
def private_file(path,data):
    path=pathlib.Path(path)
    fd,temp=tempfile.mkstemp(prefix="."+path.name+".",dir=path.parent)
    try:
        os.fchmod(fd,0o600)
        with os.fdopen(fd,"wb") as f:f.write(data);f.flush();os.fsync(f.fileno())
        os.replace(temp,path)
    finally:
        with contextlib.suppress(FileNotFoundError):os.unlink(temp)
def read_private(path,max_len=2048):
    fd=os.open(path,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK|os.O_CLOEXEC)
    with os.fdopen(fd,"rb") as f:
        st=os.fstat(f.fileno())
        if st.st_uid!=os.geteuid() or st.st_mode&0o077 or not stat.S_ISREG(st.st_mode): raise RuntimeError("Private file access denied")
        b=f.read(max_len+1)
        if len(b)>max_len:raise RuntimeError("Private data too large")
        return b
def loop_listener():
    s=socket.socket(socket.AF_INET,socket.SOCK_STREAM)
    s.bind(("127.0.0.1",0));s.listen(1);s.settimeout(.2);return s
def available_port():
    with loop_listener() as s:return s.getsockname()[1]
def png_chunk(tag,data):
    return struct.pack(">I",len(data))+tag+data+struct.pack(">I",zlib.crc32(tag+data)&0xffffffff)
def qr_png(code):
    # QR is just the one-time code, not an external URL or credential file.
    import qrcode
    qr=qrcode.QRCode(error_correction=qrcode.constants.ERROR_CORRECT_M,box_size=4,border=4)
    qr.add_data(code);qr.make(fit=True)
    mat=qr.get_matrix();scale=4;size=len(mat)*scale
    raw=bytearray()
    for row in mat:
        b=bytes(0 if bit else 255 for bit in row for _ in range(scale))
        for _ in range(scale):raw.extend(b"\0"+b)
    return b"\x89PNG\r\n\x1a\n"+png_chunk(b"IHDR",struct.pack(">IIBBBBB",size,size,8,0,0,0,0))+png_chunk(b"IDAT",zlib.compress(raw))+png_chunk(b"IEND",b"")
def stop_child(p):
    if p is None or p.poll() is not None:return
    p.terminate()
    try:p.wait(3)
    except subprocess.TimeoutExpired:p.kill();p.wait()
def ensure_code(code):
    if not CODE_RE.fullmatch(code):raise RuntimeError("Invalid one-time code")
    return code
class Fowl:
    def __init__(self,runner,env,test_mailbox=None,test_transit=None):
        argv=list(runner)
        if test_mailbox:
            argv+=["--test-mailbox",test_mailbox,"--test-transit",test_transit]
        self.p=subprocess.Popen(argv,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,bufsize=0,env=env)
        self.problem=""
        threading.Thread(target=self.stderr,daemon=True).start()
        self.q=queue.Queue(maxsize=256)
        self.th=threading.Thread(target=self.read,daemon=True);self.th.start()
    def stderr(self):
        # Store only closed-set diagnostic categories, NEVER raw stderr or secrets.
        for raw in self.p.stderr:
            x=raw[:8192].lower()
            if any(z in x for z in (b"certificate_verify_failed",b"certificate verify failed",b"certificateerror",b"verif",b"certificate has expired")):
                self.problem="TLS certificate or clock"
            elif any(z in x for z in (b"dnslookuperror",b"name or service not known",b"temporary failure in name resolution",b"no address associated",b"hostname")):
                self.problem="DNS lookup"
            elif any(z in x for z in (b"connection refused",b"connectionrefusederror",b"network is unreachable",b"no route to host")):
                self.problem="Network unreachable"
            elif any(z in x for z in (b"timed out",b"timeouterror",b"timeout")):
                self.problem="Network timeout"
    def read(self):
        try:
            for line in self.p.stdout:
                if len(line)>8192:continue
                try:d=json.loads(line)
                except (ValueError,UnicodeDecodeError):continue
                if not isinstance(d,dict):continue
                k=d.get("kind")
                # Discard high-frequency byte counts; no secrets/events logs.
                if k not in {"welcome","code-allocated","peer-connected","listening","error","closed","listening-failed","remote-connect-failed","wormhole-error"}:continue
                try:self.q.put(d,timeout=.2)
                except queue.Full:pass
        finally:
            with contextlib.suppress(queue.Full):self.q.put_nowait({"kind":"closed"})
    def send(self,d):
        self.p.stdin.write(json.dumps(d,separators=(",",":")).encode()+b"\n");self.p.stdin.flush()
    def next(self,timeout=.2):
        if self.p.poll() is not None:raise RuntimeError("Private forwarding process ended")
        try:d=self.q.get(timeout=timeout)
        except queue.Empty:return {}
        if d.get("kind") in {"closed","listening-failed","wormhole-error"}:raise RuntimeError("Private forwarding session failed")
        # Error payload may contain internal metadata or code; don't report raw.
        if d.get("kind")=="error":raise RuntimeError("Private forwarding returned an error")
        return d
    def expect(self,kind,deadline,abort=lambda:False):
        while not STOP and not abort() and time.monotonic()<deadline:
            d=self.next()
            if d.get("kind")==kind:return d
        raise RuntimeError("Private pairing expired or cancelled")
    def close(self):
        if self.p.poll() is None:
            with contextlib.suppress(Exception):self.send({"kind":"session-close","timeout":1})
            try:self.p.wait(2)
            except subprocess.TimeoutExpired:stop_child(self.p)
def valid_pair(b,port):
    if len(b)>2048:raise RuntimeError("Pair payload too large")
    p=json.loads(b)
    if set(p)!={"endpoint","pin","token","protocol"} or p["protocol"]!=PROTOCOL: raise RuntimeError("Unsupported private protocol")
    if not re.fullmatch(r"https://127\.0\.0\.1:[0-9]{1,5}",p["endpoint"]):raise RuntimeError("Unexpected origin")
    def check(v,n):
        if not isinstance(v,str) or not re.fullmatch(r"[A-Za-z0-9_-]+",v):raise RuntimeError("Invalid pairing format")
        if len(base64.urlsafe_b64decode(v+"="*((-len(v))%4)))!=n:raise RuntimeError("Invalid pairing credentials")
    check(p["pin"],32);check(p["token"],24)
    p["endpoint"]="https://127.0.0.1:"+str(port)
    return json.dumps(p,separators=(",",":")).encode()+b"\n"
def read_until_closed(s,max_len=2048):
    buf=bytearray()
    while True:
        d=s.recv(min(4096,max_len+1-len(buf)))
        if not d:break
        buf.extend(d)
        if len(buf)>max_len:raise RuntimeError("Pair payload limit")
    return bytes(buf)
def device(core_cmd,runner,env,run,test_mailbox=None,test_transit=None,report=None):
    core=None;fowl=None;bp=None
    # A port only on device loopback. User's physical Connect action is the
    # sole trigger; this script is never started by boot or by a remote call.
    port=available_port()
    try:
        core=subprocess.Popen(core_cmd+["serve","--bind","127.0.0.1","--port",str(port)],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
        deadline=time.monotonic()+10;pair=None
        while time.monotonic()<deadline and not STOP and core.poll() is None:
            try:pair=read_private(run/"pair.json");break
            except FileNotFoundError:time.sleep(.05)
        if pair is None:raise PairFailure("Local service failed to start")
        bp=loop_listener();bport=bp.getsockname()[1]
        # Retry only BEFORE the owner has a code. A displayed one-time code is
        # never replaced silently. The local core stays armed throughout.
        for attempt in range(2):
            if core.poll() is not None or STOP or (run/"stop").exists():return
            phase="Relay connect"
            try:
                if report:report(f"Connecting relay {attempt+1}/2")
                private_file(run/"transport-status",f"Connecting relay {attempt+1}/2\n".encode())
                fowl=Fowl(runner,env,test_mailbox,test_transit)
                cancelled=lambda:core.poll() is not None or (run/"stop").exists()
                fowl.expect("welcome",time.monotonic()+20,cancelled)
                phase="Code allocation"
                private_file(run/"transport-status",b"Generating private code...\n")
                if report:report("Generating private code...")
                fowl.send({"kind":"allocate-code","length":5})
                code=ensure_code(fowl.expect("code-allocated",time.monotonic()+20,cancelled)["code"])
                break
            except Exception:
                if core.poll() is not None or STOP or (run/"stop").exists():return
                reason=(fowl.problem if fowl is not None else "") or "timeout or relay rejected"
                if fowl is not None:fowl.close();fowl=None
                if attempt==1:raise PairFailure(phase+": "+reason)
                if report:report("Retrying relay connection...")
                time.sleep(.5)
        private_file(run/"transport-code",(code+"\n").encode())
        private_file(run/"pair-qr.png",qr_png(code))
        private_file(run/"transport-status",b"Waiting for your one-time pairing code\n")
        try:fowl.expect("peer-connected",time.monotonic()+180,lambda:core.poll() is not None or (run/"stop").exists())
        except Exception:
            if core.poll() is not None or STOP or (run/"stop").exists():return
            raise PairFailure("Pairing code expired")
        # Only these two services, on locally chosen loopback ports, are agreed.
        fowl.send({"kind":"remote","name":"mikeos-assistance","local_connect_port":port,"connect_address":"127.0.0.1"})
        fowl.send({"kind":"remote","name":"mikeos-pair-once","local_connect_port":bport,"connect_address":"127.0.0.1"})
        private_file(run/"transport-status",b"Private peer paired; establishing pinned TLS\n")
        with contextlib.suppress(FileNotFoundError):os.unlink(run/"transport-code")
        with contextlib.suppress(FileNotFoundError):os.unlink(run/"pair-qr.png")
        # One-time credentials bootstrap ONLY through the already PAKE-
        # authenticated Fowl peer on a randomized local interface. No WAN
        # unauthenticated endpoint; then the bootstrap listener is closed.
        deadline=time.monotonic()+30;sent=False
        while time.monotonic()<deadline and not STOP:
            if core.poll() is not None or fowl.p.poll() is not None:raise RuntimeError("Pairing ended")
            try:conn,_=bp.accept()
            except socket.timeout:continue
            with conn:
                conn.settimeout(3);conn.sendall(pair);conn.shutdown(socket.SHUT_WR)
            sent=True;break
        bp.close();bp=None;pair=None
        if not sent:raise PairFailure("Private TLS setup failed")
        private_file(run/"transport-status",b"Private forwarding connected\n")
        # Drain only status signals. No screen or game data is logged.
        while not STOP and core.poll() is None and fowl.p.poll() is None:
            if (run/"stop").exists(): break
            try:fowl.next(.25)
            except RuntimeError:
                # The paired client may close the Fowl stream just after its
                # authenticated /disconnect call. Wait briefly for that native
                # service to finish before classifying a relay failure.
                try:core.wait(2);break
                except subprocess.TimeoutExpired:raise
    finally:
        if bp is not None:bp.close()
        if core is not None and core.poll() is None:
            # Local stop sentinel is checked by native service and rejects
            # remote inputs, releases all keys and clears frame buffers.
            with contextlib.suppress(Exception):private_file(run/"stop",b"stop\n")
            try:core.wait(3)
            except subprocess.TimeoutExpired:stop_child(core)
        if fowl is not None:fowl.close()
def client(core_cmd,runner,env,code_path,pair_path,metrics_path,test_mailbox=None,test_transit=None,test_once=False):
    code=ensure_code(read_private(code_path,256).decode("ascii").strip());fowl=None;watch=None
    try:
        fowl=Fowl(runner,env,test_mailbox,test_transit)
        fowl.expect("welcome",time.monotonic()+60)
        fowl.send({"kind":"set-code","code":code});code=None
        fowl.expect("peer-connected",time.monotonic()+180)
        aport,bport=available_port(),available_port()
        while bport==aport:bport=available_port()
        fowl.send({"kind":"local","name":"mikeos-assistance","local_listen_port":aport,"bind_interface":"127.0.0.1"})
        fowl.send({"kind":"local","name":"mikeos-pair-once","local_listen_port":bport,"bind_interface":"127.0.0.1"})
        listeners=set();deadline=time.monotonic()+30
        while len(listeners)<2 and time.monotonic()<deadline:
            d=fowl.next()
            if d.get("kind")=="listening":
                if d.get("name")=="mikeos-assistance" and d.get("listening_port")==aport:listeners.add("a")
                if d.get("name")=="mikeos-pair-once" and d.get("listening_port")==bport:listeners.add("b")
        if len(listeners)!=2:raise RuntimeError("Private services unavailable")
        # Wait for the device peer's exact named-service policy to be installed.
        deadline=time.monotonic()+30;b=None
        while time.monotonic()<deadline and not STOP:
            try:
                with socket.create_connection(("127.0.0.1",bport),timeout=3) as s:
                    s.settimeout(6);raw=read_until_closed(s)
                    if raw:b=valid_pair(raw,aport);break
            except (OSError,RuntimeError):time.sleep(.2)
        if b is None:raise RuntimeError("Could not obtain pinned device identity")
        private_file(pair_path,b);b=None
        cmd=core_cmd+["client","--pair",str(pair_path)]
        def call(action,body=None):
            return subprocess.run(cmd+[action],input=body,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,timeout=12,check=True).stdout
        call("connect")
        if test_once:
            result=json.loads(call("metrics"));assert "actual_emulator_fps" in result
            private_file(metrics_path,json.dumps(result).encode())
            call("disconnect");return
        # Heartbeat is an independent process loop, not tied to chat turns.
        # Reconnect on temporary tunnel re-routing, only while peer and local
        # assistance server still exist. Explicit device Disconnect kills both.
        while not STOP and fowl.p.poll() is None:
            try:
                # The Go watcher keeps one HTTP/TLS connection alive, avoiding
                # an expensive TLS handshake for each numeric sample.
                watch=subprocess.Popen(cmd+["watch"],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL)
                while not STOP and fowl.p.poll() is None and watch.poll() is None:
                    b=watch.stdout.readline(65537)
                    if not b:break
                    if len(b)>65536:raise RuntimeError("metrics limit")
                    json.loads(b);private_file(metrics_path,b)
            except (subprocess.SubprocessError,ValueError,OSError,RuntimeError):pass
            finally:stop_child(watch);watch=None
            if fowl.p.poll() is not None or STOP:break
            time.sleep(1)
            with contextlib.suppress(Exception):call("connect")
    finally:
        if fowl is not None:fowl.close()
        # This pairing and forwarded port are session-local, never reused after
        # explicit disconnect. A later Connect creates a new single PAKE code.
        with contextlib.suppress(FileNotFoundError):os.unlink(pair_path)
def main():
    ap=argparse.ArgumentParser();ap.add_argument("role",choices=["device","client"])
    ap.add_argument("--code-file");ap.add_argument("--pair-file");ap.add_argument("--metrics-file")
    a=ap.parse_args()
    env=os.environ.copy();env["PYTHONPATH"]=str(SITE);env["PYTHONDONTWRITEBYTECODE"]="1"
    runner=[PYTHON,str(HERE/"headless-fowld.py")]
    core=[CORE]
    if a.role=="device":
        try:device(core,runner,env,RUN,report=state)
        except PairFailure as e:state(str(e));raise
        except Exception:state("Assistance failed during private setup");raise
        else:state("Disconnected")
    else:
        if not all((a.code_file,a.pair_file,a.metrics_file)):raise RuntimeError("Private local client files required")
        client(core,runner,env,a.code_file,a.pair_file,a.metrics_file)
if __name__=="__main__":
    try:main()
    except Exception:raise SystemExit("Remote assistance could not connect; check private network and local status.")
