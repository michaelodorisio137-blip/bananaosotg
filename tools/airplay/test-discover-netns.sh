#!/usr/bin/env bash
# Real multicast request/reply DNS-SD test. Two disposable network namespaces,
# no physical Wi-Fi access, no real receiver or external network traffic.
set -euo pipefail
src=$(realpath "$(dirname "$0")")
NS1="mikeos-airplay-client-$$"; NS2="mikeos-airplay-tv-$$"
cleanup(){
  sudo ip netns pids "$NS1" 2>/dev/null | xargs -r sudo kill 2>/dev/null || true
  sudo ip netns pids "$NS2" 2>/dev/null | xargs -r sudo kill 2>/dev/null || true
  sudo ip netns del "$NS1" 2>/dev/null || true
  sudo ip netns del "$NS2" 2>/dev/null || true
}
trap cleanup EXIT
sudo ip netns add "$NS1"
sudo ip netns add "$NS2"
sudo ip link add aptest1 type veth peer name aptest2
sudo ip link set aptest1 netns "$NS1"
sudo ip link set aptest2 netns "$NS2"
sudo ip -n "$NS1" link set aptest1 name wlan0
sudo ip -n "$NS1" addr add 192.0.2.2/24 dev wlan0
sudo ip -n "$NS1" link set wlan0 up
sudo ip -n "$NS1" route add 224.0.0.0/4 dev wlan0
sudo ip -n "$NS2" addr add 192.0.2.1/24 dev aptest2
sudo ip -n "$NS2" link set aptest2 up
sudo ip -n "$NS2" route add 224.0.0.0/4 dev aptest2
sudo ip netns exec "$NS2" python3 -u - "$src" <<'PY' &
import sys,socket,struct
sys.path.insert(0,sys.argv[1]);import discover
service=discover.wire_name(discover.SERVICE)
instance=discover.wire_name('Fixture TV._airplay._tcp.local.')
host=discover.wire_name('fixture.local.')
def rr(n,t,d):return n+struct.pack('!HHIH',t,1,120,len(d))+d
def txt(x):b=x.encode();return bytes([len(b)])+b
reply=struct.pack('!6H',0,0x8400,0,4,0,0)+rr(service,12,instance)+rr(instance,33,struct.pack('!HHH',0,0,7000)+host)+rr(instance,16,txt('deviceid=AA:BB:CC:DD:EE:FF'))+rr(host,1,socket.inet_aton('192.0.2.1'))
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);s.bind(('',5353))
s.setsockopt(socket.IPPROTO_IP,socket.IP_ADD_MEMBERSHIP,socket.inet_aton('224.0.0.251')+socket.inet_aton('192.0.2.1'))
while True:
    q,peer=s.recvfrom(4096)
    if peer[0]=='192.0.2.2':s.sendto(reply,peer)
PY
sleep 1
sudo ip netns exec "$NS1" python3 "$src/discover.py" | python3 -c 'import json,sys;a=json.load(sys.stdin);assert a==[{"name":"Fixture TV","ip":"192.0.2.1","device_id":"AA:BB:CC:DD:EE:FF","port":7000}],a;print("PASS: actual DNS-SD multicast query and LAN response with advertised TV identity")'
