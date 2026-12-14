"""Wire verified per-ROM draw rectangles into GLideN64's 3D clip and scanout."""
import sys
from pathlib import Path

src = Path(sys.argv[1]) / "src"

def edit(path, old, new, count=1):
    p = src / path
    s = p.read_text()
    if s.count(old) != count:
        raise SystemExit(f"{path}: expected {count} matches for {old[:60]!r}")
    p.write_text(s.replace(old, new))

p = src / "AzeezEdge.h"
p.write_text(p.read_text() + (Path(__file__).with_name("profile-edge.hpp").read_text()
                             .replace('#include "edge-policy.hpp"', "")))

edit("FrameBuffer.h", "bool m_edgeDrawn = false;", "bool m_edgeDrawn = false;\n\tbool m_profileDrawn = false;")
edit("FrameBuffer.cpp", "\tm_edgeDrawn = false;", "\tm_edgeDrawn = false;\n\tm_profileDrawn = false;")

edit("GraphicsDrawer.cpp", "static FrameBuffer* beginEdgeDraw()", "static FrameBuffer* edgeCandidate()")
edit("GraphicsDrawer.cpp", """	if (!edge::outer({gDP.scissor.ulx, gDP.scissor.uly, gDP.scissor.lrx, gDP.scissor.lry},
		{v.vtrans[0] - x, v.vtrans[1] - y, v.vtrans[0] + x, v.vtrans[1] + y}))
		return nullptr;
	const bool first = !f->m_edgeDrawn;""",
"""	const edge::Rect scissor{gDP.scissor.ulx, gDP.scissor.uly, gDP.scissor.lrx, gDP.scissor.lry};
	const edge::Rect view{v.vtrans[0] - x, v.vtrans[1] - y, v.vtrans[0] + x, v.vtrans[1] + y};
	if (!edge::outer(scissor, view) || dwnd().isAdjustScreen())
		return nullptr;
	return f;
}

static FrameBuffer* profiledCandidate() {
	if (!edge::profileMatches({gDP.scissor.ulx, gDP.scissor.uly, gDP.scissor.lrx, gDP.scissor.lry}) ||
		config.frameBufferEmulation.copyDepthToRDRAM == Config::cdSoftwareRender ||
		gSP.viewport.vscale[0] <= 0 || gSP.viewport.vscale[1] <= 0)
		return nullptr;
	return edgeCandidate();
}

static FrameBuffer* beginEdgeDraw(bool profile) {
	auto* f = profile ? profiledCandidate() : edgeCandidate();
	if (!f) return nullptr;
	const bool first = !f->m_edgeDrawn;
	if (profile && (!f->m_profileDrawn || f->m_edgeSwap != dwnd().getBuffersSwapCount()))
		f->m_profileDrawn = true;
	if (!profile && f->m_edgeSwap != dwnd().getBuffersSwapCount())
		f->m_profileDrawn = false;""")
edit("GraphicsDrawer.cpp", "auto* edgeBuffer = beginEdgeDraw();",
"""auto* edgeBuffer = beginEdgeDraw(false);""", 2)
# HLE indexed perspective triangles only. DMA and screen-space draws are
# unchanged, and clipping bounds live only within this draw.
edit("GraphicsDrawer.cpp", """		auto* edgeBuffer = beginEdgeDraw(false);
		f32 maxY;
		if (config.generalEmulation.enableClipping != 0) {
			maxY = renderAndDrawTriangles(triangles.vertices.data(),""",
"""		const bool profile = profiledCandidate() != nullptr;
		auto* edgeBuffer = beginEdgeDraw(profile);
		const auto& view = gSP.viewport;
		const edge::ScopedClip profileClip(profile ?
			edge::planes(view.vtrans[0], view.vtrans[1], view.vscale[0], -view.vscale[1]) :
			edge::ClipPlanes{});
		f32 maxY;
		if (config.generalEmulation.enableClipping != 0) {
			maxY = renderAndDrawTriangles(triangles.vertices.data(),""")
