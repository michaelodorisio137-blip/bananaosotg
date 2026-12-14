#!/bin/bash
# Preserve every property of the published RG DS DTB except the new IMU node.
set -euo pipefail
old=$1
out=$2
test "$old" != "$out"
test "$(fdtget -t s "$old" / compatible)" = "anbernic,rg-ds rockchip,rk3568"
bus=$(fdtget -t s "$old" /aliases i2c2)
test "$bus" = /i2c@fe5b0000
test "$(fdtget -t s "$old" "$bus" status)" = okay
node=$bus/imu@68
if fdtget -l "$old" "$bus" | grep -Eq '@(0*)68$'; then
    echo 'I2C address 0x68 already present; refusing to create a duplicate node' >&2
    exit 1
fi
cp "$old" "$out"
fdtput -c "$out" "$node"
fdtput -t s "$out" "$node" compatible invensense,icm42607p
fdtput -t x "$out" "$node" reg 68
fdtput -t s "$out" "$node" mount-matrix -- -1 0 0 0 1 0 0 0 -1
test "$(fdtget -t s "$out" "$node" compatible)" = invensense,icm42607p
test "$(fdtget -t x "$out" "$node" reg)" = 68
test "$(fdtget -t s "$out" "$node" mount-matrix)" = "-1 0 0 0 1 0 0 0 -1"
tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT
cp "$out" "$tmp"
fdtput -r "$tmp" "$node"
diff -u <(dtc -q -s -I dtb -O dts "$old") <(dtc -q -s -I dtb -O dts "$tmp")
echo 'PASS: only ICM-42607P at i2c2 address 0x68 added'
