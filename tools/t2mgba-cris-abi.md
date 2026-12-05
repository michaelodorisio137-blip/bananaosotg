# CRIS verified binary investigation
Only the two supplied 4 MiB retail ROM revisions are supported. No ROM bytes distributed.
| Routine | TGR USA CRC 4DD90762 | MTM USA/Europe CRC DD872538 | Evidence |
|---|---|---|---|
| Vertex affine transform | 080048C8 | 080044A0 | exact 208-byte match |
| Perspective projection | 08004998 | 08004570 | exact 252-byte match |
| Matrix composition | 080061E4 | 08005D7C | exact 508-byte match |
| Primitive dispatch/depth bucket setup | 08002E98 | 08002AF4 | exact 724-byte match |
| Textured triangle scan conversion | 080032CC | 08002EB0 | 240/256 ARM words identical, other words context offsets and calls |
| Indexed texture span | 08003170 | 08002DCC | decoded branch target from triangle routine |
ROM SHA256 TGR 1bbb24e62befc3caf9ebfc19fd7c6624169e29a20b4add73c5dac66b21419d24
ROM SHA256 MTM 0785bd8b0caf4560962c5dfad08f3ac9e5cefbe6956f5e95bf3b51d2b878a880

Static triangle ABI: r0 rendering context; r1/r2/r3 pointers to packed signed 16-bit x,y (one 32-bit word); vertex records are 8 bytes in dispatcher; z at +4; original entry stack +0 points to texture descriptor (halfword format at +0, pixel-data pointer +4), +4/+8/+12 point to packed byte UVs. The scan converter shifts x right one bit and uses full y, then interpolates edges and UV in 12 fractional bits. Span reads indexed texture bytes using shifted v and u, writes 8-bit indices to the destination and supports a lookup-table compositing branch. Screen coordinate origin and affine presentation mapping still require live evidence. Original depth sorting and clipping must be preserved, and triangles discarded by earlier game culling cannot be recovered at this hook alone.
The new checksum-gated triangle trace records these arguments and BG2 affine display registers from actual standalone gameplay, not guessed geometry. It does not modify guest instructions or render the captured polygons. Existing reference renderer has synthetic tests only; a game adapter still needs texture data/palette capture, frame-boundary and painter-order confirmation, projection-to-display mapping, clipping/culling changes and GPU implementation. Trace cap 8192 triangles / 256 per frame / 3600 emulated frames. Trace off by default. Start a race, exit normally, copy /data/banana/launch-logs/gba-3d-*.csv and .triangles.csv. Do not enable tracing during performance benchmarking.
