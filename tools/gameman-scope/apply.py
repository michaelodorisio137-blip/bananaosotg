#!/usr/bin/env python3
"""Apply only the exact OTA27 standalone GameMan launch scoping. Rootfs input only; no publication."""
from pathlib import Path
import hashlib, sys, ast
root=Path(sys.argv[1])
PRIVATE="/usr/libexec/banana/dual-display-sdl"
PRIVATE_LIB=PRIVATE+"/libSDL2-2.0.so.0"
LAUNCH="usr/libexec/banana/run-gameman"
CART="usr/share/azeez-cart/cartridge.py"
def sha(data): return hashlib.sha256(data).hexdigest()
def once(s,old,new):
    if s.count(old)!=1: raise RuntimeError(f"expected exact anchor once, found {s.count(old)}: {old!r}")
    return s.replace(old,new,1)
shell=root/LAUNCH
cart=root/CART
shell_data=shell.read_bytes()
assert sha(shell_data)=="9c451a0003423a51ba291c797ec2850f7e64df32a9969312d49ee29e4b5d2ab5", "not exact published OTA27 run-gameman"
s=shell_data.decode()
old='if /usr/bin/gameman "$rom" "$mode" /usr/share/gameman "$save" >> "$log" 2>&1; then'
new='''# The dual-display worker must never run against stock KMSDRM SDL.
run_gameman_scoped() {
    private_sdl=/usr/libexec/banana/dual-display-sdl
    if [ -r "$private_sdl/libSDL2-2.0.so.0" ]; then
        MIKEOS_SAFE_DUAL_SDL=1 LD_LIBRARY_PATH="$private_sdl${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" /usr/bin/gameman "$@"
    else
        MIKEOS_SAFE_DUAL_SDL=0 /usr/bin/gameman "$@"
    fi
}
if run_gameman_scoped "$rom" "$mode" /usr/share/gameman "$save" >> "$log" 2>&1; then'''
s=once(s,old,new)
c=cart.read_text()
helper='''def standalone_display_env(cmd,env,eligible=True):
    # Return a launch-local copy only for the exact GameMan standalone.
    # Camera service, RetroArch fallback, DS/link subprocesses remain stock.
    if not eligible or not cmd or cmd[0]!="/usr/bin/gameman":
        return env
    scoped=env.copy()
    scoped["MIKEOS_SAFE_DUAL_SDL"]="0"
    private=Path("/usr/libexec/banana/dual-display-sdl")
    if (private/"libSDL2-2.0.so.0").is_file():
        scoped["MIKEOS_SAFE_DUAL_SDL"]="1"
        scoped["LD_LIBRARY_PATH"]=str(private)+((":"+scoped["LD_LIBRARY_PATH"]) if scoped.get("LD_LIBRARY_PATH") else "")
    return scoped

'''
anchor='def run_camera(cmd,env,port,rom,original,tmp):'
c=once(c,anchor,helper+anchor)
old='        result=subprocess.run(cmd,env=env)'
c=once(c,old,'        result=subprocess.run(cmd,env=standalone_display_env(cmd,env))')
old='result=run_camera(cmd,env,port,rom,original,tmp) if camera else subprocess.run(cmd,env=env)'
c=once(c,old,'result=run_camera(cmd,env,port,rom,original,tmp) if camera else subprocess.run(cmd,env=standalone_display_env(cmd,env,eligible=not link))')
ast.parse(c)
# Do not globally mutate env, change linked cartridge or GBA command, or
# change Camera process env. Existing mode, saves, and error fallback untouched.
assert s.count("exec \"$legacy\" \"$@\"")==shell_data.decode().count("exec \"$legacy\" \"$@\"")
assert 'cmd=["/usr/libexec/banana/run-retroarch","mgba_integer",str(rom)]' in c
assert 'cmd=["/usr/bin/gameman",str(rom),res,"/usr/share/gameman",str(save)]' in c
assert 'env=env,stdin=subprocess.DEVNULL)' in c
assert 'save=backup/"linked.sav";cmd=link[1:]' in c
shell.write_text(s)
cart.write_text(c)
print("Patched exact GameMan shell and cartridge stand-alone process environments only.")
