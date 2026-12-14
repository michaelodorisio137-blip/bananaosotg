#!/usr/bin/env python3
"""Experimental WFD source. No X11, Wayland, NetworkManager or external receiver.
Only the physical top DRM panel is captured. Never change the existing wlan0 IP.
"""
import os,sys,socket,subprocess as sp,time,struct,re,random,signal,select,json,ipaddress,fcntl,threading
from pathlib import Path
D=Path('/run/banana/miracast'); LOG=Path('/data/banana/logs/miracast.log')
CTRL=Path('/run/wpa_supplicant')
TARGET='NANO75UPA'
WFD_URI='rtsp://localhost/wfd1.0'
PORT=7236
def status(s):
    D.mkdir(parents=True,exist_ok=True)
    tmp=D/'status.new';tmp.write_text(s+'\n');tmp.replace(D/'status')
    print(s,flush=True)
def run(*args,**kw):return sp.run(args,check=True,stdout=sp.PIPE,stderr=sp.STDOUT,text=True,timeout=kw.pop('timeout',10),**kw).stdout.strip()
def stopped():return (D/'stop').exists()
def checkstop():
    if stopped():raise InterruptedError('Disconnected')
def wait_until(fn,secs):
    until=time.monotonic()+secs
    while time.monotonic()<until:
        checkstop()
        x=fn()
        if x:return x
        time.sleep(.4)
    raise RuntimeError('Timed out')
class Wpa:
    def __init__(self,iface):
        self.s=socket.socket(socket.AF_UNIX,socket.SOCK_DGRAM);self.s.settimeout(3)
        self.path=str(D/f'ctrl-{os.getpid()}-{random.randrange(100000)}')
        self.s.bind(self.path);self.s.connect(str(CTRL/iface))
    def close(self):
        self.s.close();Path(self.path).unlink(missing_ok=True)
    def cmd(self,c):
        self.s.send(c.encode())
        while True:
            out=self.s.recv(65536).decode(errors='replace').strip()
            if not out.startswith('<'):return out
    def ok(self,c):
        x=self.cmd(c)
        if x!='OK':raise RuntimeError(f'{c.split()[0]}: {x}')
    def event(self):
        self.s.settimeout(.5)
        try:return self.s.recv(65536).decode(errors='replace').strip()
        except socket.timeout:return ''
    def peers(self):
        results=[]
        mac=self.cmd('P2P_PEER FIRST').splitlines()
        seen=set()
        while mac and re.fullmatch(r'[0-9a-f:]{17}',mac[0],re.I) and mac[0] not in seen:
            address=mac[0];seen.add(address)
            p=dict(s.split('=',1) for s in mac[1:] if '=' in s)
            name=p.get('device_name','')
            raw=p.get('wfd_subelems','')
            try:
                b=bytes.fromhex(raw)
                # WFD subelement 0: type=1/3 is sink; bit 4 is available.
                valid=len(b)>=9 and b[:3]==b'\x00\x00\x06' and (b[4]&3) in (1,3) and (b[4]&0x10)
            except ValueError:valid=False
            print('Peer: '+address+' '+repr(name)+' WFD='+repr(raw)+' available='+str(valid),flush=True)
            if valid:results.append((address,name))
            mac=self.cmd('P2P_PEER NEXT-'+address).splitlines()
        return results
def p2p_iface():
    for name in ('p2p-dev-wlan0','wlan0'):
        if (CTRL/name).exists():
            w=Wpa(name)
            if w.cmd('P2P_PEER FIRST')!='UNKNOWN COMMAND':
                print('P2P control interface: '+name,flush=True);return name,w
            w.close()
    raise RuntimeError('Wi-Fi Direct control unavailable; enable Wi-Fi')
def discover(w):
    status('Enabling Wi-Fi Direct and WFD...')
    w.ok('SET wifi_display 1')
    w.ok('WFD_SUBELEM_SET 0 000600101c440032')
    w.ok('P2P_FIND 20')
    status('Scanning for available Miracast TVs...')
    try:
        until=time.monotonic()+21
        while time.monotonic()<until:
            checkstop();time.sleep(.5)
        peers=w.peers()
        (D/'peers.json').write_text(json.dumps(peers))
        return peers
    finally:w.cmd('P2P_STOP_FIND')
