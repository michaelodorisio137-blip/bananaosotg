#!/usr/bin/env python3
"""Experimental MikeOS sender bridge. Requires built/pinned doubletake and GStreamer.
Does not start automatically, modify DRM mode/clock or capture a microphone.
Only works with the PCM speaker tap. Never log TV credentials or pairing keys.
Do not expose to the menu until protocol, runtime ABI and physical tests pass.
"""
import ipaddress, os, pathlib, re, select, signal, socket, subprocess, sys, threading, time
BASE=pathlib.Path('/usr/libexec/banana')
D=pathlib.Path('/run/banana/mikeos-airplay')
STATE=pathlib.Path('/run/banana/mikeos-airplay/private')
FF=BASE/'airplay/grab'
DT=BASE/'airplay/doubletake'
LAYOUT=BASE/'airplay/display'
def status(msg):
    p=D/'status.new'; p.write_text(msg+'\n'); p.replace(D/'status')
def top():
    panel=os.environ.get('BANANA_TOP','DSI-2')
    if panel not in ('DSI-1','DSI-2'): raise ValueError('Unknown top panel')
    try:rows=[s.split() for s in subprocess.check_output([LAYOUT,panel],text=True,timeout=3).splitlines()]
    except (OSError,subprocess.SubprocessError):raise RuntimeError('Top panel geometry unavailable') from None
    if len(rows)!=1 or len(rows[0])!=10: raise ValueError('Top panel geometry unavailable')
    card,*vals=rows[0]
    if not card.startswith('/dev/dri/card') or not card[13:].isdigit() or not all(v.isdigit() for v in vals):
        raise ValueError('Malformed DRM mapping')
    crtc,plane,sx,sy,sw,sh,rotation,mw,mh=map(int,vals)
    if not crtc or not plane or min(sw,sh,mw,mh)<1 or rotation not in (1,2,4,8) or max(sx+sw,sy+sh)>4096 or max(mw,mh)>2048:
        raise ValueError('Unsupported DRM geometry')
    return card,str(crtc),str(plane),sx,sy,sw,sh,rotation,mw,mh
def local_target(s):
    a=ipaddress.IPv4Address(s)
    if a.is_multicast or a.is_unspecified or a.is_loopback or a.is_reserved or a.is_link_local:
        raise ValueError('Receiver must be LAN IPv4')
    route=subprocess.check_output(['ip','-4','route','get',str(a)],text=True,timeout=3).split()
    if 'via' in route or 'dev' not in route or route[route.index('dev')+1]!='wlan0':
        raise ValueError('Receiver must be on the current Wi-Fi LAN')
    return str(a)
def speaker_route():
    try:cfg=pathlib.Path('/run/banana/asound.conf').read_text()
    except OSError:return False
    return re.search(r'\btype\s+banana_eq\b',cfg) is not None
def child_env():
    env=dict(os.environ)
    env.pop('LD_LIBRARY_PATH',None)
    return env
def video_args(mapping,fps=30):
    card,crtc,plane,*_=mapping
    return [str(FF),'-nostdin','-hide_banner','-loglevel','error','-f','kmsgrab','-device',card,
            '-crtc_id',crtc,'-plane_id',plane,'-framerate',str(fps),'-i','-']
def filters(fmt,mapping):
    _,_,_,sx,sy,sw,sh,rotation,mw,mh=mapping
    out='hwdownload,format='+fmt+f',crop={sw}:{sh}:{sx}:{sy}'
    if rotation==2: out+=',transpose=cclock'
    if rotation==4: out+=',hflip,vflip'
    if rotation==8: out+=',transpose=clock'
    ow,oh=(sh,sw) if rotation in (2,8) else (sw,sh)
    if (ow,oh)!=(mw,mh):out+=f',scale={mw}:{mh}:flags=neighbor'
    if (mw,mh)!=(640,480):out+=',scale=640:480:force_original_aspect_ratio=decrease:flags=neighbor,pad=640:480:(ow-iw)/2:(oh-ih)/2'
    return out+',format=yuv420p'
