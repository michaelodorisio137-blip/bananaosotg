#!/usr/bin/env python3
import contextlib,os,pathlib,socket,subprocess,sys,tempfile,time,threading
import fowlbridge as b
here=pathlib.Path(__file__).resolve().parent
hostenv=os.environ.copy();hostenv["PYTHONPATH"]=str(here/"host-fowl")
armrun=pathlib.Path("/tmp/mikeos-assist-fixture/run")
armfixture=here/"assist-fowl-fixture-arm64"
q=here/"qemu/usr/bin/qemu-aarch64"
root=here/"arm-python"
armrunner=[str(q),"-L",str(root),"-E","PYTHONHOME="+str(root/"usr"),"-E","PYTHONPATH="+str(root/"assist-site"),"-E","LD_LIBRARY_PATH="+str(root/"usr/lib")+":"+str(root/"lib"),str(root/"usr/bin/python3.14"),str(here/"headless-fowld.py")]
hostrunner=[sys.executable,str(here/"headless-fowld.py")]
def port():return b.available_port()
def wait(path,timeout):
    end=time.monotonic()+timeout
    while time.monotonic()<end:
        if pathlib.Path(path).exists():return
        time.sleep(.1)
    raise RuntimeError("fixture timeout: "+str(path))
with tempfile.TemporaryDirectory() as td:
    m,t=port(),port()
    db=str(pathlib.Path(td)/"mailbox.sqlite")
    relay=subprocess.Popen([sys.executable,str(here/"local-relay-fixture.py"),str(m),str(t),db],env=hostenv,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
    failures=[]
    def dev():
        try:b.device([str(q),str(armfixture)],armrunner,os.environ.copy(),armrun,f"ws://127.0.0.1:{m}/v1",f"tcp:127.0.0.1:{t}")
        except Exception as e:failures.append(("device",str(e)))
    try:
        for _ in range(100):
            try:
                with socket.create_connection(("127.0.0.1",m),timeout=.1):break
            except OSError:time.sleep(.1)
        else:raise RuntimeError("local relay not ready")
        thread=threading.Thread(target=dev);thread.start()
        wait(armrun/"transport-code",40)
        code=pathlib.Path(td)/"code";b.private_file(code,b.read_private(armrun/"transport-code",256))
        wait(armrun/"pair-qr.png",10)
        assert (armrun/"pair-qr.png").read_bytes().startswith(b"\x89PNG")
        pair=pathlib.Path(td)/"pair";metrics=pathlib.Path(td)/"metrics"
        def ctrl():
            try:b.client([str(here/"mikeos-assist")],hostrunner,hostenv,code,pair,metrics,f"ws://127.0.0.1:{m}/v1",f"tcp:127.0.0.1:{t}",False)
            except Exception as e:failures.append(("controller",str(e)))
        cthread=threading.Thread(target=ctrl);cthread.start()
        wait(metrics,45)
        first=metrics.stat().st_mtime_ns
        deadline=time.monotonic()+10
        while time.monotonic()<deadline and metrics.stat().st_mtime_ns<=first:time.sleep(.1)
        assert metrics.stat().st_mtime_ns>first and pair.exists()
        subprocess.run([str(here/"mikeos-assist"),"client","--pair",str(pair),"disconnect"],check=True,stdout=subprocess.DEVNULL)
        cthread.join(15);thread.join(15)
        assert not cthread.is_alive() and not pair.exists()
        assert not thread.is_alive() and not failures,failures
        assert not armrun.exists()
        print("PASS: exact ARM Fowl peer + ARM assistance service via localhost-only PAKE rendezvous; host client received pinned TLS metrics, one code, QR, clean disconnect")
    finally:
        b.STOP=True
        b.stop_child(relay)
