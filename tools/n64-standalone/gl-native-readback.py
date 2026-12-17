"""Skip an identity color blit on the RG DS without deferring guest reads."""
import sys
from pathlib import Path
src = Path(sys.argv[1]) / "src"
p = src / "BufferCopy/ColorBufferToRDRAM.cpp"
s = p.read_text()
def edit(old, new):
    global s
    assert s.count(old) == 1, old
    s = s.replace(old, new, 1)
edit('#include "WriteToRDRAM.h"', '#include "WriteToRDRAM.h"\n#include "AzeezEdge.h"')
edit("""	if (!m_pCurFrameBuffer->isAuxiliary()) {
		u32 x0 = 0;""","""	// Both attachments use the same color format. In native 240p, read
	// that rectangle directly instead of submitting an extra identity blit.
	// Keep the existing reader, PBO ring, conversion, and synchronous mode.
	static const bool rgds = edge::optIn("AZEEZ_N64_EDGE_PASS") &&
		!edge::optIn("AZEEZ_N64_KEEP_STAGING_READBACK");
	if (rgds && Context::BlitFramebuffer && !Context::EglImage &&
		config.video.multisampling == 0 && config.frameBufferEmulation.nativeResFactor == 1 &&
		!pBuffer->isAuxiliary() && pBuffer->m_isMainBuffer &&
		!pBuffer->m_cfb && !pBuffer->m_isDepthBuffer &&
		pBuffer->m_originX == 0 && pBuffer->m_originY == 0 &&
		pBuffer->m_size >= G_IM_SIZ_16b && pBuffer->m_scale == 1.0f &&
		pBuffer->m_pTexture->width == colorBufferTexture->width &&
		bufferHeight <= pBuffer->m_pTexture->height &&
		bufferHeight <= colorBufferTexture->height) {
		gfxContext.bindFramebuffer(bufferTarget::READ_FRAMEBUFFER, readBuffer);
		return true;
	}
	if (!m_pCurFrameBuffer->isAuxiliary()) {
		u32 x0 = 0;""")
p.write_text(s)
