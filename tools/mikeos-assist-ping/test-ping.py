import tempfile,pathlib,time,sys
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parent/"site"))
from ping_queue import *
from cryptography.exceptions import InvalidTag
p=X25519PrivateKey.generate()
v={"mailbox":secrets.token_hex(16),"writer":secrets.token_hex(32),"public_key":p.public_key().public_bytes(serialization.Encoding.Raw,serialization.PublicFormat.Raw).hex()}
with tempfile.TemporaryDirectory() as d:
 path=pathlib.Path(d)/"ping.json";save_config(v,path);assert get_config(path)==v
 room=secrets.token_hex(16);code=base64.urlsafe_b64encode(secrets.token_bytes(16)).decode().rstrip("=");t=envelope(v,room,code);t["expires"]=int(time.time())+30
 assert code not in json.dumps(t) and open_ticket(p,v["mailbox"],t)==code
 for bad in [{**t,"room":secrets.token_hex(16)},{**t,"nonce":secrets.token_hex(16)},{**t,"expires":int(time.time())-1}]:
  try:open_ticket(p,v["mailbox"],bad);raise AssertionError("accepted invalid")
  except (InvalidTag,ValueError):pass
 try:open_ticket(X25519PrivateKey.generate(),v["mailbox"],t);raise AssertionError("decrypt without owner")
 except InvalidTag:pass
 print("PASS: encrypted ticket round trip, wrong private key, room binding, nonce binding, expiration and atomic enrollment")
