#!/usr/bin/env python3
"""Temporary local-only phone entry for the Plaza key. No external requests."""
import argparse
import fcntl
import hmac
import html
import http.server
import ipaddress
import os
import re
import secrets
import socket
import signal
import stat
import struct
import time
import urllib.parse
from pathlib import Path

LIFETIME = 180
RFC1918 = [ipaddress.ip_network(x) for x in ("10.0.0.0/8","172.16.0.0/12","192.168.0.0/16")]

def wifi_private_ipv4():
    # Only active wireless interfaces; no public, tethered WAN, or loopback bind.
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
        for _,name in socket.if_nameindex():
            if not (name.startswith(("wlan","wlp","wifi")) or Path("/sys/class/net",name,"wireless").exists()):
                continue
            ifr=struct.pack("256s",name.encode()[:15])
            try:
                flags=struct.unpack_from("H",fcntl.ioctl(sock.fileno(),0x8913,ifr),16)[0]
                if not flags&1 or not flags&64: continue
                addr=socket.inet_ntoa(fcntl.ioctl(sock.fileno(),0x8915,ifr)[20:24])
                mask=socket.inet_ntoa(fcntl.ioctl(sock.fileno(),0x891b,ifr)[20:24])
                network=ipaddress.ip_network(f"{addr}/{mask}",strict=False)
                if any(network.subnet_of(n) for n in RFC1918):
                    return addr,network
            except (OSError,ValueError): pass
    raise RuntimeError("No private Wi-Fi interface")

def save_key(path,key):
    if not isinstance(key,str) or not 1<=len(key)<=1024 or any(not 33<=ord(c)<=126 for c in key):
        return False
    try:
        try: os.mkdir(path,0o700)
        except FileExistsError: pass
        directory=os.open(path,os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW|os.O_CLOEXEC)
        try:
            s=os.fstat(directory)
            if s.st_uid!=os.geteuid() or s.st_mode&0o077: return False
            tmp=".phone-key."+secrets.token_hex(12)
            fd=os.open(tmp,os.O_CREAT|os.O_EXCL|os.O_WRONLY|os.O_NOFOLLOW|os.O_CLOEXEC,0o600,dir_fd=directory)
            try:
                with os.fdopen(fd,"wb") as out:
                    out.write(key.encode("ascii"))
                    out.flush()
                    os.fsync(out.fileno())
                os.replace(tmp,"plaza.key",src_dir_fd=directory,dst_dir_fd=directory)
                os.fsync(directory)
                return True
            finally:
                try: os.unlink(tmp,dir_fd=directory)
                except FileNotFoundError: pass
        finally: os.close(directory)
    except OSError: return False

class LocalServer(http.server.HTTPServer):
    allow_reuse_address=False
    timeout=0.25
    def __init__(self,addr,network,state):
        super().__init__((addr,0),Handler)
        self.network=network
        self.state=state
        self.code=f"{secrets.randbelow(10**8):08d}"
        self.nonce=secrets.token_hex(24)
        self.expires=time.monotonic()+LIFETIME
        self.attempts=0
        self.result=None
        self.host=f"{addr}:{self.server_address[1]}"
    def verify_request(self,request,address):
        return not self.result and time.monotonic()<self.expires and ipaddress.ip_address(address[0]) in self.network
    def get_request(self):
        conn,addr=super().get_request()
        conn.settimeout(2)
        return conn,addr
    def handle_error(self,request,client_address):
        # Suppress exceptions, including any potentially secret request text.
        pass

