# AzeezOS system-wide Vulkan

Baseline: published t3melondsgpu OTA 49108278279. Its standalone DS and GBA binaries, kernel and GLES stack remain unchanged.

- Mesa 26.3.0 PanVK uses Vulkan 1.3-capable Bifrost code; G52 is non-conformant, so the upstream opt-in environment is used only for explicit Vulkan-capable invocations.
- The original Panfrost Mesa 25.0.7 EGL/GLES stack stays installed. No automatic rendering API switch.
- `azeez-vulkan test` enumerates actual ARM Mali PanVK hardware, creates a compute device and verifies 4,096 GPU-written values. It rejects software Vulkan. Host CI separately tests the same code with software allowed.
- RetroArch enables Vulkan while retaining GLES. Mupen64Plus-Next includes ParaLLEl-RDP/RSP while retaining GLideN64. Select Vulkan video driver and ParaLLEl-RDP in the frontend only for deliberate tests. KMS/dual-panel Vulkan presentation must be verified on hardware. PPSSPP already contains Vulkan code; no replacement required for initial runtime enablement, but its Vulkan presentation and expanded 4:3 mode require testing.
- Standalone DS/GBA, Saturn, PS1 and other engines need renderer-specific integration. The system loader does not magically convert GLES or software cores to Vulkan.
- OTA gate checks the exact old release, validates runtime dependencies, preserves all unrelated files and original A/B size, and downloads the release to verify checksums before publishing.