def group(w,address):
    events=Wpa(next(x for x in ('p2p-dev-wlan0','wlan0') if str(CTRL/x)==w.s.getpeername()))
    events.ok('ATTACH')
    try:
        w.ok('P2P_CONNECT '+address+' pbc go_intent=7')
        until=time.monotonic()+65
        while time.monotonic()<until:
            checkstop()
            e=events.event()
            if e:print('P2P event: '+e[:240],flush=True)
            if 'P2P-GROUP-STARTED ' in e:
                m=re.search(r'P2P-GROUP-STARTED ([\w.-]+) (GO|client)\b',e)
                if m:return m.groups()
            if any(x in e for x in ('P2P-GO-NEG-FAILURE','P2P-GROUP-FORMATION-FAILURE','WPS-FAIL')):
                raise RuntimeError(e[:160])
        raise RuntimeError('TV pairing timed out')
    finally:events.close()
def ip4(iface):
    try:
        s=run('ip','-4','addr','show','dev',iface)
        m=re.search(r'\binet (\d+\.\d+\.\d+\.\d+)/',s)
        return m[1] if m else None
    except Exception:return None
def configure(iface,role):
    if iface=='wlan0' or not iface.startswith('p2p-'):
        raise RuntimeError('Driver did not create an isolated P2P group interface')
    run('ip','link','set',iface,'up')
    if role=='client':
        run('udhcpc','-n','-q','-t','8','-T','2','-i',iface,'-s','/usr/libexec/banana/miracast-dhcp',timeout=24)
        addr=ip4(iface)
        if not addr:raise RuntimeError('TV DHCP did not assign an IPv4 address')
        return addr,None
    # If the source becomes Group Owner, serve a private DHCP range only on the P2P interface.
    addr='192.168.49.1'
    if '192.168.49.' in run('ip','-4','route','show'):
        raise RuntimeError('P2P subnet conflicts with existing network')
    run('ip','addr','add',addr+'/24','dev',iface)
    return addr,DhcpServer(iface,addr)
class DhcpServer:
    """Minimal, isolated DHCPv4 server for one explicitly paired P2P sink."""
    def __init__(self,iface,addr):
        self.addr=socket.inet_aton(addr)
        self.offer=socket.inet_aton('192.168.49.2')
        self.sock=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
        self.sock.setsockopt(socket.SOL_SOCKET,socket.SO_BINDTODEVICE,iface.encode()+b'\0')
        self.sock.setsockopt(socket.SOL_SOCKET,socket.SO_BROADCAST,1)
        self.sock.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
        self.sock.bind(('0.0.0.0',67));self.sock.settimeout(.5)
        self.done=threading.Event();self.client=None
        self.thread=threading.Thread(target=self.serve,daemon=True);self.thread.start()
    def close(self):
        self.done.set();self.thread.join(timeout=2);self.sock.close()
    def serve(self):
        while not self.done.is_set():
            try:p,_=self.sock.recvfrom(1500)
            except socket.timeout:continue
            except OSError:return
            if len(p)<240 or p[0]!=1 or p[1]!=1 or p[2]!=6 or p[236:240]!=b'\x63\x82\x53\x63':continue
            mac=p[28:34]
            if self.client and mac!=self.client:continue
            opts={};i=240
            while i<len(p):
                k=p[i];i+=1
                if k==255:break
                if k==0:continue
                if i>=len(p):break
                n=p[i];i+=1
                if i+n>len(p):break
                opts[k]=p[i:i+n];i+=n
            typ=opts.get(53)
            if typ not in (b'\x01',b'\x03'):continue
            if typ==b'\x03' and (opts.get(54,self.addr)!=self.addr or opts.get(50,self.offer)!=self.offer):continue
            self.client=mac
            # BOOTP reply with same xid/chaddr; no router or DNS option.
            resp=bytearray(240);resp[0:3]=b'\x02\x01\x06';resp[4:8]=p[4:8];resp[10:12]=p[10:12]
            resp[16:20]=self.offer;resp[20:24]=self.addr;resp[28:44]=p[28:44]
            resp[236:240]=b'\x63\x82\x53\x63'
            resp+=b'\x35\x01'+(b'\x02' if typ==b'\x01' else b'\x05')+b'\x36\x04'+self.addr+b'\x01\x04\xff\xff\xff\x00\x33\x04'+struct.pack('!I',300)+b'\xff'
            try:self.sock.sendto(resp,('255.255.255.255',68))
            except OSError:continue
