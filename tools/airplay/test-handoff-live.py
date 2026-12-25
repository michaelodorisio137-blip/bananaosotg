#!/usr/bin/env python3
# Actual integrated sender and mux; synthetic picture and silence only.
import importlib.util,pathlib,sys,time,threading,subprocess,os
src=pathlib.Path('/usr/libexec/banana/airplay/airplay-source.py')
spec=importlib.util.spec_from_file_location('bridge',src)
bridge=importlib.util.module_from_spec(spec);spec.loader.exec_module(bridge)
a=('/dev/dri/card0','7','99',0,0,640,480,1,640,480)
b=('/dev/dri/card0','7','100',0,0,480,640,2,640,480)
fps=int(sys.argv[1]) if len(sys.argv)>1 else 30
state=[a]; sound=[True];spawned=[];errors=[];frames=[]
OriginalFrames=bridge.CaptureFrames
class Tracked(OriginalFrames):
    def __init__(self,*args):
        super().__init__(*args);frames.append(self)
bridge.CaptureFrames=Tracked
bridge.top=lambda:state[0]
bridge.local_target=lambda x:x
bridge.speaker_route=lambda:sound[0]
real=bridge.subprocess.Popen
def launch(cmd,**kw):
    if '-plane_id' not in cmd:return real(cmd,**kw)
    val=50 if '99' in cmd else 180
    program="""import os,time
# Scrolling detailed synthetic tiles; calibrate timestamp marker in center strip.
fps="""+str(fps)+"""
phase="""+str(val)+"""
rows=[bytes(16+((x//3*19+y//3*31+((x//16)^(y//12))*11+phase)%220) for x in range(640)) for y in range(480)]
planes=[]
for shift in range(30):
    luma=b''.join(row[shift*2:]+row[:shift*2] for row in rows)
    chroma=bytes([112+shift%10])*76800+bytes([140-shift%10])*76800
    planes.append((luma,chroma))
n=0;t=time.monotonic()
while True:
    marker=int(time.time()*1000)&0xffffff
    bits=[0,1]+[(marker>>i)&1 for i in range(23,-1,-1)]
    row=bytes(235 if bits[min(25,x*26//640)] else 16 for x in range(640))
    luma,chroma=planes[n%30]
    f=luma[:224*640]+row*32+luma[256*640:]+chroma
    os.write(1,f);n+=1;t+=1/fps;time.sleep(max(0,t-time.monotonic()))
"""
    proc=real([sys.executable,'-u','-c',program],**kw)
    spawned.append(proc);return proc
bridge.subprocess.Popen=launch
bridge.D.mkdir(parents=True,exist_ok=True);bridge.STATE.mkdir(mode=0o700,exist_ok=True)
os.umask(0o077)
def run():
    try:bridge.cast('127.0.0.1','rawvideo','AB:CD:EF:12:34:56','7000',fps)
    except Exception as e:errors.append(str(e))
thread=threading.Thread(target=run);thread.start()
try:
    deadline=time.monotonic()+35
    while time.monotonic()<deadline:
        if errors:raise RuntimeError(errors)
        if (bridge.D/'status').exists() and 'AirPlay connected' in (bridge.D/'status').read_text():break
        time.sleep(.1)
    else:raise RuntimeError('authenticated connection did not initialize')
    # Sender readiness means SETUP accepted; decoder and queue warm-up is separate.
    time.sleep(3)
    t=time.monotonic();first=(frames[0].input_frames,frames[0].unique_frames,frames[0].output_frames,frames[0].output_unique)
    time.sleep(5)
    elapsed=time.monotonic()-t
    last=(frames[0].input_frames,frames[0].unique_frames,frames[0].output_frames,frames[0].output_unique)
    rates=[(b-a)/elapsed for a,b in zip(first,last)]
    print('requested',fps,'capture/changed-input/output/changed-output fps',rates)
    assert min(rates)>=fps*.9,rates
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
