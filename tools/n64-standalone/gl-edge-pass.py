"""Project the existing 3D draw into the whole render target when it is safe.

For the first experiment only 320x240 progressive primary targets are supported.
Nothing is inferred from black pixels. No ROM IDs, stretch, revised projection,
or duplicate 3D pass. The original scissor is restored for 2D and HUD draws.
"""
import sys
from pathlib import Path

src = Path(sys.argv[1]) / "src"
def edit(name, a, b):
    p = src / name
    s = p.read_text()
    if s.count(a) != 1:
        raise SystemExit(f"{name}: unexpected source around {a!r}")
    p.write_text(s.replace(a, b, 1))

header = Path(__file__).with_name("edge-policy.hpp").read_text()
(src / "AzeezEdge.h").write_text(header + r'''
#include <cstdlib>
namespace edge {
inline bool optIn(const char* key) {
    auto s = std::getenv(key);
    return s && s[0] == '1' && s[1] == '\0';
}
inline bool enabled() {
    static const bool value = optIn("AZEEZ_N64_EDGE_PASS");
    return value;
}
}
''')
edit("FrameBuffer.h", "\tbool m_isMainBuffer = false;",
     "\tbool m_isMainBuffer = false;\n\tbool m_edgeDrawn = false;\n\tu32 m_edgeSwap = 0;")
edit("FrameBuffer.cpp", '#include "FrameBuffer.h"', '#include "FrameBuffer.h"\n#include "AzeezEdge.h"\n#include <cstdio>')
edit("FrameBuffer.cpp", "\tm_width = _width;\n\tm_height = _cfb",
     "\tm_width = _width;\n\tm_edgeDrawn = false;\n\tm_height = _cfb")
edit("GraphicsDrawer.cpp", '#include "FrameBuffer.h"', '#include "FrameBuffer.h"\n#include "AzeezEdge.h"\n#include <cstdio>')
edit("GraphicsDrawer.cpp", "void GraphicsDrawer::drawTriangles()",
r'''
// Extend only a perspective draw into a known presentation buffer. Neither
// the emulated RDP scissor nor the vertex projection is edited.
static FrameBuffer* beginEdgeDraw()
{
	if (!edge::enabled() || RSP.LLE || VI.PAL || VI.interlaced ||
		VI.width != 320 || gDP.scissor.mode != 0 ||
		std::abs(gSP.matrix.projection[2][3]) < 0.25f ||
		std::abs(gSP.matrix.projection[3][3]) > 0.001f)
		return nullptr;
	auto* f = frameBufferList().getCurrent();
	if (!f || !f->m_isMainBuffer || f->m_cfb || f->m_isDepthBuffer ||
		f->m_originX || f->m_originY || f->m_width != 320 ||
		(f->m_scale != 1.0f && f->m_scale != 2.0f))
		return nullptr;
	const auto& v = gSP.viewport;
	const float x = std::abs(v.vscale[0]), y = std::abs(v.vscale[1]);
	if (!edge::outer({gDP.scissor.ulx, gDP.scissor.uly, gDP.scissor.lrx, gDP.scissor.lry},
		{v.vtrans[0] - x, v.vtrans[1] - y, v.vtrans[0] + x, v.vtrans[1] + y}))
		return nullptr;
	const bool first = !f->m_edgeDrawn;
	f->m_edgeDrawn = true;
	f->m_edgeSwap = dwnd().getBuffersSwapCount();
	if (first)
		std::fprintf(stderr, "AZN64 edge: main buffer %06X scale %.0f scissor %.1f %.1f %.1f %.1f\n",
			f->m_startAddress, f->m_scale, gDP.scissor.ulx, gDP.scissor.uly, gDP.scissor.lrx, gDP.scissor.lry);
	gfxContext.setScissor(0, 0, static_cast<s32>(320 * f->m_scale), static_cast<s32>(240 * f->m_scale));
	return f;
}

void GraphicsDrawer::drawTriangles()''')
for args in ("triangles.vertices.data(), triangles.elements.data(), triangles.num",
             "m_dmaVertices.data(), nullptr, _numVtx"):
    signature = f"renderTriangles({args});"
    pos = (src / "GraphicsDrawer.cpp").read_text().index(signature)
    assert pos > 0
# Wrap the raster draw and restore the unmodified hardware scissor afterward.
a = """	if (config.frameBufferEmulation.enable != 0) {
		f32 maxY;
		if (config.generalEmulation.enableClipping != 0) {
"""
p = src / "GraphicsDrawer.cpp"
s = p.read_text()
for name in ("void GraphicsDrawer::drawTriangles()", "void GraphicsDrawer::drawDMATriangles"):
    start = s.index(name)
    stop = s.index("if (config.frameBufferEmulation.copyDepthToRDRAM", start)
    mid = s[start:stop]
    assert mid.count(a) == 1
    mid = mid.replace(a, a.replace("\t\tf32 maxY;", "\t\tauto* edgeBuffer = beginEdgeDraw();\n\t\tf32 maxY;"))
    anchor = "\t\tframeBufferList().setBufferChanged(maxY);"
    assert mid.count(anchor) == 1
    mid = mid.replace(anchor, "\t\tif (edgeBuffer)\n\t\t\tupdateScissor(edgeBuffer);\n" + anchor)
    s = s[:start] + mid + s[stop:]
p.write_text(s)

edit("FrameBuffer.cpp", "\tObjectHandle readBuffer;\n\n\tif (pFilteredBuffer->m_pTexture", r'''
	// Match the two hardware modes with no scaling besides exact 2x.
	// Retain the game's own VI on interlace, subimages and transition frames.
	const bool exactEdge = pBuffer->m_edgeDrawn &&
		wnd.getBuffersSwapCount() - pBuffer->m_edgeSwap <= 2 &&
		pFilteredBuffer == pBuffer && pNextBuffer == nullptr &&
		!rdpRes.vi_ispal && !VI.interlaced && !pBuffer->m_cfb &&
		XoffsetLeft == 0 && XoffsetRight == 0 && srcY0 <= 1 &&
		hOffset == 0 && vOffset == 0 &&
		config.frameBufferEmulation.enableOverscan == 0 &&
		edge::exact(pBufferTexture->width, pBufferTexture->height,
			m_overscan.getBufferWidth(), m_overscan.getBufferHeight());
	if (exactEdge) {
		srcCoord[0] = srcCoord[1] = dstCoord[0] = dstCoord[1] = 0;
		srcCoord[2] = pBufferTexture->width;
		srcCoord[3] = pBufferTexture->height;
		dstCoord[2] = 640;
		dstCoord[3] = 480;
		static bool reported[2]{};
		const unsigned mode = srcCoord[2] == 640 ? 1 : 0;
		if (!reported[mode]) {
			reported[mode] = true;
			std::fprintf(stderr, "AZN64 edge: exact %dx%d -> 640x480\n", srcCoord[2], srcCoord[3]);
		}
	}

	ObjectHandle readBuffer;

	if (pFilteredBuffer->m_pTexture''')
a = """	blitParams.filter = downscale || config.generalEmulation.enableHybridFilter > 0 ?
		textureParameters::FILTER_LINEAR :
		textureParameters::FILTER_NEAREST; //upscale; hybridFilter disabled
	if (config.frameBufferEmulation.copyDepthToMainDepthBuffer != 0) {
		blitParams.tex[1] = pBuffer->m_pDepthTexture;"""
edit("FrameBuffer.cpp", a, a.replace("downscale || config.generalEmulation.enableHybridFilter > 0",
                                    "!exactEdge && (downscale || config.generalEmulation.enableHybridFilter > 0)"))