class Handler(http.server.BaseHTTPRequestHandler):
    server_version="MikeOS"
    sys_version=""
    protocol_version="HTTP/1.0"
    def log_message(self,*args): pass
    def log_error(self,*args): pass
    def send_error(self,code,message=None,explain=None):
        self.page(code,"Request rejected.")
    def page(self,status,body):
        content=("<!doctype html><html lang=en><meta name=viewport content='width=device-width,initial-scale=1'>"
          "<meta charset=utf-8><title>MikeOS Plaza key</title><style>"
          "body{font:18px system-ui;margin:2rem auto;padding:0 1.2rem;max-width:38rem;color:#152033;background:#f0f5fb}"
          "h1{font-size:1.8rem}input,button{font:inherit;padding:.8rem;width:100%;box-sizing:border-box;margin:.4rem 0 1.1rem;"
          "border:1px solid #8797ac;border-radius:.5rem}button{background:#164abb;color:white;border:0;font-weight:bold}"
          ".warn{padding:1rem;border-radius:.6rem;background:#fff2ce}.fine{font-size:.9rem}"
          "</style><h1>MikeOS · Romhack Plaza</h1>"+body+"</html>").encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type","text/html; charset=utf-8")
        self.send_header("Content-Length",str(len(content)))
        self.send_header("Cache-Control","no-store, max-age=0")
        # On an HTML POST, no-referrer can make the browser serialize Origin as null.
        # Keep referrers local to this one origin, never sending them elsewhere.
        self.send_header("Referrer-Policy","same-origin")
        self.send_header("X-Content-Type-Options","nosniff")
        self.send_header("Content-Security-Policy","default-src 'none'; style-src 'unsafe-inline'; form-action 'self'; frame-ancestors 'none'; base-uri 'none'")
        self.end_headers()
        self.wfile.write(content)
    def valid(self):
        return self.path=="/" and self.headers.get("Host")==self.server.host and not self.server.result and time.monotonic()<self.server.expires
    def form(self,error=""):
        nonce=html.escape(self.server.nonce,quote=True)
        self.page(200,("<p class=warn><b>Trusted private Wi-Fi only.</b> This local HTTP connection is not encrypted. "
            "Do not enter your key on public or shared Wi-Fi.</p>"+error+
            "<form action='/' method=post autocomplete=off>"
            f"<input type=hidden name=nonce value='{nonce}'>"
            "<label for=code>8-digit code shown on MikeOS</label><input id=code name=code type=text inputmode=numeric pattern='[0-9]{8}' maxlength=8 required autocomplete=off>"
            "<label for=key>Private Plaza API key</label><input id=key name=key type=password maxlength=1024 required autocomplete=off autocapitalize=off spellcheck=false>"
            "<button type=submit>Save key to MikeOS</button></form>"
            "<p class=fine>The page closes automatically after one successful save or three minutes. Your original ROMs and saves are untouched.</p>"
            + ("<p class=fine>This device uses shared-format storage. The key stays private until the next reboot.</p>"
                if self.server.state==Path("/run/banana/plaza-private") else "")))
    def do_GET(self):
        if not self.valid(): self.page(404,"Page unavailable.");return
        self.form()
    def do_POST(self):
        if not self.valid(): self.page(404,"Page unavailable.");return
        # Privacy browsers may still suppress or serialize the original page's
        # Origin as null. Validate all non-opaque origins strictly; reject
        # explicit cross-origin fetch metadata before parsing the form.
        # For missing/opaque Origin the random per-server nonce and handheld
        # code below remain mandatory, in addition to exact Host + LAN peer.
        origins=self.headers.get_all("Origin",[])
        sites=self.headers.get_all("Sec-Fetch-Site",[])
        if (len(origins)>1 or (origins and origins[0] not in ("null",f"http://{self.server.host}"))
                or len(sites)>1 or (sites and sites[0]!="same-origin")):
            self.page(403,"Request rejected. Reopen the link from MikeOS and try again.");return
        if self.headers.get_content_type()!="application/x-www-form-urlencoded" or self.headers.get("Transfer-Encoding"):
            self.page(400,"Invalid form.");return
        try:
            n=int(self.headers.get("Content-Length","0"))
            if not 0<n<=4096: raise ValueError()
            raw=self.rfile.read(n)
            if len(raw)!=n: raise ValueError()
            fields=urllib.parse.parse_qs(raw.decode("ascii"),strict_parsing=True,max_num_fields=3,keep_blank_values=True)
            if set(fields)!={"nonce","code","key"} or any(len(x)!=1 for x in fields.values()): raise ValueError()
        except (ValueError,UnicodeError,OSError): self.page(400,"Invalid form.");return
        if not re.fullmatch("[0-9a-f]{48}",fields["nonce"][0]) or not hmac.compare_digest(fields["nonce"][0],self.server.nonce): self.page(403,"Form expired or stale. Open the current phone-entry page again.");return
        self.server.attempts+=1
        if not re.fullmatch("[0-9]{8}",fields["code"][0]) or not hmac.compare_digest(fields["code"][0],self.server.code):
            if self.server.attempts>=5:
                self.server.result="EXPIRED"
                self.page(403,"Too many attempts. Reopen phone entry on MikeOS.");return
            self.form("<p>Incorrect code. Check the handheld and try again.</p>");return
        # Check again after reading body, no writes after expiry.
        if time.monotonic()>=self.server.expires: self.server.result="EXPIRED";self.page(403,"Entry expired.");return
        if not save_key(self.server.state,fields["key"][0]):
            self.server.result="FAILED"
            self.page(500,"Could not save key. Reopen phone entry or use the handheld keyboard.");return
        self.server.result="SAVED"
        self.page(200,"<p><b>Saved.</b> You can close this page and return to Search Mods on MikeOS.</p>")

def main():
    p=argparse.ArgumentParser()
    p.add_argument("--state",required=True,type=Path)
    args=p.parse_args()
    try:
        addr,network=wifi_private_ipv4()
        with LocalServer(addr,network,args.state) as server:
            parent=os.getppid()
            signal.alarm(LIFETIME+2)  # absolute bound even if a local client slow-drips headers
            print("READY "+server.host+" "+server.code,flush=True)
            while not server.result and time.monotonic()<server.expires and os.getppid()==parent and parent>1:
                server.handle_request()
            print(server.result or "EXPIRED",flush=True)
    except (OSError,RuntimeError,ValueError):
        # Deliberately no details: a key is never printed.
        print("FAILED",flush=True)
        return 1
    return 0
if __name__=="__main__": raise SystemExit(main())

