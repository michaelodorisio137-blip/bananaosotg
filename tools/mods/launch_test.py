import sys
import tempfile
from pathlib import Path
from launch import launch
from plaza import identity
import json

with tempfile.TemporaryDirectory() as public, tempfile.TemporaryDirectory() as runtime:
    root=Path(public)
    orig=root/"Example.gba"
    orig.write_bytes(b"abc")
    (root/"Example.sav").write_bytes(b"original save")
    digest=identity(orig)
    uuid="bbbbbbbb-cccc-4444-8888-555555555555"
    delta=b"PATCH\0\0\x01\0\x01ZEOF"
    def request(key,url,cap):
        if url.endswith("/entries/1"):
            data={"id":1,"hashes":[{"sha1":digest}]}
        elif url.endswith(uuid):
            data={"file_uuid":uuid,"filename":"game.ips","filesize":len(delta),"download":"https://romhackplaza.org/signed"}
        elif url.endswith("/signed"):
            return delta
        else:
            raise AssertionError(url)
        return json.dumps({"ok":True,"data":data}).encode()
    child="from pathlib import Path; import sys; assert Path(sys.argv[1]).read_bytes() == b'aZc'; (Path(sys.argv[2])/'slot.sav').write_bytes(b'mod save')"
    def args(exe, rom, save):
        return [exe,"-c",child,str(rom),str(save)]
    dec=sys.argv[1]
    assert launch(orig,"Example",lambda:"fixture",1,uuid,root/"modstate",runtime,sys.executable,args,request,dec)==0
    assert orig.read_bytes()==b"abc"
    assert (root/"Example.sav").read_bytes()==b"original save"
    assert (root/"modstate"/"saves"/f"{digest}-1-{uuid}"/"slot.sav").read_bytes()==b"mod save"
    assert not list(Path(runtime).iterdir())
print("PASS: actual launched child receives verified patched ROM, isolated save directory, and runtime files removed")