class RTSP:
    def __init__(self,sock):self.s=sock;self.buf=b'';self.seq=0;self.sink_options=False
    def recv(self,timeout=30):
        end=time.monotonic()+timeout
        while True:
            checkstop()
            if b'\r\n\r\n' in self.buf:
                a,b=self.buf.split(b'\r\n\r\n',1);lines=a.decode('ascii','replace').split('\r\n')
                h={k.lower():v.strip() for k,v in (l.split(':',1) for l in lines[1:] if ':' in l)}
                n=int(h.get('content-length',0))
                if n<0 or n>65536:raise RuntimeError('Invalid RTSP content length')
                if len(b)>=n:
                    self.buf=b[n:];return lines[0],h,b[:n].decode('ascii','replace')
            if len(self.buf)>131072:raise RuntimeError('RTSP buffer limit')
            remaining=end-time.monotonic()
            if remaining<=0:raise TimeoutError('RTSP response timed out')
            if not select.select([self.s],[],[],min(.4,remaining))[0]:continue
            data=self.s.recv(65536)
            if not data:raise EOFError('TV disconnected')
            self.buf+=data
    def send(self,line,headers,body=''):
        b=body.encode('ascii')
        if b:headers={**headers,'Content-Type':'text/parameters','Content-Length':str(len(b))}
        self.s.sendall((line+'\r\n'+''.join(f'{k}: {v}\r\n' for k,v in headers.items())+'\r\n').encode('ascii')+b)
    def request(self,method,body='',headers=None):
        self.seq+=1;self.send(method+' '+('*' if method=='OPTIONS' else WFD_URI)+' RTSP/1.0',{'CSeq':str(self.seq),**(headers or {})},body)
    def respond(self,h,headers=None,body=''):
        self.send('RTSP/1.0 200 OK',{'CSeq':h['cseq'],**(headers or {})},body)
    def response(self):
        while True:
            first,h,b=self.recv()
            if first.startswith('OPTIONS '):
                self.sink_options=True
                self.respond(h,{'Public':'org.wfa.wfd1.0, GET_PARAMETER, SET_PARAMETER, SETUP, PLAY, PAUSE, TEARDOWN'})
            elif first.startswith('RTSP/1.0 '):
                if first.split()[1]!='200' or h.get('cseq')!=str(self.seq):raise RuntimeError('TV rejected negotiation: '+first)
                return h,b
            else:raise RuntimeError('Unexpected negotiation message '+first)
def capabilities(body):
    fields={k.strip():v.strip() for k,v in (l.split(':',1) for l in body.splitlines() if ':' in l)}
    # WFD mandatory 640x480p60, baseline profile, level 3.1. Reject if sink does not advertise it.
    v=fields.get('wfd_video_formats','').split()
    if len(v)<13 or not(int(v[2],16)&1 and int(v[3],16)&1 and int(v[4],16)&1):
        raise RuntimeError('TV does not advertise baseline 640x480 WFD video')
    # For 640x480p60, use CBP level 3.1; video only (no protected content or audio).
    m=re.fullmatch(r'RTP/AVP/UDP;unicast\s+(\d+)\s+0\s+mode=play',fields.get('wfd_client_rtp_ports',''),re.I)
    if not m or not 1024<=int(m[1])<=65534:raise RuntimeError('TV did not offer a UDP RTP port')
    return int(m[1])
def top():
    # Fixed original RG DS top DSI-2. Never select another connector or combine screens.
    rows=[r.split() for r in run('/usr/libexec/banana/cast/display-list').splitlines()]
    matches=[r for r in rows if len(r)>=4 and r[1]=='DSI-2' and re.fullmatch(r'CRTC=\d+',r[2])]
    if len(matches)!=1:raise RuntimeError('Physical top display unavailable')
    return matches[0][0],matches[0][2].split('=')[1]
def rtp_packet(payload,seq,stamp,ssrc):
    if len(payload)%188 or not payload or len(payload)>1316 or any(payload[i]!=0x47 for i in range(0,len(payload),188)):
        raise ValueError('Invalid MPEG-TS packet alignment')
    return struct.pack('!BBHII',0x80,33,seq&65535,stamp&0xffffffff,ssrc)+payload
