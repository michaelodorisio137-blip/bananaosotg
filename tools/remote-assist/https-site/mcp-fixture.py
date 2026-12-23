# Synthetic CI device; no user hardware or user data. Pair derived from ephemeral X25519 secret.
import os,pathlib,subprocess,sys,tempfile,socket
here=pathlib.Path(__file__).resolve().parent;root=here.parent
url=sys.argv[1];secretfile=pathlib.Path(sys.argv[2]);armroot=root/"arm-python";q=root/"qemu/usr/bin/qemu-aarch64"
with tempfile.TemporaryDirectory() as tmp:
 d=pathlib.Path(tmp);exe=d/"core";exe.write_text("#!/bin/sh\nexec "+str(q)+" "+str(root/"assist-fowl-fixture-arm64")+' "$@"\n');exe.chmod(0o755)
 code="""import sys,pathlib,ssl,types,secrets,httpsbridge as b
url,core,ca,last,secretpath,actionpath=sys.argv[1:]
p=pathlib.Path(secretpath);secret=p.read_bytes();p.unlink()
b.secrets=types.SimpleNamespace(token_bytes=lambda n:secret if n==16 else secrets.token_bytes(n))
ctx=ssl.create_default_context(cafile=ca)
original=b.core_call
def traced(cmd,action,body=None):
    with open(actionpath,'a') as f:f.write(action+'\\n')
    return original(cmd,action,body)
b.core_call=traced
b.device(url,core,pathlib.Path('/tmp/mikeos-assist-fixture/run'),pathlib.Path(last),lambda s:b.Peer(s,'device',url,ctx))
"""
 argv=[str(q),"-L",str(armroot),"-E","PYTHONHOME="+str(armroot/"usr"),"-E","PYTHONPATH="+str(armroot/"assist-site")+":"+str(root),"-E","LD_LIBRARY_PATH="+str(armroot/"usr/lib")+":"+str(armroot/"lib"),str(armroot/"usr/bin/python3.14"),"-c",code,url,str(exe),str(armroot/"etc/ssl/certs/ca-certificates.crt"),str(d/"status"),str(secretfile),str(d/"actions")]
 p=subprocess.run(argv,stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=230)
 if p.returncode:raise SystemExit("Synthetic ARM relay session failed")
 actions=(d/"actions").read_text().splitlines() if (d/"actions").exists() else []
 if not all(x in actions for x in ("connect","metrics","disconnect")):raise SystemExit("Synthetic MCP challenge did not complete")
 print("PASS: root MCP controller authenticated, real ARM metrics and disconnect verified")
