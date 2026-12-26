"""Write-only enrolled inbox and sealed, one-use pairing ticket."""
import base64, hashlib, json, os, pathlib, re, secrets, tempfile, time
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey, X25519PublicKey
from cryptography.hazmat.primitives.ciphers.aead import AESGCM
from cryptography.hazmat.primitives.kdf.hkdf import HKDF
CONFIG=pathlib.Path("/data/banana/ssh/mikeos-assist-ping.json")
def valid_hex(s,n):return isinstance(s,str) and re.fullmatch("[0-9a-f]{%s}"%n,s) is not None
def verify(v):
 if not isinstance(v,dict) or set(v)!={"mailbox","writer","public_key"} or not all(valid_hex(v[k],n) for k,n in [("mailbox",32),("writer",64),("public_key",64)]):raise ValueError("Invalid enrollment")
 X25519PublicKey.from_public_bytes(bytes.fromhex(v["public_key"]))
 return v
def get_config(path=CONFIG):
 try:
  fd=os.open(path,os.O_RDONLY|os.O_NOFOLLOW)
  with os.fdopen(fd,"rb") as f:raw=f.read(1025)
  if len(raw)>1024:return None
  return verify(json.loads(raw))
 except (OSError,ValueError):return None
def save_config(v,path=CONFIG):
 verify(v);path.parent.mkdir(mode=0o700,parents=True,exist_ok=True)
 fd,tmp=tempfile.mkstemp(prefix=".mikeos-assist-ping-",dir=path.parent)
 try:
  os.fchmod(fd,0o600)
  with os.fdopen(fd,"w") as f:json.dump(v,f,separators=(",",":"));f.flush();os.fsync(f.fileno())
  os.replace(tmp,path)
  d=os.open(path.parent,os.O_RDONLY|os.O_DIRECTORY)
  try:os.fsync(d)
  finally:os.close(d)
 finally:
  if os.path.exists(tmp):os.unlink(tmp)
def key(shared,mailbox,room,nonce):
 return HKDF(algorithm=hashes.SHA256(),length=32,salt=bytes.fromhex(mailbox),info=("mikeos-ping-v1:"+room+":"+nonce).encode()).derive(shared)
def envelope(v,room,code):
 verify(v)
 if not valid_hex(room,32) or not isinstance(code,str) or not re.fullmatch(r"[A-Za-z0-9_-]{22}",code):raise ValueError("Invalid session")
 nonce=secrets.token_hex(16);iv=secrets.token_bytes(12)
 eph=X25519PrivateKey.generate();pub=eph.public_key().public_bytes(serialization.Encoding.Raw,serialization.PublicFormat.Raw)
 shared=eph.exchange(X25519PublicKey.from_public_bytes(bytes.fromhex(v["public_key"])))
 aad=("mikeos-ping-v1:"+v["mailbox"]+":"+room+":"+nonce).encode()
 plain=json.dumps({"code":code,"room":room,"nonce":nonce},separators=(",",":")).encode()
 cipher=AESGCM(key(shared,v["mailbox"],room,nonce)).encrypt(iv,plain,aad)
 return {"mailbox":v["mailbox"],"room":room,"nonce":nonce,"cipher":base64.b64encode(pub+iv+cipher).decode()}
def open_ticket(private,mailbox,p):
 if not valid_hex(mailbox,32) or not valid_hex(p.get("room"),32) or not valid_hex(p.get("nonce"),32) or p.get("expires",0)<=int(time.time()):raise ValueError("Expired or invalid ticket")
 r,n=p["room"],p["nonce"];raw=base64.b64decode(p["cipher"],validate=True)
 if not 60<=len(raw)<=768:raise ValueError("Invalid ticket")
 shared=private.exchange(X25519PublicKey.from_public_bytes(raw[:32]))
 aad=("mikeos-ping-v1:"+mailbox+":"+r+":"+n).encode()
 v=json.loads(AESGCM(key(shared,mailbox,r,n)).decrypt(raw[32:44],raw[44:],aad))
 if v.get("room")!=r or v.get("nonce")!=n or not re.fullmatch(r"[A-Za-z0-9_-]{22}",v.get("code","")):raise ValueError("Invalid ticket data")
 return v["code"]
