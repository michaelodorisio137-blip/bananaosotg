#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
cfg=BananaLinux/buildroot/configs/banana_rgds_defconfig
python3 - "$cfg" <<'PY'
from pathlib import Path
import sys
p=Path(sys.argv[1])
keys=['BR2_PACKAGE_WPA_SUPPLICANT_AP_SUPPORT','BR2_PACKAGE_WPA_SUPPLICANT_WIFI_DISPLAY','BR2_PACKAGE_WPA_SUPPLICANT_WPS']
s=[x for x in p.read_text().splitlines() if not any(x.startswith(k+'=') or x=='# '+k+' is not set' for k in keys)]
p.write_text('\n'.join(s+[k+'=y' for k in keys])+'\n')
PY
make -C BananaLinux wpa_supplicant-rgds
target=BananaLinux/output/rgds/target
conf=BananaLinux/output/rgds/.config
for key in AP_SUPPORT WIFI_DISPLAY CLI WPA3 WPS; do grep -qx "BR2_PACKAGE_WPA_SUPPLICANT_$key=y" "$conf"; done
wcfg=$(find BananaLinux/output/rgds/build -path '*/wpa_supplicant-*/wpa_supplicant/.config' -print -quit)
test -n "$wcfg"
grep -qx CONFIG_P2P=y "$wcfg"
grep -qx CONFIG_WPS=y "$wcfg"
grep -qx CONFIG_WIFI_DISPLAY=y "$wcfg"
out=menu-output
mkdir -p "$out/usr/libexec/banana"
for name in wpa_supplicant wpa_cli; do
    file=$(find "$target" -type f -name "$name" -print -quit)
    test -n "$file"
    readelf -h "$file" | grep -q AArch64
    install -D -m755 "$file" "$out/${file#"$target/"}"
done
wpa=$(find "$out" -name wpa_supplicant -type f -print -quit)
strings "$wpa" | grep -Fx P2P_FIND >/dev/null
strings "$wpa" | grep -F WPS_PBC >/dev/null
strings "$wpa" | grep -F WFD_SUBELEM_SET >/dev/null
install -m755 tools/miracast/source.py "$out/usr/libexec/banana/miracast-python"
install -m755 tools/miracast/launch.sh "$out/usr/libexec/banana/miracast-source"
sh -n tools/miracast/launch.sh
install -m755 tools/miracast/dhcp.sh "$out/usr/libexec/banana/miracast-dhcp"
python3 -m py_compile tools/miracast/source.py
python3 tools/miracast/test_source.py
sh -n tools/miracast/dhcp.sh
echo 'PASS: Wi-Fi Direct and WFD supplicant, host protocol tests, isolated DHCP'