def stream(rt,peer,addr,port,udp,session):
    card,crtc=top()
    ff='/usr/libexec/banana/cast/ffmpeg';env=os.environ.copy();env['LD_LIBRARY_PATH']='/usr/libexec/banana/cast/lib'
    # Use baseline profile; capture at 30 and repeat at 60 for the mandatory WFD mode.
    base=[ff,'-nostdin','-hide_banner','-loglevel','warning','-f','kmsgrab','-device',card,'-crtc_id',crtc,'-framerate','30','-i','-','-an']
    def args(fmt):return base+['-vf',f'hwdownload,format={fmt},scale=640:480:force_original_aspect_ratio=decrease:flags=neighbor,pad=640:480:(ow-iw)/2:(oh-ih)/2,format=nv12','-r','60','-c:v','libx264','-profile:v','baseline','-level','3.1','-preset','ultrafast','-tune','zerolatency','-threads','2','-g','60','-b:v','3M']
    fmt=None
    for candidate in ('bgr0','rgb0','bgra','rgba','rgb565le'):
        checkstop()
        try:
            if sp.run(args(candidate)+['-frames:v','8','-f','null','-'],env=env,timeout=6,stdout=sp.DEVNULL).returncode==0:fmt=candidate;break
        except sp.TimeoutExpired:pass
    if fmt is None:raise RuntimeError('Top-screen capture/encoder probe failed')
    p=sp.Popen(args(fmt)+['-f','mpegts','-muxdelay','0','-muxpreload','0','pipe:1'],env=env,stdout=sp.PIPE,bufsize=0)
    seq=random.randrange(65536);ssrc=random.randrange(1,2**32);start=time.monotonic();buf=b'';lastcheck=start;lastkeep=start;packets=0
    try:
        status('Miracast connected; starting top-screen video')
        while p.poll() is None:
            checkstop()
            now=time.monotonic()
            if now-lastcheck>=2:
                if top()!=(card,crtc):raise RuntimeError('Top panel changed; disconnecting safely')
                lastcheck=now
            if now-lastkeep>=20:rt.request('GET_PARAMETER',headers={'Session':session});lastkeep=now
            ready=select.select([rt.s,p.stdout],[],[],.3)[0]
            if rt.s in ready or b'\r\n\r\n' in rt.buf:
                first,h,b=rt.recv(4)
                if first.startswith('TEARDOWN '):rt.respond(h);break
                elif first.startswith('GET_PARAMETER '):rt.respond(h,{'Session':session})
                elif first.startswith('SET_PARAMETER '):rt.respond(h,{'Session':session})
                elif first.startswith('OPTIONS '):rt.respond(h,{'Public':'org.wfa.wfd1.0, GET_PARAMETER, SET_PARAMETER, SETUP, PLAY, TEARDOWN'})
                elif first.startswith('RTSP/1.0 200'):pass
                else:raise RuntimeError('Unhandled RTSP request '+first)
            if p.stdout in ready:
                b=os.read(p.stdout.fileno(),65536)
                if not b:break
                buf+=b
                while len(buf)>=1316:
                    udp.sendto(rtp_packet(buf[:1316],seq,int((time.monotonic()-start)*90000),ssrc),(peer,port));buf=buf[1316:];seq+=1;packets+=1
                    if packets==1:status('Sending top screen via Miracast')
    finally:
        p.terminate()
        try:p.wait(timeout=3)
        except sp.TimeoutExpired:p.kill();p.wait()
