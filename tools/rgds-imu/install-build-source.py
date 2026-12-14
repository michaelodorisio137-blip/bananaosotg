#!/usr/bin/env python3
"""Backport only the upstream RG DS IMU driver to the pinned v7.2.7 build."""
import shutil
import sys
from pathlib import Path
base, upstream = map(Path, sys.argv[1:])
board = Path("buildroot/board/rgds")
source = upstream / board / "imu/inv_icm42607"
dest = base / board / "imu/inv_icm42607"
assert (source / "inv_icm42607_i2c.c").is_file()
assert "invensense,icm42607p" in (source / "inv_icm42607_i2c.c").read_text()
shutil.copytree(source, dest)
external = base / "buildroot/external.mk"
s = external.read_text()
anchor = '\tcp $(BANANA_RGDS)/dts/*.dts $(LINUX_DIR)/arch/arm64/boot/dts/rockchip/'
assert s.count(anchor) == 1 and "inv_icm42607" not in s
hook = r'''	cp -r $(BANANA_RGDS)/imu/inv_icm42607 $(LINUX_DIR)/drivers/iio/imu/
	grep -Fq 'drivers/iio/imu/inv_icm42607/Kconfig' $(LINUX_DIR)/drivers/iio/imu/Kconfig || \
		echo 'source "drivers/iio/imu/inv_icm42607/Kconfig"' >> $(LINUX_DIR)/drivers/iio/imu/Kconfig
	grep -Fq 'obj-y += inv_icm42607/' $(LINUX_DIR)/drivers/iio/imu/Makefile || \
		echo 'obj-y += inv_icm42607/' >> $(LINUX_DIR)/drivers/iio/imu/Makefile
'''
external.write_text(s.replace(anchor, hook + anchor))
fragment = base / board / "linux-banana.fragment"
s = fragment.read_text()
assert "CONFIG_INV_ICM42607" not in s
fragment.write_text(s + "\n# RG DS motion sensor, built in on the existing kernel.\nCONFIG_INV_ICM42607=y\nCONFIG_INV_ICM42607_I2C=y\n")
