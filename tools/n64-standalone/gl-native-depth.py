"""Separate expanded color from native software depth in the default renderer."""
from pathlib import Path
import sys

src = Path(sys.argv[1]) / "src"

def edit(name, old, new):
    p = src / name
    s = p.read_text()
    if s.count(old) != 1:
        raise SystemExit(f"{name}: expected unique anchor: {old[:90]}")
    p.write_text(s.replace(old, new, 1))

# Keep native HLE display-list and trivial triangle rejections during software
# depth emulation. This pass extends triangles already admitted by those gates.
edit("GraphicsDrawer.cpp",
     """	if (config.frameBufferEmulation.copyDepthToRDRAM == Config::cdSoftwareRender ||
		gSP.viewport.vscale[0] <= 0 || gSP.viewport.vscale[1] <= 0)""",
     """	if (gSP.viewport.vscale[0] <= 0 || gSP.viewport.vscale[1] <= 0)""")
edit("GraphicsDrawer.cpp",
     """edge::ClipPlanes azN64SceneClip() {
    return""",
     """edge::ClipPlanes azN64SceneClip() {
    if (config.frameBufferEmulation.copyDepthToRDRAM == Config::cdSoftwareRender)
        return {};
    return""")

edit("SoftwareRender.cpp", '#include "SoftwareRender.h"', '#include "SoftwareRender.h"\n#include "AzeezEdge.h"')
edit("SoftwareRender.cpp", """	for (u32 i = 0; i < _numElements; i += 3) {
		u32 orbits = 0;
		u32 modify = 0;""",
"""	// Reuse clipping storage across this batch instead of allocating per primitive.
	std::vector<vertexclip> vclip;
	std::vector<SPVertex> nativeDepthVertices;
	const bool splitDepth = needResterise && edge::activeClip.valid;
	for (u32 i = 0; i < _numElements; i += 3) {
		u32 orbits = 0;
		u32 modify = 0;""")
edit("SoftwareRender.cpp", """			auto prevNumVtx = vResult.size();
			clipInHomogeneousSpace(vCopy, vResult);""",
"""			const bool cull = ((orbits & CLIP_W) == 0);
			if (splitDepth) {
				nativeDepthVertices.clear();
				// The clipper mutates input vertices in place.
				SPVertex depthCopy[3] = { vCopy[0], vCopy[1], vCopy[2] };
				{
					const edge::ScopedClip nativeClip(edge::ClipPlanes{});
					clipInHomogeneousSpace(depthCopy, nativeDepthVertices);
				}
				if (!nativeDepthVertices.empty()) {
					vclip.resize(nativeDepthVertices.size());
					bool clockwise = true;
					if (calcScreenCoordinates(nativeDepthVertices.data(), vclip.data(), vclip.size(), cull, clockwise)) {
						for (size_t l = 0; l < vclip.size(); l += 3)
							rasterise(vclip.data() + l, clockwise);
					}
				}
			}
			auto prevNumVtx = vResult.size();
			clipInHomogeneousSpace(vCopy, vResult);""")
edit("SoftwareRender.cpp", """			std::vector<vertexclip> vclip(numVertex);
			const bool cull = ((orbits & CLIP_W) == 0);""",
"""			vclip.resize(numVertex);""")
edit("SoftwareRender.cpp", """			if (needResterise) {
				for (size_t l = 0; l < numVertex; l += 3)
					rasterise(vclip.data() + l, clockwise);
			} else {""",
"""			if (needResterise) {
				if (!splitDepth) {
					for (size_t l = 0; l < numVertex; l += 3)
						rasterise(vclip.data() + l, clockwise);
				}
			} else {""")
