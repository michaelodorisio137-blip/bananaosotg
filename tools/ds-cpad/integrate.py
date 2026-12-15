#!/usr/bin/env python3
from pathlib import Path
import shutil, sys
root = Path(sys.argv[1])
pkg = root / 'buildroot/package/bananads'
for name in ('patch.py','az-cpad.h','catalog-integrate.py','catalog.h'):
    shutil.copyfile(Path(__file__).with_name(name),pkg/('az-cpad-patch.py' if name=='patch.py' else name))
mask=Path(__file__).parent.parent/'display-mask'
for name in ('ds.py','az-display-mask.h'):
    shutil.copyfile(mask/name,pkg/('az-display-mask.py' if name=='ds.py' else name))
mk = pkg/'bananads.mk'
s = mk.read_text()
anchor='BANANADS_POST_PATCH_HOOKS += BANANADS_AZEEZ_EXPANDED'
assert s.count(anchor)==1
mk.write_text(s.replace(anchor,anchor+'''
define BANANADS_AZEEZ_CPAD
	python3 $(BR2_EXTERNAL_BANANA_PATH)/package/bananads/az-cpad-patch.py $(@D)
	python3 $(BR2_EXTERNAL_BANANA_PATH)/package/bananads/catalog-integrate.py $(@D)
	python3 $(BR2_EXTERNAL_BANANA_PATH)/package/bananads/az-display-mask.py $(@D)
endef
BANANADS_POST_PATCH_HOOKS += BANANADS_AZEEZ_CPAD'''))