edit("GraphicsDrawer.cpp", """	if ((triangles.vertices[_v0].clip & triangles.vertices[_v1].clip & triangles.vertices[_v2].clip) != 0) {""",
"""	const auto &a = triangles.vertices[_v0], &b = triangles.vertices[_v1], &c = triangles.vertices[_v2];
	const auto common = a.clip & b.clip & c.clip;
	auto remaining = common;
	if ((common & (CLIP_POSX | CLIP_NEGX | CLIP_POSY | CLIP_NEGY)) != 0 &&
		((a.modify | b.modify | c.modify) & MODIFY_XY) == 0 && profiledCandidate())
		remaining &= ~(CLIP_POSX | CLIP_NEGX | CLIP_POSY | CLIP_NEGY);
	if (remaining != 0) {""")
# Remove only exactly identified opaque matte rectangles after main 3D has
# drawn to this buffer, keeping unrelated black rectangles and HUD intact.
edit("GraphicsDrawer.cpp", """void GraphicsDrawer::drawRect(int _ulx, int _uly, int _lrx, int _lry)
{
	m_texrectDrawer.draw();""",
"""void GraphicsDrawer::drawRect(int _ulx, int _uly, int _lrx, int _lry)
{
	m_texrectDrawer.draw();
	const auto* f = frameBufferList().getCurrent();
	if (f && f->m_profileDrawn && f->m_edgeSwap == dwnd().getBuffersSwapCount() &&
		gDP.otherMode.cycleType == G_CYC_FILL && gDP.rectColor.a > 0.99f &&
		gDP.rectColor.r == 0 && gDP.rectColor.g == 0 && gDP.rectColor.b == 0 &&
		edge::profileMatte({float(_ulx), float(_uly), float(_lrx), float(_lry)}))
		return;""")
edit("FrameBuffer.cpp", """	const bool exactEdge = pBuffer->m_edgeDrawn &&""",
"""	const bool profiled = pBuffer->m_profileDrawn && pBuffer->m_width == 320 &&
		edge::profileOrigin(addrOffset);
	const bool exactEdge = pBuffer->m_edgeDrawn &&""")
edit("FrameBuffer.cpp", """		XoffsetLeft == 0 && XoffsetRight == 0 && srcY0 <= 1 &&""",
"""		(profiled || (XoffsetLeft == 0 && XoffsetRight == 0 && srcY0 <= 1)) &&""")
edit("FrameBuffer.cpp", '''std::fprintf(stderr, "AZN64 edge: exact %dx%d -> 640x480\\n", srcCoord[2], srcCoord[3]);'''.replace("\\\\n","\\n"),
'''std::fprintf(stderr, "AZN64 edge: exact %dx%d -> 640x480 (%s)\\n",
				srcCoord[2], srcCoord[3], profiled ? "ROM profile" : "generic");'''.replace("\\\\n","\\n"))

path = "DepthBufferRender/ClipPolygon.cpp"
edit(path, '#include "ClipPolygon.h"', '#include "ClipPolygon.h"\n#include "AzeezEdge.h"')
edit(path, """	const float xScale = dwnd().getAdjustScale();""",
"""	const float xScale = dwnd().getAdjustScale();
	const bool profiledXY = edge::activeClip.valid && _clipPlane >= 1 && _clipPlane <= 4;
	const auto distance = [_clipPlane](const SPVertex& v) {
		return edge::distance(edge::activeClip, _clipPlane, v.x, v.y, v.w);
	};""")
edit(path, """			switch (_clipPlane) {
			case 1:
				visible""",
"""			if (profiledXY) {
				visible = distance(*pVertex) >= 0;
			} else switch (_clipPlane) {
			case 1:
				visible""")
needle = """			switch (_clipPlane) {
			case 1:
			{
				const float scaledX1"""
for first, second in [("Vertex1", "Vertex2"), ("Vertex3", "Vertex3")]:
    if first == "Vertex1":
        targets = ("Vertex3", "Vertex3")
    else:
        targets = ("Vertex1", "Vertex2")
    s = (src / path).read_text()
    i = s.index(needle)
    block = f"""			if (profiledXY) {{
				t1 = edge::crossing(distance(*{first}), distance(*{targets[0]}));
				t2 = edge::crossing(distance(*{second}), distance(*{targets[1]}));
			}} else""" + needle.lstrip("\t")
    block = block.replace("} elseswitch", "} else switch")
    (src / path).write_text(s[:i] + block + s[i+len(needle):])