def negotiate(conn,peer,addr,play=stream):
    rt=RTSP(conn)
    rt.request('OPTIONS',headers={'Require':'org.wfa.wfd1.0'});rt.response()
    # Sink M2 may arrive after its M1 response.
    if not rt.sink_options:
        first,h,b=rt.recv(15)
        if not first.startswith('OPTIONS '):raise RuntimeError('Expected sink M2 OPTIONS')
        rt.respond(h,{'Public':'org.wfa.wfd1.0, GET_PARAMETER, SET_PARAMETER, SETUP, PLAY, PAUSE, TEARDOWN'})
    rt.request('GET_PARAMETER','wfd_video_formats\r\nwfd_audio_codecs\r\nwfd_client_rtp_ports\r\nwfd_content_protection\r\n')
    _,b=rt.response();port=capabilities(b)
    url=f'rtsp://{addr}/wfd1.0/streamid=0'
    rt.request('SET_PARAMETER',f'wfd_video_formats: 00 00 01 01 00000001 00000000 00000000 00 0000 0000 00 none none\r\nwfd_presentation_URL: {url} none\r\nwfd_client_rtp_ports: RTP/AVP/UDP;unicast {port} 0 mode=play\r\n')
    rt.response()
    rt.request('SET_PARAMETER','wfd_trigger_method: SETUP\r\n');rt.response()
    first,h,b=rt.recv(15)
    if not first.startswith('SETUP '):raise RuntimeError('Expected sink SETUP')
    m=re.search(r'client_port=(\d+)(?:-(\d+))?',h.get('transport',''))
    if not m or int(m[1])!=port:raise RuntimeError('Unexpected RTP transport negotiation')
    session=str(random.randrange(10000000,99999999))
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as udp, socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as rtcp:
        udp.bind((addr,0));sport=udp.getsockname()[1]
        rtcp.bind((addr,0));cport=rtcp.getsockname()[1]
        rt.respond(h,{'Session':session+';timeout=60','Transport':f'RTP/AVP/UDP;unicast;client_port={port}-{port+1};server_port={sport}-{cport}'})
        first,h,b=rt.recv(15)
        if not first.startswith('PLAY '):raise RuntimeError('Expected sink PLAY')
        rt.respond(h,{'Session':session});play(rt,peer,addr,port,udp,session)
def main(action):
    D.mkdir(parents=True,exist_ok=True)
    if action=='stop':(D/'stop').touch();return
    if action=='status':print((D/'status').read_text() if (D/'status').exists() else 'Stopped');return
    lock=(D/'lock').open('w')
    try:fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
    except BlockingIOError:
        print('Miracast operation already active',flush=True);return
    (D/'stop').unlink(missing_ok=True)
    w=None;iface=None;dhcp=None
    if Path('/run/banana/azeez-cast-top/active').exists():
        status('Stop UDP casting before starting Miracast');return
    try:
        status('Checking Wi-Fi Direct interface...')
        _,w=p2p_iface()
        peers=discover(w)
        if action=='scan':
            status('Found '+str(len(peers))+': '+', '.join(n for _,n in peers) if peers else 'No Miracast receivers found. Check TV Screen Share and Wi-Fi Direct.');return
        if action!='connect':raise RuntimeError('Invalid action')
        targets=[(a,n) for a,n in peers if TARGET.lower() in n.lower()]
        if len(targets)!=1:raise RuntimeError('LG NANO75UPA not found or ambiguous; detected '+str(len(peers))+' available receiver(s). See miracast.log.')
        a,n=targets[0];status('Pairing with '+n+'; accept on TV')
        iface,role=group(w,a);status('Wi-Fi Direct group formed ('+role+'); configuring IP');addr,dhcp=configure(iface,role)
        status('Wi-Fi Direct connected; waiting for TV RTSP')
        with socket.socket() as server:
            server.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
            server.bind((addr,PORT));server.listen(1)
            wait_until(lambda:select.select([server],[],[],.1)[0],35)
            conn,(peer,_)=server.accept()
            with conn:negotiate(conn,peer,addr)
        status('Disconnected')
    except (InterruptedError,KeyboardInterrupt):status('Disconnected')
    except Exception as e:status('Miracast: '+str(e)[:200]);raise
    finally:
        if dhcp:dhcp.close()
        if w:
            try:
                if iface:w.cmd('P2P_GROUP_REMOVE '+iface)
                else:w.cmd('P2P_CANCEL')
                w.cmd('P2P_STOP_FIND');w.cmd('SET wifi_display 0')
            except (OSError,RuntimeError):pass
            finally:w.close()
        (D/'stop').unlink(missing_ok=True)
if __name__=='__main__':
    LOG.parent.mkdir(parents=True,exist_ok=True)
    if len(sys.argv)!=2:raise SystemExit(2)
    if sys.argv[1] in ('scan','connect'):
        with LOG.open('a') as log:
            os.dup2(log.fileno(),1);os.dup2(log.fileno(),2)
            print(time.strftime('%Y-%m-%d %H:%M:%S')+' '+sys.argv[1],flush=True);main(sys.argv[1])
    else:main(sys.argv[1])
