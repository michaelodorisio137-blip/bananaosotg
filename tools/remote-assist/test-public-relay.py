# Dummy public relay test: no device/user data; no credentials printed.
import os,pathlib,subprocess,sys,tempfile,threading,time
import fowlbridge as b
here=pathlib.Path(__file__).resolve().parent
env=os.environ.copy()
env["PYTHONPATH"]=str(here/"host-fowl")
q=here/"qemu/usr/bin/qemu-aarch64";root=here/"arm-python"
armrunner=[str(q),"-L",str(root),"-E","PYTHONHOME="+str(root/"usr"),"-E","PYTHONPATH="+str(root/"assist-site"),"-E","LD_LIBRARY_PATH="+str(root/"usr/lib")+":"+str(root/"lib"),"-E","SSL_CERT_FILE="+str(root/"etc/ssl/certs/ca-certificates.crt"),str(root/"usr/bin/python3.14"),str(here/"headless-fowld.py")]
armrun=pathlib.Path("/tmp/mikeos-assist-fixture/run")
armfixture=here/"assist-fowl-fixture-arm64"
failures=[]
def safe_report(s):print("ARM relay phase:",s,flush=True)
def dev():
    try:b.device([str(q),str(armfixture)],armrunner,os.environ.copy(),armrun,report=safe_report)
    except b.PairFailure as e:failures.append(str(e))
    except Exception:failures.append("Private dummy session failed")
with tempfile.TemporaryDirectory() as td:
    thread=threading.Thread(target=dev,daemon=True);thread.start()
    deadline=time.monotonic()+80
    while time.monotonic()<deadline and thread.is_alive():
        if (armrun/"transport-code").exists():break
        time.sleep(.2)
    if not (armrun/"transport-code").exists():
        print("PUBLIC RELAY PROBE unavailable:",failures or ["No code"],flush=True); b.STOP=True; thread.join(4);sys.exit(2)
    print("PUBLIC RELAY PROBE: actual ARM code allocated",flush=True)
    code=pathlib.Path(td)/"code";b.private_file(code,b.read_private(armrun/"transport-code",256))
    try:b.client([str(here/"mikeos-assist")],[sys.executable,str(here/"headless-fowld.py")],env,code,pathlib.Path(td)/"pair",pathlib.Path(td)/"metrics",test_once=True)
    except Exception:
        print("PUBLIC RELAY PROBE: dummy peer or TLS failed",flush=True);b.STOP=True;thread.join(4);sys.exit(3)
    thread.join(12)
    if thread.is_alive() or failures:print("PUBLIC RELAY PROBE: disconnect incomplete",flush=True);sys.exit(4)
    print("PUBLIC RELAY PROBE PASS: ARM code, public encrypted transport, dummy TLS metrics, clean disconnect",flush=True)
