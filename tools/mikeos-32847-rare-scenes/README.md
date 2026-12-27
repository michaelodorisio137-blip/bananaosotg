# MikeOS 28.47 Rare scene repair candidate

Reconstruct the exact 28.46 GBA renderer (28.45 core carried forward), then apply
rare-integration.patch and copy the supplied headers and C files into mGBA.
DKC1 Europe catalog all 113 rooms resolved, live proof gates all output. DKC2
and DKC3 Rare Huffman 0x50/0x60 package uses Kingizor/dkcomp MIT commit
0b7c7ef5cbd6bcc226deba39294dfa153fe05e29 with bounded exact-size output.
Five DKC3 tile references remain unresolved and fail closed. Independent
checkpoint supplied source-derived DKC2 ship / DKC3 overworld direct layers.
Integration keeps 28.45 multi-layer GPU palette texture, current renderer
fallbacks, native center, authentic pixels and input/state unchanged.
Donald Duck Advance removes repeated fixed HUD from exterior only when
live register signature matches. Original video, audio, and ROM bytes remain
unchanged. No ROMs, assets, saves or private captured states are distributed.
Not a claim of all-level correctness or physical speed.
