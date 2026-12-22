import json
import tempfile
from pathlib import Path
from plaza import *

def fixture(key, url, cap):
    assert key == "fixture" and url.startswith("https://romhackplaza.org/")
    if "/entries/search?" in url:
        assert "search=Test" in url
        data = [{"id":1}, {"id":2}]
    elif url.endswith("/entries/1"):
        data = {"id":1, "title":"Test patch", "hashes":[{"sha1":digest.upper()}]}
    elif url.endswith("/entries/2"):
        data = {"id":2, "title":"Wrong revision", "hashes":[{"sha1":"0"*40}]}
    elif url.endswith(uuid):
        data = {"file_uuid":uuid, "filename":"fixture.ips", "filesize":len(patch),
                "download":"https://romhackplaza.org/signed?abc"}
    elif url.endswith("/signed?abc"):
        return patch
    else:
        raise AssertionError(url)
    return json.dumps({"ok":True,"data":data}).encode()

with tempfile.TemporaryDirectory() as tmp:
    rom = Path(tmp)/"Test.gba"
    rom.write_bytes(b"fixture")
    digest=identity(rom)
    key=Path(tmp)/"key"
    key.write_text("fixture")
    key.chmod(0o600)
    patch=b"PATCHEOF"
    uuid="aaaaaaaa-cccc-4444-8888-555555555555"
    assert matches(read_key(key), "Test", digest, fixture)==[(1,"Test patch")]
    assert fetch_verified("fixture",1,uuid,digest,fixture)==(".ips",patch)
    try:
        fetch_verified("fixture",2,uuid,digest,fixture)
    except ValueError as e:
        assert "revision" in str(e)
    else:
        raise AssertionError("matched wrong revision")
    key.chmod(0o644)
    try:
        read_key(key)
    except ValueError:
        pass
    else:
        raise AssertionError("read insecure API key")
print("PASS: private key permissions, exact matching, download fixture, wrong revision refusal")
with tempfile.TemporaryDirectory() as tmp:
    key_path=Path(tmp)/"key"
    set_key(key_path,b"fixture")
    assert read_key(key_path)=="fixture"
    assert cached_verified(tmp,lambda:"fixture",1,uuid,digest,fixture)==(".ips",patch)
    def unavailable(*_):
        raise AssertionError("cached patch should not access network or key")
    assert cached_verified(tmp,unavailable,1,uuid,digest,unavailable)==(".ips",patch)
print("PASS: private atomic key file and offline exact-revision patch cache")

assert not exact_hash({"hashes":[{"sha1":digest},{"sha1":"0"*40}]},digest)
