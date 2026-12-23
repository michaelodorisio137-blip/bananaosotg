import os,pathlib,subprocess,sys,tempfile,time,socket,threading,json,ssl
here=pathlib.Path(__file__).resolve().parent;root=here.parent
sys.path.insert(0,str(root));import httpsbridge as b
run=pathlib.Path("/tmp/mikeos-assist-fixture/run")
def freeport():
 with socket.socket() as s:s.bind(("127.0.0.1",0));return s.getsockname()[1]
with tempfile.TemporaryDirectory() as tmp:
 d=pathlib.Path(tmp);crt=root/"arm-python/etc/ssl/certs/ca-certificates.crt"
 url=sys.argv[1].rstrip("/")
 assert url.startswith("https://")
 # Native executable wrapper routes Go fixture to exact ARM64 QEMU.
 exe=d/"core";exe.write_text("#!/bin/sh\nexec "+str(root/"qemu/usr/bin/qemu-aarch64")+" "+str(root/"assist-fowl-fixture-arm64")+' "$@"\n');exe.chmod(0o755)
 ctx=ssl.create_default_context(cafile=str(crt));errors=[]
 armroot=root/"arm-python";q=root/"qemu/usr/bin/qemu-aarch64"
 pycode="import ssl, pathlib, sys, httpsbridge as b; url,core,ca,last=sys.argv[1:];ctx=ssl.create_default_context(cafile=ca);b.device(url,core,pathlib.Path('/tmp/mikeos-assist-fixture/run'),pathlib.Path(last),lambda secret:b.Peer(secret,'device',url,ctx))"
 argv=[str(q),"-L",str(armroot),"-E","PYTHONHOME="+str(armroot/"usr"),"-E","PYTHONPATH="+str(armroot/"assist-site")+":"+str(root),"-E","LD_LIBRARY_PATH="+str(armroot/"usr/lib")+":"+str(armroot/"lib"),str(armroot/"usr/bin/python3.14"),"-c",pycode,url,str(exe),str(crt),str(d/"last")]
 def dev():
  try:
   qproc=subprocess.run(argv,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=120)
   if qproc.returncode:errors.append("ARM Python bridge exit "+str(qproc.returncode))
  except Exception as e:errors.append(type(e).__name__)
 try:
  thread=threading.Thread(target=dev);thread.start()
  deadline=time.monotonic()+40
  while not (run/"transport-code").exists() and thread.is_alive() and time.monotonic()<deadline:time.sleep(.1)
  assert (run/"transport-code").exists(),errors
  code=b.read_private(run/"transport-code",128).decode().strip()
  env=os.environ.copy();env.pop("NODE_EXTRA_CA_CERTS",None)
  x=subprocess.run(["node",str(here/"live-browser.mjs")],input=json.dumps({"code":code,"url":url}).encode(),env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=95)
  print(x.stdout.decode().strip(),flush=True);assert x.returncode==0,"Hosted browser fixture failed (no raw logs)";print("Exact shipped ARM Python 3.14 bridge completed",flush=True)
  thread.join(10);assert not thread.is_alive() and not errors,errors
  assert not run.exists()
 finally:
  b.STOP=True
