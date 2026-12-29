set -ex
p="$PWD/recipe/mikeos-32869-scenes"
python3 recipe/mgba-gles-preview.py mgba
python3 recipe/mgba-polygon-trace.py mgba
python3 recipe/layers.py render mgba
python3 recipe/gba-fix.py core mgba
python3 recipe/t2mgba-integrate.py build mgba
for t in patch-gba-render-probe.py patch-gba-overlay-recovery.py patch-dkc-world.py patch-auto-scene.py patch-gba-speed.py; do
  python3 "recipe/$t" mgba
done
python3 recipe/patch-wide-scene.py mgba
prior="$PWD/recipe/mikeos-32842-scene"
(cd mgba; patch -p1 < "$prior/gba-default.patch")
(cd mgba; patch -p1 < "$prior/gba-coverage.patch")
(cd mgba; patch -p1 < "$prior/gba-perf.patch")
(cd mgba; patch -p1 < "$PWD/../recipe/mikeos-32843-titles/gba-crash.patch")
(cd mgba; patch -p1 < "$PWD/../recipe/mikeos-32844-engines/gba-wide-ram.patch")
(cd mgba; patch -p1 < "$PWD/../recipe/mikeos-32844-engines/gba-engines.patch")
prior45="$PWD/recipe/mikeos-32845-game-fixes"
(cd mgba; patch -p1 < "$prior45/gba-title-fixes.patch")
(cd mgba; patch -p1 < "$prior45/gba-title-gpu.patch")
for h in dimps-world.h mario-world.h wario4-world.h dkc-catalog.h dkc-catalog-world.h klonoa-world.h vv-world.h banjo-world.h kirby-gba-world.h; do
  cp "$prior45/$h" mgba/
done
prior47="$PWD/recipe/mikeos-32847-rare-scenes"
(cd mgba; patch -p1 < "$prior47/rare-integration.patch")
for h in rare-direct-world.h dkc-catalog-world.h dk_internal.h dkcomp.h gbahuff50.c gbahuff60.c; do cp "$prior47/$h" mgba/; done
prior48="$PWD/recipe/mikeos-32848-render-speed"
(cd mgba; patch -p1 < "$prior48/gba-mask.patch")
prior50="$PWD/recipe/mikeos-32850-mario-scenes"
(cd mgba; patch -p1 < "$prior50/gba-mario.patch")
prior51="$PWD/recipe/mikeos-32851-mario-window"
(cd mgba; patch -p1 < "$prior51/gba-window.patch")
prior53="$PWD/recipe/mikeos-32853-room-scenes"
(cd mgba; patch -p1 < "$prior53/gba-sonic-room.patch")
cp "$prior53/wario4-world.h" mgba/
prior54="$PWD/recipe/mikeos-32854-mario-scenes"
(cd mgba; patch -p1 < "$prior54/gba-mario-scenes.patch")
cp mgba/src/gba/renderers/video-software.c previous-software.c
cp mgba/src/gba/renderers/gl.c previous-gl.c
prior55="$PWD/recipe/mikeos-32855-universal-speed"
(cd mgba; patch -p1 < "$prior55/gba-universal-speed.patch")
prior64="$PWD/recipe/mikeos-32864-scene-recovery"
(cd mgba; patch -p1 < "$prior64/gba-recovery.patch")
prior65="$PWD/recipe/mikeos-32865-dkc-trilogy"
(cd mgba; patch -p1 < "$prior65/gba-dkc-trilogy.patch")
prior66="$PWD/recipe/mikeos-32866-dkc-levels"
(cd mgba; patch -p1 < "$prior66/gba-dkc-levels.patch")
python3 "$prior66/verify-evidence.py" "$prior66/evidence.json" "$prior66/gba-dkc-levels.patch"
prior67="$PWD/recipe/mikeos-32867-half-reflection"
(cd mgba; patch -p1 < "$prior67/gba-reflection.patch")
python3 "$prior55/test-obj-cache.py" previous-software.c mgba/src/gba/renderers/video-software.c mgba/include
python3 "$prior55/test-obj-cache.py" previous-gl.c mgba/src/gba/renderers/gl.c mgba/include
(cd mgba; patch -p1 < "$p/gba-combined.patch")
(cd mgba; patch -p1 < "$p/sma2-floor-continuation.patch")
cp "$p/scene-edge-repeat.h" mgba/
(cd mgba; patch -p1 < "$p/scene-edge-repeat.patch")
cp "$p/dkc-precache.h" mgba/
(cd mgba; patch -p1 < "$p/dkc-precache.patch")
w4="$PWD/recipe/mikeos-wario4-panel-review"
cp "$w4/wario4-panel.h" "$w4/wario4-shoes.h" "$w4/wario4-boss.h" mgba/
(cd mgba; patch -p1 < "$w4/wario4-panels.patch"; patch -p1 < "$w4/wario4-map-origin.patch"; patch -p1 < "$w4/wario4-retail-world.patch"; patch -p1 < "$w4/wario4-shoes.patch")