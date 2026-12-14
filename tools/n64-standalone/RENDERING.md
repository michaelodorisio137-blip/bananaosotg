# Standalone N64 Vulkan — hard rendering contract

The target is the RG DS, with an immutable 640x480 top-panel output. This is a separate Mupen64Plus executable plus native Vulkan RDP, not a libretro core or RetroArch wrapper.

* Render native pixels at integer scale, centered on the fixed panel. At 320x240 this is 2x. At 640x480 it is 1x.
* For a smaller progressive mode, enlarge the **actual scene canvas**, keeping its original screen-space origin, native pixel scale, camera center and HUD positions. Do not stretch, crop, zoom or generate a decorative fill.
* Keep depth, original geometry, game timing and game-visible framebuffer layout intact.
* Read the cartridge ID, region and CRC1/CRC2 (normalize z64/v64/n64 header byte order). Use exact ROM/revision profiles only when verified. Detect the current mode from live VI plus RDP framebuffer metadata; ROM defaults never override live changes.
* For split buffers, interlace, non-square VI modes, unusual aspect ratios, or a mode whose native raster exceeds the panel, do not pretend that an arbitrary resize is pixel-perfect. Classify the mode and require a verified render-level solution.
* A 320x240 canvas is preferred for low-resolution games. Exact integer mapping can require a different logical canvas for other modes. The physical output never changes.
* No blanket scissor override or out-of-bounds RDRAM read. Expanded pixels belong in a separate GPU presentation surface. The RDP command stream can be clipped by the RSP before reaching the renderer; geometry not emitted requires RSP/game-specific projection and clipping support, not a scanout tweak.
* Do not publish as universal viewport support until the renderer emits genuinely expanded pixels, central reference pixels compare exactly, HUD and depth stay correct, dynamic mode transitions pass, and device tests confirm GPU acceleration.

Initial implementation: ROM header identity, live VI mode classification and an integer canvas planner. These are prerequisites, not proof of viewport expansion.

## Selecting an output

The standalone package includes `run-n64 vulkan 240 ROM`, `run-n64 vulkan 480 ROM`,
and `run-n64 opengl 480 ROM`. No path uses RetroArch. The launcher isolates
standalone configuration from RetroArch and passes an explicit renderer option.

Vulkan 240p renders the 320×240 logical canvas and displays nearest at exactly
2× on the panel. Vulkan 480p renders directly at 640×480: native high-resolution
frames use 1× rasterization; low-resolution scenes are rendered on the same
canvas with ParaLLEl's 2× GPU rasterizer, not an enlarged scanout. Expanded
textured triangles use command-time texture copies, and HUD rectangles keep
their native clip. Vulkan uses the ordinary VI when the scene cannot be safely
replayed (for example framebuffer feedback, missing clears, or unsupported VI
modes). Those fallback scenes may still have borders. 240p will not downsample
a higher native raster and call it pixel-perfect. GLideN64 is the standalone
OpenGL ES compatibility fallback; it does not share the Vulkan expansion path.

The package is a component build, not an RG DS OTA. Neither a successful build
nor the synthetic tests establish device behavior or universal game support.

### RG DS Wave Race OpenGL candidate
`AZEEZ_N64_WAVERACE_VIEWPORT=1` enables a renderer-side expansion for the
US rev 1 CRC pair (492F4B61 / 04E5146A), limited to the three primary NTSC
320-wide color framebuffers and the known outer scissor/backdrop commands.
The original vertex projection and HUD coordinates are not rescaled. The
matching full-buffer scanout is nearest at 1:1 or 2:1. No general border
detection, changing the aspect ratio, or dropping the game's required
framebuffer readback. Other ROMs remain on the original VI path.

The component launcher accepts OpenGL 240p (render at the native element
scale, exact 2x for 320x240) or 480p, with no MSAA or hybrid resampler.
`AZEEZ_N64_FRAME_STATS=1` logs emulation VI/s and VI framebuffer changes/s separately.
The new Vulkan plugin and DRM surface bridge build together; this is not
evidence that PanVK or display acquisition works on the handheld.

These changes require on-device verification: title and camera/racing over
multiple courses, same HUD position, no black/stale edge pixels, both output
modes, split-screen and fade transitions, and VI/s at the same scene (target
approximately 60 NTSC). No claim of general border removal or measured speed.
