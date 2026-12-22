#!/usr/bin/env python3
"""Prepare an opt-in experimental Buildroot checkout, never a release feed.

Run after shipped banana-ui overlays. It changes the developer checkout only.
Package host/target Mesa independently; no replacement or OTA publication.
"""
from pathlib import Path
import shutil
import subprocess
import sys

root = Path(sys.argv[1]).resolve()
here = Path(__file__).resolve().parent
ui = root/'ui'
base = root/'buildroot'/'package'
frontend = base/'bananafront'
uimk = base/'banana-ui'/'banana-ui.mk'
fm = frontend/'bananafront.mk'
make = ui/'Makefile'
for p in (uimk, fm, make):
    if not p.is_file():
        raise SystemExit(f"Not a BananaLinux Buildroot source tree: {p}")
um = uimk.read_text()
mm = make.read_text()
f = fm.read_text()
d = 'BANANA_UI_DEPENDENCIES = '
if um.count(d) != 1 or 'src/owner-mirror.mk' in mm:
    raise SystemExit("Unexpected or already patched banana-ui build anchors")
f += '''
# Configured only in this experimental developer checkout.
define BANANAFRONT_OTA28_FRAME_LOAN
	cp $(BR2_EXTERNAL_BANANA_PATH)/package/bananafront/az-reflection-transport.h $(@D)/src/
	python3 $(BR2_EXTERNAL_BANANA_PATH)/package/bananafront/ota28-bananafront-producer.py $(@D)
endef
BANANAFRONT_POST_PATCH_HOOKS += BANANAFRONT_OTA28_FRAME_LOAN
'''
# Build C units with the actual target compiler; the native makefile links C++.
recipe = '''MIRROR_PKGS := libdrm gbm egl glesv2
MIRROR_OBJ := mirror-obj/native-session.o mirror-obj/kms-output.o mirror-obj/egl-import.o
mirror-obj/%.o: src/%.c $(wildcard src/*.h)
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -std=gnu11 -O2 $(shell $(PKG_CONFIG) --cflags $(MIRROR_PKGS)) -c -o $@ $<
banana-ui: $(MIRROR_OBJ)
UI_LIBS += $(MIRROR_OBJ) $(shell $(PKG_CONFIG) --libs $(MIRROR_PKGS))
'''
subprocess.run([sys.executable, here/'banana-ui-owner.py',ui/'src'],check=True)
(ui/'src'/'owner-mirror.mk').write_text(recipe)
# Append after the original default target; the helper object rule must not
# steal the default target from banana-ui.
make.write_text(mm+'\ninclude src/owner-mirror.mk\n')
uimk.write_text(um.replace(d,d+'libgbm libegl libgles ',1))
shutil.copyfile(here/'frame-transport.h',frontend/'az-reflection-transport.h')
shutil.copyfile(here/'bananafront-producer.py',frontend/'ota28-bananafront-producer.py')
# Must be visible when Buildroot expands generic-package.
marker='$(eval $(generic-package))'
if f.count(marker) != 1:
    raise SystemExit("Unexpected BananaFront package registration")
start=f.index('\n# Configured only in this experimental developer checkout.')
fm.write_text(f[:start].replace(marker,f[start:]+'\n'+marker))
