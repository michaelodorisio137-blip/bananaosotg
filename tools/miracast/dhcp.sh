#!/bin/sh
# Apply only a DHCP lease to the temporary P2P interface, never default routes/DNS.
case "$interface" in p2p-*) ;; *) exit 1 ;; esac
case "$1" in
bound|renew)
  case "$ip" in ''|*[!0-9.]*) exit 1 ;; esac
  prefix=$(printf '%s\n' "$subnet" | awk -F. 'NF==4 {n=0;z=0;for(i=1;i<=4;i++){v=$i;for(b=128;b>=1;b/=2){if(v>=b){if(z)exit 1;n++;v-=b}else z=1}} print n}') || exit 1
  [ -n "$prefix" ] || exit 1
  ip addr replace "$ip/$prefix" dev "$interface"
  ;;
deconfig) ;;
esac
