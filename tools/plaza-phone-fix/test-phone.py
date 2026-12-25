#!/usr/bin/env python3
"""No real key/test network; exercise actual HTTP handler on loopback only."""
import importlib.util
import ipaddress
import os
from pathlib import Path
import re
import stat
import tempfile
import threading
import time
import urllib.request
import urllib.error
import urllib.parse
spec=importlib.util.spec_from_file_location("phone_entry",Path(__file__).with_name("phone-entry.py"))
m=importlib.util.module_from_spec(spec);spec.loader.exec_module(m)
fixture="fixture-only-not-a-real-key"
with tempfile.TemporaryDirectory() as d:
    state=Path(d)/"rom-mods"
    with m.LocalServer("127.0.0.1",ipaddress.ip_network("127.0.0.0/8"),state) as server:
        thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
        url="http://"+server.host+"/"
        def req(data=None,headers={}):
            if data is not None:data=urllib.parse.urlencode(data).encode()
            r=urllib.request.Request(url,data=data,headers=headers)
            try:
                with urllib.request.urlopen(r,timeout=2) as x:return x.status,x.read(),x.headers
            except urllib.error.HTTPError as e:return e.code,e.read(),e.headers
        status,page,headers=req()
        assert status==200 and b"not encrypted" in page and headers["Cache-Control"].startswith("no-store") and headers["Referrer-Policy"]=="same-origin"
        nonce=re.search(b"name=nonce value='([0-9a-f]+)'",page).group(1).decode()
        options={"nonce":nonce,"code":server.code,"key":fixture}
        assert req(options,{"Origin":"https://malicious.invalid"})[0]==403
        assert req(options,{"Origin":"null","Sec-Fetch-Site":"cross-site"})[0]==403
        assert req(options,{"Sec-Fetch-Site":"same-site"})[0]==403
        assert req(dict(options,nonce="bad"),{"Origin":"null"})[0]==403
        assert not state.exists()
        assert req(options,{"Host":"evil.invalid"})[0]==404
        assert req(dict(options,nonce="bad"))[0]==403
        wrong="00000000" if server.code!="00000000" else "00000001"
        assert req(dict(options,code=wrong))[0]==200
        assert not state.exists()
        status,body,_=req(options,{"Origin":"null"})
        assert status==200 and b"Saved." in body and fixture.encode() not in body
        assert server.result=="SAVED" and server.attempts==2
        assert (state/"plaza.key").read_text()==fixture
        assert stat.S_IMODE(state.stat().st_mode)==0o700
        assert stat.S_IMODE((state/"plaza.key").stat().st_mode)==0o600
        assert list(state.iterdir())==[state/"plaza.key"]
        # Server denies subsequent requests even while test serve_forever remains.
        assert not server.verify_request(None,("127.0.0.1",1))
        server.shutdown();thread.join()
    # Existing owner-only key is replaced atomically; invalid input preserves it.
    assert m.save_key(state,"replacement-fixture")
    assert not m.save_key(state,"bad key") and (state/"plaza.key").read_text()=="replacement-fixture"
    # Directory symlinks and public directories are denied.
    bad=Path(d)/"bad";bad.symlink_to(state,target_is_directory=True)
    assert not m.save_key(bad,"fixture")
    os.chmod(state,0o755)
    assert not m.save_key(state,"fixture")
    os.chmod(state,0o700)
    # Replace symlink safely without writing pointed file.
    victim=Path(d)/"victim";victim.write_text("untouched")
    (state/"plaza.key").unlink();(state/"plaza.key").symlink_to(victim)
    assert m.save_key(state,"safe-fixture") and victim.read_text()=="untouched" and not (state/"plaza.key").is_symlink()
    with m.LocalServer("127.0.0.1",ipaddress.ip_network("127.0.0.0/28"),state) as server:
        assert not server.verify_request(None,("127.0.0.20",9))
        server.expires=time.monotonic()-1
        assert not server.verify_request(None,("127.0.0.1",9))
# Verify successful same-origin POST independently on fresh session; older
# browsers without Origin were covered by the original fixture.
for mode in ("same-origin","absent"):
 with tempfile.TemporaryDirectory() as d:
    state=Path(d)/"rom-mods"
    with m.LocalServer("127.0.0.1",ipaddress.ip_network("127.0.0.0/8"),state) as server:
        t=threading.Thread(target=server.serve_forever,daemon=True);t.start()
        url="http://"+server.host+"/"
        try:
            with urllib.request.urlopen(url,timeout=2) as resp: page=resp.read()
            nonce=re.search(b"name=nonce value='([0-9a-f]+)'",page).group(1).decode()
            fields={"nonce":nonce,"code":server.code,"key":fixture}
            h={"Origin":"http://"+server.host,"Sec-Fetch-Site":"same-origin"} if mode=="same-origin" else {}
            with urllib.request.urlopen(urllib.request.Request(url,data=urllib.parse.urlencode(fields).encode(),headers=h),timeout=2) as resp:
                assert b"Saved." in resp.read()
            assert (state/"plaza.key").read_text()==fixture
        finally:
            server.shutdown();t.join()
print("PASS actual HTTP form, trusted-network scope, code+nonce, origin/host/expiry, one save, atomic 0600, no key in response")

