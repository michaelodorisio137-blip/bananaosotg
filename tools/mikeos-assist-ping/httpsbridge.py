#!/usr/bin/env python3
"""Explicitly owner-started HTTPS relay bridge, no arbitrary remote file/command access."""
import argparse,base64,contextlib,hashlib,http.client,json,os,pathlib,re,secrets,signal,socket,ssl,subprocess,sys,tempfile,time,urllib.error,urllib.parse,uuid
# Use exact existing RG DS Python wheel runtime, not downloads on device.
HERE=pathlib.Path(__file__).resolve().parent
sys.path.insert(0,str(HERE/"site"))
from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
from fowlbridge import private_file,read_private,qr_png
from ping_queue import get_config,save_config,envelope,CONFIG
RUN=pathlib.Path("/run/banana/mikeos-assist");LAST=pathlib.Path("/run/banana/mikeos-assist-last")
CORE="/usr/bin/mikeos-assist"
SALT=b"mikeos-assist-https-v1";MAX=400000;STOP=False;CUTOFF=1801440000 # 2027-02-01 00:00 UTC
def terminate(*_):
 global STOP
 STOP=True
for sig in (signal.SIGTERM,signal.SIGINT,signal.SIGHUP):signal.signal(sig,terminate)
def derive(secret,label,n=32):return HKDF(algorithm=hashes.SHA256(),length=n,salt=SALT,info=label.encode()).derive(secret)
def status(s,run=RUN,last=LAST):
 private_file(last,(s+"\n").encode())
 if run.is_dir():private_file(run/"transport-status",(s+"\n").encode())
def valid_url(url):
 u=urllib.parse.urlsplit(url)
 if u.scheme!="https" or not u.hostname or u.port not in (None,443) or u.username or u.password or u.query or u.fragment or u.path not in ("","/"):
  raise ValueError("Invalid HTTPS relay origin")
 return url.rstrip("/")
class Peer:
 def __init__(self,secret,role,url,ctx=None,fixture=False):
  self.role=role;self.other="controller" if role=="device" else "device"
  self.room=derive(secret,"room",16).hex();self.auth=derive(secret,role+"-auth").hex()
  self.auth_other=derive(secret,self.other+"-auth").hex()
  self.keys={c:AESGCM(derive(secret,c+"-enc")) for c in ("command","pulse","response","metrics")}
  self.seq={c:0 for c in self.keys};self.seen=self.seq.copy()
  self.url=url.rstrip("/") if fixture else valid_url(url)
  self.ctx=ctx or ssl.create_default_context(cafile="/etc/ssl/certs/ca-certificates.crt")
  self.connection=None
 def http(self,path,b,auth_override=None):
  data=json.dumps(dict(b,room=self.room,role=self.role),separators=(",",":")).encode()
  if len(data)>MAX+4096:raise ValueError("Envelope limit")
  # Reuse an exact-origin verified HTTPS connection to avoid a TLS handshake
  # per sample. No redirect support: auth never follows another origin.
  if self.connection is None:
   u=urllib.parse.urlsplit(self.url);self.connection=http.client.HTTPSConnection(u.hostname,u.port or 443,context=self.ctx,timeout=5)
  try:
   self.connection.request("POST","/api/v1/"+path,data,headers={"Authorization":"Bearer "+(auth_override or self.auth),"Content-Type":"application/json","Cache-Control":"no-store"})
   r=self.connection.getresponse();data=r.read(MAX*3+1)
   if len(data)>MAX*3:raise ValueError("Response limit")
   if r.status!=200:raise urllib.error.HTTPError(self.url,r.status,"Relay request failed",r.headers,None)
   return json.loads(data)
  except Exception:
   self.connection.close();self.connection=None;raise
 def register(self):
  h=lambda x:hashlib.sha256(x.encode()).hexdigest()
  return self.http("register",{"device_hash":h(self.auth),"controller_hash":h(self.auth_other)})
 def send(self,c,value):
  assert c in (("metrics","response") if self.role=="device" else ("command","pulse"))
  n=self.seq[c]+1;self.seq[c]=n
  plain=json.dumps(value,separators=(",",":")).encode()
  if len(plain)>280000:raise ValueError("Data limit")
  a=f"{c}:{self.room}:{n}".encode()
  enc=self.keys[c].encrypt(n.to_bytes(12,"big"),plain,a)
  return self.http("send",{"channel":c,"seq":n,"cipher":base64.b64encode(enc).decode()})
 def receive(self):
  x=self.http("receive",{});out={}
  for b in x.get("slots",[]):
   c,n=b.get("channel"),b.get("seq")
   if c not in (("command","pulse") if self.role=="device" else ("response","metrics")) or type(n) is not int or n<=self.seen[c] or n>2**48:continue
   enc=base64.b64decode(b["cipher"],validate=True)
   if len(enc)>MAX:raise ValueError("Cipher limit")
   a=f"{c}:{self.room}:{n}".encode()
   val=json.loads(self.keys[c].decrypt(n.to_bytes(12,"big"),enc,a));self.seen[c]=n;out[c]=val
  return out
 def close(self):
  with contextlib.suppress(Exception):self.http("disconnect",{})
  if self.connection:self.connection.close();self.connection=None
def core_call(cmd,action,body=None):
 return subprocess.run(cmd+[action],input=body,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,check=True,timeout=8).stdout
