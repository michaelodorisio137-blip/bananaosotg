#!/usr/bin/env python3
"""Bounded IPv4 DNS-SD browse for AirPlay receivers on the current Wi-Fi LAN.
RFC 6762/6763 legacy unicast queries. Does not connect or pair; discovery only.
"""
import ipaddress,json,re,socket,struct,subprocess,time
SERVICE='_airplay._tcp.local.'
MCAST=('224.0.0.251',5353)
def wire_name(s):
    chunks=s.rstrip('.').split('.')
    v=b''.join(bytes([len(x.encode())])+x.encode() for x in chunks)
    if len(v)>254 or any(not x or len(x.encode())>63 for x in chunks): raise ValueError('Invalid DNS name')
    return v+b'\0'
def name(buf,i):
    p=i; labels=[]; end=None; seen=set()
    while True:
        if p>=len(buf) or p in seen or len(seen)>128: raise ValueError('Malformed DNS name')
        seen.add(p); n=buf[p]
        if n&0xc0==0xc0:
            if p+1>=len(buf):raise ValueError('Malformed pointer')
            if end is None:end=p+2
            p=((n&63)<<8)|buf[p+1];continue
        if n&0xc0:raise ValueError('Malformed DNS label')
        if n==0: return '.'.join(labels)+'.',end if end is not None else p+1
        if p+n+1>len(buf):raise ValueError('Truncated label')
        labels.append(buf[p+1:p+n+1].decode('utf-8','replace'))
        p+=n+1
def query(n,t):
    return struct.pack('!6H',0,0,1,0,0,0)+wire_name(n)+struct.pack('!HH',t,1)
def records(b):
    if len(b)<12:raise ValueError('short packet')
    _,flags,qd,an,ns,ar=struct.unpack_from('!6H',b)
    if not flags&0x8000 or qd>32 or an+ns+ar>256:raise ValueError('unexpected packet')
    i=12
    for _ in range(qd):
        _,i=name(b,i); i+=4
    out=[]
    for _ in range(an+ns+ar):
        n,i=name(b,i)
        typ,cls,ttl,sz=struct.unpack_from('!HHIH',b,i);i+=10;end=i+sz
        if end>len(b):raise ValueError('truncated record')
        v=None
        if cls&0x7fff==1 and ttl:
            if typ==12:v,j=name(b,i);assert j==end
            if typ==33 and sz>=7:
                port=struct.unpack_from('!H',b,i+4)[0];host,j=name(b,i+6);assert j==end
                v=(port,host)
            elif typ==1 and sz==4:v=socket.inet_ntoa(b[i:end])
            elif typ==16:
                v={};j=i
                while j<end:
                    ln=b[j];j+=1
                    if j+ln>end:raise ValueError('truncated TXT record')
                    x=b[j:j+ln].decode('utf8','replace');j+=ln
                    k,sep,y=x.partition('=')
                    if sep:v[k.lower()]=y
        if v is not None:out.append((n,typ,v))
        i=end
    return out
def wifi_ipv4():
    s=subprocess.check_output(['ip','-4','addr','show','dev','wlan0'],text=True,timeout=3)
    m=re.search(r'\binet (\d+\.\d+\.\d+\.\d+/\d+)',s)
    if not m:raise RuntimeError('Enable Wi-Fi and join a network first')
    return ipaddress.IPv4Interface(m[1])
def browse(seconds=5):
    iface=wifi_ipv4();db={};names=set();asked=set();deadline=time.monotonic()+seconds
    def ask(sock,n,t):
        key=(n.lower(),t)
        if key in asked or len(asked)>=64:return
        try:sock.sendto(query(n,t),MCAST);asked.add(key)
        except ValueError:pass
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
        s.bind((str(iface.ip),0))
        s.setsockopt(socket.IPPROTO_IP,socket.IP_MULTICAST_IF,iface.ip.packed)
        s.setsockopt(socket.IPPROTO_IP,socket.IP_MULTICAST_TTL,255)
        s.settimeout(.25)
        ask(s,SERVICE,12)
        while time.monotonic()<deadline:
            try:b,peer=s.recvfrom(9000)
            except socket.timeout:continue
            try:
                if ipaddress.IPv4Address(peer[0]) not in iface.network:continue
                for n,t,v in records(b):
                    db[(n.lower(),t)]=v
                    if n.lower()==SERVICE and t==12 and v.lower().endswith('.'+SERVICE):
                        if len(names)>=16:continue
                        names.add(v);ask(s,v,33);ask(s,v,16)
                for v in names:
                    srv=db.get((v.lower(),33))
                    if srv:ask(s,srv[1],1)
            except (AssertionError,ValueError,struct.error):continue
    result=[]
    for v in names:
        srv=db.get((v.lower(),33));txt=db.get((v.lower(),16))
        if not srv or not txt:continue
        ip=db.get((srv[1].lower(),1));device=txt.get('deviceid','')
        if not ip or ipaddress.IPv4Address(ip) not in iface.network or not re.fullmatch(r'(?:[A-Fa-f0-9]{2}:){5}[A-Fa-f0-9]{2}|[A-Fa-f0-9]{12}',device):continue
        if not 1<=srv[0]<=65535:continue
        label=v[:-len('.'+SERVICE)]
        label=''.join(x for x in label if x.isprintable())[:80]
        result.append(dict(name=label,ip=ip,device_id=device,port=srv[0]))
    return sorted(result,key=lambda x:x['name'].casefold())
if __name__=='__main__':print(json.dumps(browse(),ensure_ascii=False))
