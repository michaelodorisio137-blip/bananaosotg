#!/bin/bash
set -euo pipefail
ROOT="$(realpath "$1")"
DEST="$ROOT/usr/lib/azeez-cart"
mkdir -p "$DEST/site" "$ROOT/usr/share/azeez-cart"
T="$(mktemp -d)"
trap 'rm -rf "$T"' EXIT
curl -fL --retry 3 'https://github.com/astral-sh/python-build-standalone/releases/download/20261124/cpython-3.11.18%2B20261124-aarch64-unknown-linux-gnu-install_only_stripped.tar.gz' -o "$T/python.tar.gz"
echo "564634e82b57d0b7bb98172594614a693a716bf2c5b33a66a2716c19ffb0233e  $T/python.tar.gz" | sha256sum -c -
tar -xzf "$T/python.tar.gz" -C "$DEST"
git init -q "$T/flashgbx"
git -C "$T/flashgbx" fetch --depth=1 https://github.com/Lesserkuma/FlashGBX.git 5b2398bb36a0c2de0acbea9982fe65869317b02d
git -C "$T/flashgbx" checkout -q FETCH_HEAD
test "$(git -C "$T/flashgbx" rev-parse HEAD)" = 5b2398bb36a0c2de0acbea9982fe65869317b02d
cp -a "$T/flashgbx/FlashGBX" "$DEST/site/"
cp "$T/flashgbx/LICENSE" "$ROOT/usr/share/azeez-cart/FlashGBX-LICENSE"
printf '%s\n' 'FlashGBX source: https://github.com/Lesserkuma/FlashGBX/tree/5b2398bb36a0c2de0acbea9982fe65869317b02d' > "$ROOT/usr/share/azeez-cart/SOURCE"
python3 -m pip install --disable-pip-version-check --only-binary=:all: --platform manylinux2014_aarch64 --platform manylinux_2_28_aarch64 --platform manylinux_2_17_aarch64 --implementation cp --python-version 3.11 --abi cp311 --target "$DEST/site" pyserial==3.5 reedsolo==1.7.0 Pillow==11.3.0 requests==2.32.5 python-dateutil==2.9.0.post0 packaging==25.0
# Remove only non-runtime test and bytecode files; keep package license notices.
find "$DEST" -type d -name __pycache__ -prune -exec rm -rf {} +
python3 tools/cartridge/integrate.py "$ROOT"
python3 -m py_compile tools/cartridge/cartridge.py tools/cartridge/camera.py tools/cartridge/integrate.py
# Smoke-test packaged AArch64 interpreter and the actual CLI against target rootfs.
sudo apt-get install -y qemu-user-static
sudo env QEMU_LD_PREFIX="$ROOT" PYTHONPATH="$DEST/site" "$DEST/python/bin/python3" -V || true
sudo cp "$(command -v qemu-aarch64-static)" "$ROOT/tmp/az-cart-qemu"
sudo chroot "$ROOT" /tmp/az-cart-qemu /usr/lib/azeez-cart/python/bin/python3 -c 'import sys;sys.path.insert(0,"/usr/lib/azeez-cart/site");import serial, PIL, requests, reedsolo;from FlashGBX.FlashGBX import main; print("FlashGBX ARM64 imports passed")'
sudo rm "$ROOT/tmp/az-cart-qemu"
