# MikeOS 28.60 – combined Wario speed and SML2 full scene

Build from the exact checksum-verified 28.59 candidate, including Wario
Land 1 speed repair and original Wario 3 fixes. 28.58 remains the public
feed until this candidate is authorized for publication.

SML2 original and verified DX: render from the decoded live metatile
map, clamp the viewport—not the guest camera—inside the real room;
preserve native 1:1 pixels and side OAM. The DX tile-indexed attribute
producer proves background RGB even on contextual-priority pipes.
Only a known grass/dirt pair followed by the actual blank boundary
sentinel admits live soil continuation; pits remain real. At stable
camera proof, bypass duplicate generic rendering, cache tile data per
8-row band, and skip pixels replaced by native LCD or absent side OAM.
The grouped original HUD glyphs are transparent and spaced at the top,
with a one-pixel black outline. Wario Land 1 uses the same top HUD
helper, preserving its native monochrome contrast and map/gameplay
layout. Wario Land 3 does not change.

Retail replay evidence (private user-supplied ROMs, no redistribution):
SML2 DX 3000 native frames exact, 2137/2137 qualified gameplay scenes
complete; SML2 DMG 3000 native frames exact, 1571 completed.
WL1 6500 raw LCD frames exact, 1423 map frames exact including all
407 moving frames, and 123 sampled HUD changes limited to the permitted
top and old bottom HUD strips. WL3 all 4799 native and expanded hashes
exact. Host median CPU: SML2 DX 2.802→2.183ms; actual active Wario1
map 1.785→1.147ms and gameplay 2.598→2.235ms against 28.58.
Physical RG DS speed is not verified; native cadence ~59.73 fps is
required and must be measured against the existing opt-in speed probe.
Synthetic frame oracle + native HUD/outline/overlap/pit tests run in
ARM64 CI; the aggregate retail replay evidence is bound to the exact
source patch and catalog SHA256 before the candidate is built.

Color Hacks: add author-published Wario Land RE v1.2 IPS entry matching
the original World cartridge checksum, with the exact archive/patch and
output digests. User's original remains unchanged; actual private
installer replay produced 9322bb17319fdd8df713557fac4ba560caf4048b45aef76f81ee6aef805571ab
and a second scan detected the existing variant. RE expansion is still
research-pending; the patch installer availability is not a claim that
its scene viewport is fixed. Do not publish or include ROMs, private
screen captures, save states, or protected game audio.
