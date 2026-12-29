#!/usr/bin/env python3
"""Only the explicitly requested, pinned Test Data Pack can move into MikeOS.

Reuses the existing encrypted Connect room, inbox enrollment, one-use pairing
ticket and scoped command/response slots. It never starts the native assistance
server and has NO input, screen, metrics, shell or outbound file method.
"""
import argparse,base64,contextlib,hashlib,hmac,json,os,pathlib,re,secrets,stat,sys,time,urllib.error
import httpsbridge as relay
from fowlbridge import private_file,read_private,qr_png
from ping_queue import get_config,envelope
PACK_BYTES=450165
PACK_SHA="4643b690f162076bc95f94f96c6a2429143d20b198576e8303b75b430fa68741"
CHUNK=48*1024
HERE=pathlib.Path(__file__).resolve().parent
PREFIX=pathlib.Path("/run/banana")
def valid_request(n):return isinstance(n,str) and re.fullmatch(r"[0-9a-f]{32}",n) is not None
def validate_dir(path,nonce):
 if not valid_request(nonce):raise ValueError("Bad request")
 s=path.lstat()
 if not stat.S_ISDIR(s.st_mode) or s.st_uid!=os.geteuid() or s.st_mode&0o077:raise ValueError("Unsafe request directory")
 if read_private(path/"request",64)!=nonce.encode():raise ValueError("No local request")
def requested(path,nonce):
 try:validate_dir(path,nonce);return not (path/"cancel").exists()
 except (OSError,ValueError,RuntimeError):return False
