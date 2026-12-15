"""Learn eligible 3D display windows at runtime, for every valid ROM header."""
import sys
from pathlib import Path

src = Path(sys.argv[1]) / "src"

def edit(filename, old, new, count=1):
    p = src / filename
    s = p.read_text()
    if s.count(old) != count:
        raise SystemExit(f"{filename}: changed source ({old[:50]!r})")
    p.write_text(s.replace(old, new))

p = src / "AzeezEdge.h"
p.write_text(p.read_text() + Path(__file__).with_name("live-rom-edge.hpp").read_text()
             .replace('#include "profile-edge.hpp"', ""))
edit("FrameBuffer.h", '#include "gDP.h"', '#include "gDP.h"\n#include "AzeezEdge.h"')
edit("FrameBuffer.h", "bool m_profileDrawn = false;", "bool m_profileDrawn = false;\n\tedge::Rect m_profileBounds{};")
edit("GraphicsDrawer.cpp", """static FrameBuffer* profiledCandidate() {
	if (!edge::profileMatches({gDP.scissor.ulx, gDP.scissor.uly, gDP.scissor.lrx, gDP.scissor.lry}) ||
		config.frameBufferEmulation.copyDepthToRDRAM == Config::cdSoftwareRender ||
		gSP.viewport.vscale[0] <= 0 || gSP.viewport.vscale[1] <= 0)
		return nullptr;
	return edgeCandidate();
}""", """static edge::Rect currentBounds() {
	return {gDP.scissor.ulx, gDP.scissor.uly, gDP.scissor.lrx, gDP.scissor.lry};
}

static FrameBuffer* profiledCandidate() {
	if (config.frameBufferEmulation.copyDepthToRDRAM == Config::cdSoftwareRender ||
		gSP.viewport.vscale[0] <= 0 || gSP.viewport.vscale[1] <= 0)
		return nullptr;
	auto* f = edgeCandidate();
	if (!f) return nullptr;
	const auto bounds = currentBounds();
	if (edge::profileMatches(bounds))
		return f;
	if (!edge::liveEnabled())
		return nullptr;
	static edge::LiveBounds detected;
	return detected.observe(bounds, dwnd().getBuffersSwapCount()) ? f : nullptr;
}""")
edit("GraphicsDrawer.cpp", """	if (profile && (!f->m_profileDrawn || f->m_edgeSwap != dwnd().getBuffersSwapCount()))
		f->m_profileDrawn = true;""", """	if (profile) {
		f->m_profileDrawn = true;
		f->m_profileBounds = currentBounds();
	}""")
# Only an exact shipped profile may suppress a matte draw. Runtime detection
# must not infer that a black HUD, fade or overlay is expendable.
edit("GraphicsDrawer.cpp", """	if (f && f->m_profileDrawn && f->m_edgeSwap == dwnd().getBuffersSwapCount() &&
		gDP.otherMode.cycleType""", """	if (f && f->m_profileDrawn && edge::profileMatches(f->m_profileBounds) &&
		f->m_edgeSwap == dwnd().getBuffersSwapCount() && gDP.otherMode.cycleType""")
edit("FrameBuffer.cpp", "edge::profileOrigin(addrOffset);", "edge::originWithin(pBuffer->m_profileBounds, addrOffset);")
edit("FrameBuffer.cpp", """	if (exactEdge) {
		srcCoord""", """	if (exactEdge) {
		if (profiled) edge::recordScanout(pBuffer->m_profileBounds);
		srcCoord""")
