import os,pathlib,subprocess,sys,tempfile,time,socket,threading,json,ssl
here=pathlib.Path(__file__).resolve().parent;root=here.parent
sys.path.insert(0,str(root));import httpsbridge as b
run=pathlib.Path("/tmp/mikeos-assist-fixture/run")
def freeport():
 with socket.socket() as s:s.bind(("127.0.0.1",0));return s.getsockname()[1]
with tempfile.TemporaryDirectory() as tmp:
 d=pathlib.Path(tmp);crt=d/"crt";key=d/"key"
 subprocess.run(["openssl","req","-x509","-newkey","rsa:2048","-nodes","-days","1","-subj","/CN=localhost","-addext","subjectAltName=DNS:localhost,IP:127.0.0.1","-keyout",key,"-out",crt],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,check=True)
 port=freeport();url="https://localhost:"+str(port)
 server=subprocess.Popen(["node",str(here/"local-server.mjs"),str(port),crt,key],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
 # Native executable wrapper routes Go fixture to exact ARM64 QEMU.
 exe=d/"core";exe.write_text("#!/bin/sh\nexec "+str(root/"qemu/usr/bin/qemu-aarch64")+" "+str(root/"assist-fowl-fixture-arm64")+' "$@"\n');exe.chmod(0o755)
 ctx=ssl.create_default_context(cafile=str(crt));errors=[]
 armroot=root/"arm-python";q=root/"qemu/usr/bin/qemu-aarch64"
 pycode="import ssl, pathlib, sys, httpsbridge as b; url,core,ca,last=sys.argv[1:];ctx=ssl.create_default_context(cafile=ca);b.device(url,core,pathlib.Path('/tmp/mikeos-assist-fixture/run'),pathlib.Path(last),lambda secret:b.Peer(secret,'device',url,ctx,True))"
 argv=[str(q),"-L",str(armroot),"-E","PYTHONHOME="+str(armroot/"usr"),"-E","PYTHONPATH="+str(armroot/"assist-site")+":"+str(root),"-E","LD_LIBRARY_PATH="+str(armroot/"usr/lib")+":"+str(armroot/"lib"),str(armroot/"usr/bin/python3.14"),"-c",pycode,url,str(exe),str(crt),str(d/"last")]
 def dev():
  try:
   qproc=subprocess.run(argv,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=45)
   if qproc.returncode:errors.append("ARM Python bridge exit "+str(qproc.returncode)+": "+qproc.stderr.decode()[-800:])
  except Exception as e:errors.append(type(e).__name__)
 try:
  time.sleep(.4);thread=threading.Thread(target=dev);thread.start()
  deadline=time.monotonic()+20
  while not (run/"transport-code").exists() and thread.is_alive() and time.monotonic()<deadline:time.sleep(.1)
  assert (run/"transport-code").exists(),errors
  code=b.read_private(run/"transport-code",128).decode().strip()
  env=os.environ.copy();env["NODE_EXTRA_CA_CERTS"]=str(crt)
  x=subprocess.run(["node",str(here/"browser-test.mjs")],input=json.dumps({"code":code,"url":url}).encode(),env=env,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=45)
  assert x.returncode==0,x.stderr.decode();print(x.stdout.decode().strip()+', exact shipped ARM Python 3.14 bridge')
  thread.join(10);assert not thread.is_alive() and not errors,errors
  assert not run.exists()
 finally:
  b.STOP=True;server.terminate();server.wait()
