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
python3 -m pip install --disable-pip-version-check --only-binary=:all: --platform manylinux2014_aarch64 --platform manylinux_2_28_aarch64 --platform manylinux_2_17_aarch64 --implementation cp --python-version 3.11 --abi cp311 --target "$DEST/site" pyserial==3.5 pyusb==1.3.1 reedsolo==1.7.0 Pillow==11.3.0 requests==2.32.5 python-dateutil==2.9.0.post0 packaging==25.0
# Build a private AArch64 libusb; do not depend on system library discovery
# or replace libraries in the baseline rootfs.
sudo apt-get install -y gcc-aarch64-linux-gnu libc6-dev-arm64-cross autoconf automake libtool pkg-config
git init -q "$T/libusb"
git -C "$T/libusb" fetch --depth=1 https://github.com/libusb/libusb.git 15a7ebb4d426c5ce196684347d2b7cafad862626
git -C "$T/libusb" checkout -q FETCH_HEAD
test "$(git -C "$T/libusb" rev-parse HEAD)" = 15a7ebb4d426c5ce196684347d2b7cafad862626
(cd "$T/libusb"; autoreconf -fi; ./configure --host=aarch64-linux-gnu --disable-udev --disable-static --enable-shared --prefix=/usr CC=aarch64-linux-gnu-gcc; make -j2)
mkdir -p "$DEST/lib"
install -m755 "$(readlink -f "$T/libusb/libusb/.libs/libusb-1.0.so.0")" "$DEST/lib/libusb-1.0.so.0"
readelf -h "$DEST/lib/libusb-1.0.so.0" | grep -q AArch64
cp "$T/libusb/COPYING" "$ROOT/usr/share/azeez-cart/libusb-LICENSE"
printf '%s\n' 'libusb source: https://github.com/libusb/libusb/tree/15a7ebb4d426c5ce196684347d2b7cafad862626' >> "$ROOT/usr/share/azeez-cart/SOURCE"
# Remove only non-runtime test and bytecode files; keep package license notices.
find "$DEST" -type d -name __pycache__ -prune -exec rm -rf {} +
python3 tools/cartridge/integrate.py "$ROOT"
python3 -m py_compile tools/cartridge/ch340_usb.py tools/cartridge/cartridge.py tools/cartridge/camera.py tools/cartridge/flash_cli.py tools/cartridge/error_screen.py tools/cartridge/integrate.py
# Smoke-test packaged AArch64 interpreter, libusb ABI and actual CLI against target rootfs.
# The chroot has no USB bus; Linux libusb built without udev requires usbfs even with discovery disabled.
# Do not call libusb_init here. Actual hardware discovery remains enabled in the device runtime.
sudo apt-get install -y qemu-user-static
sudo env QEMU_LD_PREFIX="$ROOT" PYTHONPATH="$DEST/site" "$DEST/python/bin/python3" -V || true
sudo cp "$(command -v qemu-aarch64-static)" "$ROOT/tmp/az-cart-qemu"
sudo chroot "$ROOT" /tmp/az-cart-qemu /usr/lib/azeez-cart/python/bin/python3 -c 'import sys;sys.path.insert(0,"/usr/lib/azeez-cart/site");import ctypes, logging; logging.basicConfig(level=logging.DEBUG); ctypes.CDLL("/usr/lib/azeez-cart/lib/libusb-1.0.so.0"); import serial, PIL, requests, reedsolo, usb.backend.libusb1; usb.backend.libusb1._lib=usb.backend.libusb1._load_library(lambda name: "/usr/lib/azeez-cart/lib/libusb-1.0.so.0"); usb.backend.libusb1._setup_prototypes(usb.backend.libusb1._lib); assert usb.backend.libusb1._lib.libusb_get_version();from FlashGBX.FlashGBX import main; print("FlashGBX ARM64 imports and libusb ABI passed; USB discovery requires real hardware")'
# Exercise the actual entrypoint, parser and imports, not only importing main.
sudo mkdir -p "$ROOT/tmp/az-cart-test"
sudo chroot "$ROOT" /tmp/az-cart-qemu /usr/lib/azeez-cart/python/bin/python3 -c 'import os,sys;sys.path.insert(0,"/usr/lib/azeez-cart/site");os.environ["HOME"]="/tmp/az-cart-test";sys.argv=["flash_cli.py","--cli","--no-plugins","--help"];import runpy;runpy.run_path("/usr/share/azeez-cart/flash_cli.py",run_name="__main__")' > "$T/cli-help"
grep -q -- '--device-port' "$T/cli-help"
grep -q -- '--gbcamera-live-image' "$T/cli-help"
sudo rm -rf "$ROOT/tmp/az-cart-test"
sudo rm "$ROOT/tmp/az-cart-qemu"
echo "PASS: actual ARM64 FlashGBX command parser and cartridge entrypoint"