def clear_code(run):
 for path in [run/"transport-code",run/"pair-qr.png"]:
  with contextlib.suppress(FileNotFoundError):path.unlink()
def device(endpoint,core=CORE,run=RUN,last=LAST,peer_factory=None):
 if time.time()>=CUTOFF:status("Free relay window ended",run,last);return
 status("Starting private HTTPS relay",run,last)
 corep=None;peer=None;active=False
 try:
  with socket.socket() as s:s.bind(("127.0.0.1",0));port=s.getsockname()[1]
  corep=subprocess.Popen([core,"serve","--bind","127.0.0.1","--port",str(port)],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
  end=time.monotonic()+10
  while time.monotonic()<end and not (run/"pair.json").exists() and corep.poll() is None and not STOP:time.sleep(.1)
  if not (run/"pair.json").exists():raise RuntimeError("Local service failed")
  # Local core removes pair.json when authenticated; keep private in runtime directory.
  pair=run/"https-pair.json";private_file(pair,read_private(run/"pair.json"))
  cmd=[core,"client","--pair",str(pair)]
  secret=secrets.token_bytes(16);code=base64.urlsafe_b64encode(secret).decode().rstrip("=")
  peer=peer_factory(secret) if peer_factory else Peer(secret,"device",endpoint);secret=None
  for attempt in range(2):
   status("Connecting HTTPS relay "+str(attempt+1)+"/2",run,last)
   try:peer.register();break
   except Exception:
    if attempt:raise RuntimeError("HTTPS relay unavailable")
    time.sleep(1)
  private_file(run/"transport-code",(code+"\n").encode());private_file(run/"pair-qr.png",qr_png(code))
  queued=False
  config=get_config()
  if config:
   try:
    ticket=envelope(config,peer.room,code)
    ticket["session_auth"]=peer.auth
    queued=peer.http("ping",ticket,config["writer"]).get("queued") is True
   except Exception:pass
  code=None
  status("Waiting for chat approval" if queued else "Waiting for private code",run,last)
  created=time.monotonic();last_peer=created;last_metrics=0;seen_ids=set()
  while not STOP and corep.poll() is None and not (run/"stop").exists() and time.time()<CUTOFF:
   now=time.monotonic()
   if (active and now-last_peer>15) or (not active and now-created>180):break
   try:incoming=peer.receive()
   except urllib.error.HTTPError as e:
    if e.code in (401,410):break
    time.sleep(.5);continue
   except (OSError,ValueError):time.sleep(.5);continue
   pulse=incoming.get("pulse")
   if active and pulse=={"heartbeat":True}:last_peer=now
   x=incoming.get("command")
   if isinstance(x,dict) and isinstance(x.get("id"),str) and re.fullmatch(r"[0-9a-f-]{36}",x["id"]) and x["id"] not in seen_ids:
    ident=x["id"];seen_ids.add(ident)
    if len(seen_ids)>4096:break
    act=x.get("action");result={"error":"Unsupported request"}
    if act=="connect" and not active:
     try:
      result=json.loads(core_call(cmd,"connect"))
      active=True;last_peer=now;clear_code(run);status("Connected - private HTTPS",run,last)
     except Exception:result={"error":"Local authentication failed"}
    elif active and act=="enroll_ping" and set(x)=={"id","action","body"}:
     try:
      save_config(x["body"]);result={"enrolled":True};last_peer=now
     except Exception:result={"error":"Local enrollment failed"}
    elif active and act=="forget_ping" and set(x)=={"id","action"}:
     try:
      CONFIG.unlink(missing_ok=True);result={"forgotten":True};last_peer=now
     except Exception:result={"error":"Local revocation failed"}
    elif active and act in {"metrics","view","snapshot","top","bottom","input","disconnect"} and not (set(x)-{"id","action","body"}):
     last_peer=now
     try:
      data=core_call(cmd,act,json.dumps(x["body"]).encode() if act=="input" else None)
      if act in {"top","bottom"}:
       result={"image":base64.b64encode(data).decode()} if len(data)<=195000 else {"error":"Image too large"}
      else:result=json.loads(data)
     except Exception:result={"error":"Native request unavailable"}
    try:peer.send("response",{"id":ident,"result":result})
    except Exception:pass
    if act=="disconnect" and active:
     time.sleep(2);break
   if active and now-last_metrics>=1:
    try:peer.send("metrics",json.loads(core_call(cmd,"metrics")));last_metrics=now
    except Exception:pass
   time.sleep(.6 if active else .9)
 except RuntimeError as e:
  status(str(e),run,last);raise
 except Exception:
  status("Private HTTPS setup failed",run,last);raise
 else:status("Disconnected",run,last)
 finally:
  if run.is_dir():
   clear_code(run)
   with contextlib.suppress(Exception):private_file(run/"stop",b"stop\n")
  if corep is not None and corep.poll() is None:
   try:corep.wait(3)
   except subprocess.TimeoutExpired:corep.terminate();corep.wait(3)
  if peer:peer.close()
def main():
 p=argparse.ArgumentParser();p.add_argument("role",choices=["device"]);p.add_argument("--relay-file",default=str(HERE/"relay-url"));a=p.parse_args()
 try:device(pathlib.Path(a.relay_file).read_text().strip())
 except Exception:sys.exit(1)
if __name__=="__main__":main()
