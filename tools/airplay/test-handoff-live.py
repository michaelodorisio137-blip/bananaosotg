#!/usr/bin/env python3
# Actual integrated sender and mux; synthetic picture and silence only.
import importlib.util,pathlib,sys,time,threading,subprocess,os
src=pathlib.Path('/usr/libexec/banana/airplay/airplay-source.py')
spec=importlib.util.spec_from_file_location('bridge',src)
bridge=importlib.util.module_from_spec(spec);spec.loader.exec_module(bridge)
a=('/dev/dri/card0','7','99',0,0,640,480,1,640,480)
b=('/dev/dri/card0','7','100',0,0,480,640,2,640,480)
state=[a]; sound=[True];spawned=[];errors=[]
bridge.top=lambda:state[0]
bridge.local_target=lambda x:x
bridge.speaker_route=lambda:sound[0]
real=bridge.subprocess.Popen
def launch(cmd,**kw):
    if '-plane_id' not in cmd:return real(cmd,**kw)
    val=50 if '99' in cmd else 180
    program='import os,time;f=bytes(['+str(val)+'])*307200+bytes([128])*153600\nwhile True:\n os.write(1,f);time.sleep(.033)'
    proc=real([sys.executable,'-u','-c',program],**kw)
    spawned.append(proc);return proc
bridge.subprocess.Popen=launch
bridge.D.mkdir(parents=True,exist_ok=True);bridge.STATE.mkdir(mode=0o700,exist_ok=True)
os.umask(0o077)
def run():
    try:bridge.cast('127.0.0.1','rawvideo','AB:CD:EF:12:34:56','7000')
    except Exception as e:errors.append(str(e))
thread=threading.Thread(target=run);thread.start()
try:
    deadline=time.monotonic()+35
    while time.monotonic()<deadline:
        if errors:raise RuntimeError(errors)
        if (bridge.D/'status').exists() and 'AirPlay connected' in (bridge.D/'status').read_text():break
        time.sleep(.1)
    else:raise RuntimeError('authenticated connection did not initialize')
    time.sleep(2)
    state[0]=None;sound[0]=False;time.sleep(1.5)
    state[0]=b;sound[0]=True;time.sleep(3)
    spawned[-1].terminate();spawned[-1].wait(timeout=3)
    time.sleep(2)
    state[0]=a;time.sleep(3)
    assert not errors and thread.is_alive(),errors
    assert len(spawned)>=4,len(spawned)
finally:
    (bridge.D/'stop').touch()
    thread.join(timeout=15)
assert not errors and not thread.is_alive(),errors
assert not (bridge.D/'audio.sock').exists()
assert all(p.poll() is not None for p in spawned)
print('PASS: same encrypted sender alive through menu→no plane→game→producer crash→menu and audio route reopening; capture subprocesses='+str(len(spawned)))