class Receiver:
 def __init__(self,run,nonce):
  validate_dir(run,nonce)
  self.run,self.nonce=run,nonce
  self.data=bytearray();self.next=0;self.active=False;self.done=False
 def result(self,ok=True,**extra):return dict(ok=ok,request=self.nonce,**extra)
 def handle(self,x):
  # Local Receive button authorization and exact per-request nonce are
  # checked on every message, not merely at connection setup.
  if not requested(self.run,self.nonce):return {"error":"Local request cancelled"}
  if self.done:return {"error":"Transfer already ended"}
  act=x.get("action")
  if act=="connect" and not self.active and set(x)=={"id","action"}:
   self.active=True
   return self.result(connected=True,scope="test-data-pack",bytes=PACK_BYTES,sha256=PACK_SHA,chunk_bytes=CHUNK)
  if not self.active:return {"error":"Owner approval required"}
  if act=="disconnect" and set(x)=={"id","action"}:
   self.data.clear();self.done=True;return self.result(cancelled=True)
  if act=="testpack_chunk" and set(x)=={"id","action","body"}:
   b=x["body"]
   if not isinstance(b,dict) or set(b)!={"request","index","data"} or b["request"]!=self.nonce or type(b["index"]) is not int or not isinstance(b["data"],str):
    return {"error":"Invalid chunk request"}
   i=b["index"]
   if i<0 or i*CHUNK>=PACK_BYTES or len(b["data"])>4*((CHUNK+2)//3):return {"error":"Chunk bounds"}
   try:raw=base64.b64decode(b["data"],validate=True)
   except (ValueError,TypeError):return {"error":"Invalid chunk encoding"}
   if len(raw)!=min(CHUNK,PACK_BYTES-i*CHUNK):return {"error":"Chunk length"}
   if i<self.next:
    if not hmac.compare_digest(raw,self.data[i*CHUNK:i*CHUNK+len(raw)]):return {"error":"Chunk conflict"}
    return self.result(next=self.next,received=len(self.data))
   if i!=self.next:return {"error":"Out of order", "next":self.next}
   self.data.extend(raw);self.next+=1
   return self.result(next=self.next,received=len(self.data))
  if act=="testpack_finish" and set(x)=={"id","action","body"} and x["body"]=={"request":self.nonce}:
   if len(self.data)!=PACK_BYTES:return {"error":"Incomplete transfer","received":len(self.data)}
   if not hmac.compare_digest(hashlib.sha256(self.data).hexdigest(),PACK_SHA):
    self.data.clear();self.done=True;return {"error":"Pack SHA-256 mismatch"}
   # Publish to the local, owner-created private directory only. The UI
   # separately validates the complete ZIP and each exact manifest entry.
   if not requested(self.run,self.nonce):return {"error":"Local request cancelled"}
   private_file(self.run/"payload.zip",self.data)
   if not requested(self.run,self.nonce):
    (self.run/"payload.zip").unlink(missing_ok=True);self.data.clear();self.done=True
    return {"error":"Local request cancelled"}
   private_file(self.run/"ready",self.nonce.encode());self.data.clear();self.done=True
   return self.result(verified=True,bytes=PACK_BYTES,sha256=PACK_SHA)
  return {"error":"Unsupported data-only request"}
def run_transfer(run,nonce,endpoint,peer_factory=None,fixture=False,approval_timeout=180,active_timeout=180,idle_timeout=30):
 receive=Receiver(run,nonce);peer=None;status=lambda s:private_file(run/"status",s.encode())
 completed=False
 try:
  if time.time()>=relay.CUTOFF:status("Free relay window ended");return
  status("Connecting private data relay")
  secret=secrets.token_bytes(16);code=base64.urlsafe_b64encode(secret).decode().rstrip("=")
  peer=peer_factory(secret) if peer_factory else relay.Peer(secret,"device",endpoint);secret=None
  if not requested(run,nonce):return
  peer.register()
  private_file(run/"transport-code",(code+"\n").encode())
  if not fixture:
   cfg=get_config();queued=False
   if cfg:
    try:
     ticket=envelope(cfg,peer.room,code);ticket["session_auth"]=peer.auth
     queued=peer.http("ping",ticket,cfg["writer"]).get("queued") is True
    except Exception:pass
   status("Waiting for chat approval" if queued else "Waiting for private code")
  else:status("Waiting for chat approval")
  code=None
  started=time.monotonic();active_at=0;last=started;seen_ids=set()
  while not relay.STOP and requested(run,nonce) and time.time()<relay.CUTOFF:
   now=time.monotonic()
   if (not receive.active and now-started>approval_timeout) or (receive.active and (now-last>idle_timeout or now-active_at>active_timeout)):break
   try:messages=peer.receive()
   except urllib.error.HTTPError as e:
    if e.code in (401,410):break
    time.sleep(.4);continue
   except (OSError,ValueError):time.sleep(.4);continue
   if receive.active and messages.get("pulse")=={"heartbeat":True}:last=now
   x=messages.get("command")
   if isinstance(x,dict) and isinstance(x.get("id"),str) and re.fullmatch("[0-9a-f-]{36}",x["id"]) and x["id"] not in seen_ids:
    ident=x["id"];seen_ids.add(ident)
    if len(seen_ids)>64:break
    was_active=receive.active
    result=receive.handle(x)
    if receive.active and not was_active:
     active_at=last=now;(run/"transport-code").unlink(missing_ok=True);status("Approved — receiving test data")
    if receive.active:last=now
    if x.get("action")=="testpack_chunk" and result.get("ok"):
     private_file(run/"progress",str(result["received"]).encode());status("Receiving verified-size test data")
    if result.get("verified"):completed=True;status("Data received and verified")
    try:peer.send("response",{"id":ident,"result":result})
    except Exception:pass
    if receive.done:
     # Keep final encrypted ACK briefly visible; the payload is only
     # local and remains owned by the UI until its installer completes.
     time.sleep(3 if completed else 1)
     break
   time.sleep(.4 if receive.active else .6)
  if not completed:status("Cancelled or expired — no pack installed")
 except Exception:
  with contextlib.suppress(Exception):status("Private data connection failed")
 finally:
  receive.data.clear()
  with contextlib.suppress(Exception):(run/"transport-code").unlink(missing_ok=True)
  if not completed:
   for n in ("ready","payload.zip"):
    with contextlib.suppress(Exception):(run/n).unlink(missing_ok=True)
  if peer:peer.close()
def main():
 p=argparse.ArgumentParser();p.add_argument("request");a=p.parse_args()
 if not valid_request(a.request):return 1
 run=PREFIX/("mikeos-testpack-"+a.request)
 try:
  # A regular assistance pending/active room cannot be displaced by
  # a new data-only request. The UI separately checks this before start.
  validate_dir(run,a.request)
  if relay.RUN.exists():private_file(run/"status",b"Disconnect regular assistance first");return 1
  run_transfer(run,a.request,(HERE/"relay-url").read_text().strip())
 except Exception:return 1
 return 0
if __name__=="__main__":sys.exit(main())