def probe(mapping,encoder):
    for fmt in ('bgr0','rgb0','bgra','rgba','rgb565le'):
        if (D/'stop').exists(): raise RuntimeError('Stopped')
        cmd=video_args(mapping)+['-vf',filters(fmt,mapping),'-an','-c:v',encoder,
            '-frames:v','15','-f','null','-']
        try:
            if subprocess.run(cmd,env=child_env(),stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=8).returncode==0:
                return fmt
        except subprocess.TimeoutExpired: pass
    raise RuntimeError('No working top-panel raw capture')
def pump(s,fd,end):
    # Produce fixed 10 ms PCM intervals; silence fills intervals in which the
    # speaker has no stream. Don't accumulate audio latency if the consumer stalls.
    os.set_blocking(fd,False); s.setblocking(False)
    pending=bytearray(); next_tick=time.monotonic()
    try:
        while not end.is_set():
            now=time.monotonic()
            if now<next_tick:
                ready,_,_=select.select([s],[],[],min(next_tick-now,.02))
                if ready:
                    try:
                        data=s.recv(1920)
                        if len(data)%4==0:
                            pending.extend(data)
                            if len(pending)>9600: del pending[:-9600]
                    except BlockingIOError: pass
                continue
            frame=bytes(pending[:1920]); del pending[:1920]
            frame+=bytes(1920-len(frame))
            try: os.write(fd,frame)
            except BlockingIOError: pass
            except BrokenPipeError: return
            next_tick=max(next_tick+.01, now)
    finally: os.close(fd)
def terminate(p):
    if p and p.poll() is None:
        try: os.killpg(p.pid,signal.SIGTERM)
        except ProcessLookupError: pass
        try: p.wait(timeout=3)
        except subprocess.TimeoutExpired:
            try: os.killpg(p.pid,signal.SIGKILL)
            except ProcessLookupError: pass
            p.wait()
