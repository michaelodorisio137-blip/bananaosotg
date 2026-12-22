# Experimental RetroArch sender (not an OTA)
Actual OTA27 RetroArch KMS launcher relies on banana-leaseshim.so for top-only lease.
The v1.22.2 KMS driver calls the producer immediately before its real EGL swap.
It captures the final default GLES framebuffer with one isolated GPU blit, not a
CPU copy/readback, using one private linear XRGB8888 BO; native fence and receiver
ACK are both necessary before reusing it. No waits in capture. Running out of
reflection buffers drops mirror frames and leaves the top swapchain alone.
Disabled without an inherited AF_UNIX seqpacket endpoint. Only GLES3, zero-MSAA,
linear import-capable drivers qualify. Context/mode switch stops reflection
to avoid serial reuse; normal display stays available. No launcher/UI gate is changed here.
Host and ARM64 compilation cannot prove actual Mali scanout, orientation, frame timing
or audio. Test on RG DS with the shared owner's explicit test flag and real post-shader
scene; measure top and bottom cadence/audio on/off and double-tap/10s/restore behavior.
Saturn/PS1/PSP are not declared supported; their real wrappers, contexts and lease
behavior must be independently exercised. Do not ship this staging branch.
