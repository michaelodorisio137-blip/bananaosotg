#!/usr/bin/env python3
"""Pin WPEPlatform in the separate RG DS prototype Buildroot checkout."""
from pathlib import Path
import re
import sys
root = Path(sys.argv[1])
p = root / ".buildroot/package/wpewebkit/wpewebkit.mk"
s = p.read_text()
assert s.count("WPEWEBKIT_VERSION = 2.50.5") == 1
s = s.replace("WPEWEBKIT_VERSION = 2.50.5", "WPEWEBKIT_VERSION = 2.54.5", 1)
anchor = "$(eval $(cmake-package))"
assert s.count(anchor) == 1
s = s.replace(anchor, """# Native RG DS screen ownership comes from SDL KMSDRM, not from WPE.
WPEWEBKIT_DEPENDENCIES += libxkbcommon sqlite libxml2
WPEWEBKIT_CONF_OPTS += \\
	-DENABLE_WPE_PLATFORM=ON \\
	-DENABLE_WPE_PLATFORM_DRM=OFF \\
	-DENABLE_WPE_PLATFORM_WAYLAND=OFF \\
	-DENABLE_WPE_PLATFORM_HEADLESS=ON \\
	-DENABLE_WPE_LEGACY_API=OFF \\
	-DENABLE_GAMEPAD=OFF

""" + anchor, 1)
p.write_text(s)

p = root / ".buildroot/package/wpewebkit/wpewebkit.hash"
s, count = re.subn(r"(?m)^sha256\s+[0-9a-f]{64}\s+wpewebkit-2\.50\.5\.tar\.xz\s*$",
                  "sha256  f9b8bad19d2873a5a433b2d69877319ad1d910cb10fce7d35e2ae8ac42f6f77c  wpewebkit-2.54.5.tar.xz", p.read_text())
assert count == 1
p.write_text(s)

p = root / "buildroot/configs/banana_rgds_defconfig"
s = p.read_text()
for k in ("WPEWEBKIT", "WPEWEBKIT_SANDBOX", "LIBXKBCOMMON", "GLIB_NETWORKING", "SQLITE", "LIBXML2", "DEJAVU"):
    key = "BR2_PACKAGE_" + k
    assert not re.search(rf"(?m)^({key}=|# {key} is not set)", s), key
    s = s.rstrip()+"\n"+key+"=y\n"
p.write_text(s)
print("Pinned WPE WebKit 2.54.5 with sandbox and TLS for the RG DS SDK probe.")
