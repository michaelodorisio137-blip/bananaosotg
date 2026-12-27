# MichaelDS: conservative 2D Scene Layout

Exact 28.41 corresponding source includes the patched melonDS and bananads trees. The pinned SuperDrastic third-party rcheevos source is restored from its recorded commit for the ARM64 KMS frontend. DS patch adds persistent Scene Layout menu default on, safe evidence for scrolling text-BG world cells and live native-edge sprite continuations using object tile data, without modifying any native game framebuffer or guest game state. Mixed 3D paths remain unchanged. Unsupported or unproven data falls back to the old compositor; full offscreen actors and arbitrary compressed scene maps are not claimed.

Synthetic helper tests: 128,000 independent 4/8bpp cases, exact world-cell observations and alias rejection, priority, fallback, both axes. Production GPU2D and GPU_Banana translation units pass host syntax checks. Use workflow for ARM64 packaging and actual board loader check. Physical testing still pending.