FRAME_BYTES=640*480*3//2
BLACK_FRAME=bytes([16])*(640*480)+bytes([128])*(640*480//2)
FORMATS=('bgr0','rgb0','bgra','rgba','rgb565le')
class CaptureFrames:
    """One latest complete frame, never a backlog; restart only the DRM reader.
    The mux and authenticated sender are independent of display ownership."""
    def __init__(self,end,fps=30):
        if fps not in (30,60):raise ValueError('Choose 30 or 60 FPS')
        self.end=end;self.fps=fps;self.frame=BLACK_FRAME;self.epoch=0;self.input_frames=0;self.unique_frames=0;self.output_frames=0;self.output_unique=0
    def run(self):
        cap=None;mapping=None;fmt=0;buf=bytearray();check=0;last=0
        try:
            while not self.end.is_set():
                now=time.monotonic()
                if now>=check:
                    check=now+.5
                    try: new=top()
                    except (RuntimeError,ValueError,OSError,subprocess.SubprocessError):new=None
                    if new!=mapping:
                        self.frame=BLACK_FRAME;terminate(cap)
                        if cap:cap.stdout.close()
                        cap=None
                        mapping=new;fmt=0;buf.clear();self.epoch+=1
                if mapping is None:
                    self.end.wait(.05);continue
                if cap is None:
                    cmd=video_args(mapping,self.fps)+['-vf',filters(FORMATS[fmt],mapping),'-an','-c:v','rawvideo','-pix_fmt','yuv420p','-threads','1','-f','rawvideo','pipe:1']
                    try:
                        cap=subprocess.Popen(['nice','-n','5']+cmd,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,env=child_env(),start_new_session=True)
                        os.set_blocking(cap.stdout.fileno(),False)
                        last=now
                    except OSError:
                        self.end.wait(.25);continue
                if cap.poll() is not None or now-last>2:
                    self.frame=BLACK_FRAME;terminate(cap);cap.stdout.close();cap=None
                    fmt=(fmt+1)%len(FORMATS);buf.clear();self.end.wait(.1);continue
                ready,_,_=select.select([cap.stdout],[],[],.05)
                if ready:
                    try:
                        data=os.read(cap.stdout.fileno(),min(131072,FRAME_BYTES-len(buf)))
                    except BlockingIOError:continue
                    if data:
                        buf.extend(data);last=time.monotonic()
                        if len(buf)==FRAME_BYTES:
                            new_frame=bytes(buf);buf.clear()
                            self.input_frames+=1
                            if new_frame!=self.frame:self.unique_frames+=1
                            self.frame=new_frame
        finally:
            terminate(cap)
            if cap:cap.stdout.close()
            self.frame=BLACK_FRAME
    def feed(self,fd):
        # Pipe writes are complete frames. If mux stops, its exit releases the
        # blocked writer; do not send partial frames or queue old screen images.
        tick=time.monotonic();previous=None
        try:
            while not self.end.is_set():
                frame=self.frame
                view=memoryview(frame)
                while view:
                    n=os.write(fd,view);view=view[n:]
                self.output_frames+=1
                if frame!=previous:self.output_unique+=1
                previous=frame
                tick=max(tick+1/self.fps,time.monotonic())
                self.end.wait(max(0,tick-time.monotonic()))
        except (BrokenPipeError,OSError):pass
        finally:os.close(fd)
def cast(host,encoder,device_id,port,fps=30):
    if fps not in (30,60):raise ValueError('Choose 30 or 60 FPS')
    # The user explicitly selected this advertised receiver. PIN-needed TVs
    # require the separate private pairing action; no-PIN TVs can authenticate
    # transiently. Upstream refuses downgrading saved receiver identities.
    # No fallback to unencrypted UDP.
    host=local_target(host)
    if not speaker_route():raise RuntimeError('Switch local sound to speakers for AirPlay audio')
    if not re.fullmatch(r'(?:[0-9a-fA-F]{2}:){5}[0-9a-fA-F]{2}|[0-9a-fA-F]{12}',device_id):
        raise ValueError('Receiver requires its advertised AirPlay device ID')
    if not port.isdigit() or not 1<=int(port)<=65535: raise ValueError('Invalid AirPlay port')
    cred=STATE/'credentials.json'
    if cred.is_symlink() or (cred.exists() and not cred.is_file()): raise RuntimeError('Receiver credentials path unsafe')
    if cred.exists() and (cred.stat().st_mode&0o077 or cred.stat().st_uid!=os.geteuid()): raise RuntimeError('Receiver credentials permissions unsafe')
    if encoder!='rawvideo': raise ValueError('Use raw local transport to avoid duplicate encoding')
    status('Starting top panel capture')
    stop=D/'stop'
    if stop.exists(): status('Stopped');return
    s=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM)
    end=threading.Event(); cap=None; tx=None; t=None; afd=None; wfd=None
    vfd=None;vwfd=None; reader=None; feeder=None
    path=D/'audio.sock'; path.unlink(missing_ok=True)
    try:
        s.bind(str(path)); path.chmod(0o600)
        afd,wfd=os.pipe()
        t=threading.Thread(target=pump,args=(s,wfd,end),daemon=True); t.start();wfd=None
        vfd,vwfd=os.pipe()
        frames=CaptureFrames(end,fps)
        reader=threading.Thread(target=frames.run,daemon=True);reader.start()
        feeder=threading.Thread(target=frames.feed,args=(vwfd,),daemon=True);feeder.start();vwfd=None
        cap=subprocess.Popen(['nice','-n','5',str(FF),'-nostdin','-hide_banner','-loglevel','error',
             '-f','rawvideo','-pix_fmt','yuv420p','-video_size','640x480','-framerate',str(fps),'-i',f'pipe:{vfd}',
             '-f','s16le','-ar','48000','-ac','2','-i',f'pipe:{afd}',
             '-map','0:v:0','-map','1:a:0','-c:v','copy','-c:a','pcm_s16le',
             '-flush_packets','1','-max_interleave_delta','50000','-cluster_time_limit','33','-live','1','-f','matroska','pipe:1'],stdout=subprocess.PIPE,
             env=child_env(),pass_fds=(afd,vfd),start_new_session=True,stderr=subprocess.DEVNULL)
        os.close(afd);afd=None
        os.close(vfd);vfd=None
        env=os.environ.copy()
        env['HOME']=str(STATE)
        env.pop('DOUBLETAKE_CODE',None)
        # Sender and its GStreamer runtime are a separate isolated install.
        tx=subprocess.Popen(['nice','-n','5',str(DT),'-target',host,'-device-id',device_id,'-port',port,'-creds',str(cred),'-video-source','-',
              '-s',f'640x480@{fps}','-hwaccel','auto','-video-codec','h264',
              '-bitrate',str(6000 if fps==60 else 4000),'-target-latency-ms',str(120 if fps==60 else 180)],stdin=cap.stdout,
              env=env,start_new_session=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
        cap.stdout.close()
        status('Connecting to paired AirPlay receiver')
        os.set_blocking(tx.stdout.fileno(),False)
        output=''; ready=False; checked=0.; started=time.monotonic(); cadence_at=started; last_input=last_output=last_unique=0;codec='configured encoder'
        while not stop.exists() and cap.poll() is None and tx.poll() is None:
            now=time.monotonic()
            if now>=checked:
                if local_target(host)!=host:raise RuntimeError('Receiver route changed; restart AirPlay')
                checked=now+1
            rr,_,_=select.select([tx.stdout],[],[],.25)
            if rr:
                try:
                    b=os.read(tx.stdout.fileno(),4096)
                    output=(output+b.decode('utf8','replace'))[-8192:]
                except BlockingIOError: pass
            if not ready and 'MIKEOS_AIRPLAY_MEDIA_READY' in output:
                ready=True
                codec='hardware encoder' if 'hardware encoding' in output else 'software encoder' if 'software encoding' in output else 'encoder not reported'
                status(f'AirPlay connected at {fps} FPS target; '+codec)
                cadence_at=now;last_input=frames.input_frames;last_output=frames.output_frames;last_unique=frames.output_unique
            if ready and now-cadence_at>=5:
                interval=now-cadence_at
                measured=(frames.input_frames-last_input)/interval
                emitted=(frames.output_frames-last_output)/interval
                unique=(frames.output_unique-last_unique)/interval
                note='; choose 30 FPS if slow' if fps==60 and min(measured,emitted)<54 else ''
                status(f'AirPlay {fps} FPS target; capture {measured:.0f}, output {emitted:.0f}, changed {unique:.0f} FPS; {codec}'+note)
                cadence_at=now;last_input=frames.input_frames;last_output=frames.output_frames;last_unique=frames.output_unique
            if not ready and now-started>35:
                raise RuntimeError('Receiver connection timed out')
        if not stop.exists():
            if 'timingProtocol' in output or 'PTP timing unavailable' in output:raise RuntimeError('TV timing negotiation failed; try again or use another compatible receiver')
            if 'pair-verify' in output and 'failed' in output:raise RuntimeError('Receiver identity verification failed; pair again')
            if 'stdin carries video' in output or 'receiver code/password cannot be empty' in output:raise RuntimeError('TV needs a code; choose Pair selected AirPlay TV then Enter AirPlay PIN')
            raise RuntimeError('AirPlay stopped (capture '+str(cap.poll())+', sender '+str(tx.poll())+')')
        status('Stopped')
    finally:
        end.set()
        terminate(tx); terminate(cap)
        if t: t.join(timeout=1)
        if vfd is not None: os.close(vfd)
        if vwfd is not None: os.close(vwfd)
        if feeder:feeder.join(timeout=2)
        if reader:reader.join(timeout=5)
        if afd is not None: os.close(afd)
        if wfd is not None: os.close(wfd)
        s.close(); path.unlink(missing_ok=True)
def main():
    os.umask(0o077)
    D.mkdir(parents=True,exist_ok=True)
    if D.stat().st_mode&0o077: raise RuntimeError('Unsafe runtime folder')
    action=sys.argv[1] if len(sys.argv)>1 else 'status'
    if action=='status':
        print((D/'status').read_text() if (D/'status').exists() else 'Stopped');return
    if action=='stop':
        (D/'stop').touch();return
    if action not in ('start','start60') or len(sys.argv)!=6: raise ValueError('start TV_IP encoder DEVICE_ID AIRPLAY_PORT | stop | status')
    import fcntl
    with (D/'lock').open('a') as lock:
        try: fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
        except BlockingIOError: return
        def sigstop(sig,frame):
            (D/'stop').touch()
        signal.signal(signal.SIGTERM,sigstop)
        signal.signal(signal.SIGINT,sigstop)
        signal.signal(signal.SIGHUP,sigstop)
        (D/'stop').unlink(missing_ok=True)
        try: cast(sys.argv[2],sys.argv[3],sys.argv[4],sys.argv[5],60 if action=='start60' else 30)
        except (ValueError,RuntimeError,OSError,subprocess.SubprocessError) as exc:
            status(str(exc) if isinstance(exc,(ValueError,RuntimeError)) else 'Capture or receiver setup failed')
            raise SystemExit(1)
if __name__=='__main__': main()
