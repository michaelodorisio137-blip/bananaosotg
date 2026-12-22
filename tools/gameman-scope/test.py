#!/usr/bin/env python3
from pathlib import Path
from types import SimpleNamespace
import ast, subprocess, sys, tempfile, os
root=Path(sys.argv[1]);s=(root/"usr/libexec/banana/run-gameman").read_text();c=(root/"usr/share/azeez-cart/cartridge.py").read_text()
subprocess.run(["sh","-n",str(root/"usr/libexec/banana/run-gameman")],check=True)
tree=ast.parse(c)
helper=next(n for n in tree.body if isinstance(n,ast.FunctionDef) and n.name=="standalone_display_env")
code=compile(ast.Module(body=[helper],type_ignores=[]),"<actual scoped helper>","exec")
class FakePath:
    present=False
    def __init__(self,p):self.p=p
    def __str__(self):return self.p
    def __truediv__(self,n):return FakePath(self.p+"/"+n)
    def is_file(self):return self.present
ns={"Path":FakePath};exec(code,ns);scope=ns["standalone_display_env"]
env={"LD_LIBRARY_PATH":"/stock","AZ_GB_CAMERA_DIR":"/camera","AZ_SLOT2_ROM":"unchanged"}
stock=env.copy()
for present in (False,True):
    FakePath.present=present
    real=scope(["/usr/bin/gameman","game.gbc"],env)
    assert real["MIKEOS_SAFE_DUAL_SDL"]==str(int(present))
    assert real["LD_LIBRARY_PATH"]==("/usr/libexec/banana/dual-display-sdl:/stock" if present else "/stock")
    assert real["AZ_GB_CAMERA_DIR"]=="/camera"
    for cmd in (["/usr/libexec/banana/run-retroarch","mgba_integer"],["/usr/libexec/banana/run-bananads"],["/usr/bin/t2mgba"]):
        assert scope(cmd,env) is env
    assert scope(["/usr/bin/gameman"],env,eligible=False) is env
    assert env==stock
# Test the exact generated shell function, transplant paths into a fixture.
fn=s.split("run_gameman_scoped() {",1)[1].split("\n}",1)[0]
with tempfile.TemporaryDirectory() as tmp:
    p=Path(tmp);lib=p/"private";lib.mkdir()
    game=p/"gameman";game.write_text('#!/bin/sh\nprintf "game:%s:%s:%s\\n" "$MIKEOS_SAFE_DUAL_SDL" "$LD_LIBRARY_PATH" "$1"\n');game.chmod(0o755)
    fn=fn.replace("/usr/libexec/banana/dual-display-sdl",str(lib)).replace("/usr/bin/gameman",str(game))
    prog="run_gameman_scoped() {"+fn+"\n}\nrun_gameman_scoped game.gbc\nprintf 'parent:%s:%s\\n' \"${MIKEOS_SAFE_DUAL_SDL-unset}\" \"$LD_LIBRARY_PATH\"\n"
    e=os.environ.copy();e["LD_LIBRARY_PATH"]="/stock";e.pop("MIKEOS_SAFE_DUAL_SDL",None)
    for present in (False,True):
        if present:(lib/"libSDL2-2.0.so.0").touch()
        out=subprocess.check_output(["sh","-c",prog],env=e,text=True)
        assert ("game:"+str(int(present))+":"+((str(lib)+":") if present else "")+"/stock:game.gbc") in out,out
        assert "parent:unset:/stock" in out,out
# Camera worker stays stock by actual AST call arguments, while only emulator calls are scoped.
camera=next(n for n in tree.body if isinstance(n,ast.FunctionDef) and n.name=="run_camera")
calls=[n for n in ast.walk(camera) if isinstance(n,ast.Call)]
popen=[n for n in calls if isinstance(n.func,ast.Attribute) and n.func.attr=="Popen"]
assert len(popen)==1 and any(k.arg=="env" and isinstance(k.value,ast.Name) and k.value.id=="env" for k in popen[0].keywords)
assert 'subprocess.run(cmd,env=standalone_display_env(cmd,env))' in c
assert 'else subprocess.run(cmd,env=standalone_display_env(cmd,env,eligible=not link))' in c
print("PASS: scoped exact GameMan only, camera worker stock, GBA/RA/linked stock, missing private safe, parent shell unchanged")
