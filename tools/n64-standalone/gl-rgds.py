"""Apply the opt-in RG DS GLideN64 candidate to the pinned plugin."""
from pathlib import Path
import sys

source = Path(sys.argv[1]) / "src"

def replace(name, old, new):
    p = source / name
    s = p.read_text()
    if s.count(old) != 1:
        raise SystemExit(f"{name}: unexpected source for {old!r}")
    p.write_text(s.replace(old, new))

header = Path(__file__).with_name("gl-rgds.hpp").read_text()
(source / "AzeezRgds.h").write_text(header + r'''
#include "N64.h"
#include <cstdlib>

namespace azn64 {
inline bool optIn(const char *key)
{
    const auto p = std::getenv(key);
    return p && p[0] == '1' && p[1] == '\0';
}
inline std::uint32_t crcAt(int pos)
{
    std::uint32_t crc = 0;
    for (int i = 0; i < 4; ++i)
        crc = (crc << 8) | HEADER[(pos + i) ^ 3];
    return crc;
}
inline bool expandWaveRace()
{
    static const bool enabled = optIn("AZEEZ_N64_WAVERACE_VIEWPORT");
    return enabled && HEADER && waveRace(crcAt(16), crcAt(20));
}
}
''')

replace("FrameBuffer.h", "\tbool m_isMainBuffer = false;",
        "\tbool m_isMainBuffer = false;\n\tbool m_azeezExpanded = false;")
replace("FrameBuffer.cpp", '#include "FrameBuffer.h"', '#include "FrameBuffer.h"\n#include "AzeezRgds.h"')
replace("FrameBuffer.cpp", "\tm_width = _width;\n\tm_height = _cfb", "\tm_width = _width;\n\tm_azeezExpanded = false;\n\tm_height = _cfb")
replace("FrameBuffer.cpp", "\tObjectHandle readBuffer;\n\n\tif (pFilteredBuffer->m_pTexture", r'''
	// Only present a complete canvas after the expanded drawing path ran.
	// Preserve VI for fades, interlace, split buffers, non-integer sizes and other ROMs.
	const bool exactRGDS = pBuffer->m_azeezExpanded && pFilteredBuffer == pBuffer &&
		pNextBuffer == nullptr && !rdpRes.vi_ispal && !VI.interlaced &&
		XoffsetLeft == 0 && XoffsetRight == 0 && srcY0 <= 1 &&
		config.frameBufferEmulation.enableOverscan == 0 &&
		hOffset == 0 && vOffset == 0 &&
		azn64::exactScanout(pBufferTexture->width, pBufferTexture->height,
			m_overscan.getBufferWidth(), m_overscan.getBufferHeight());
	pBuffer->m_azeezExpanded = false;
	if (exactRGDS) {
		srcCoord[0] = srcCoord[1] = dstCoord[0] = dstCoord[1] = 0;
		srcCoord[2] = pBufferTexture->width;
		srcCoord[3] = pBufferTexture->height;
		dstCoord[2] = 640;
		dstCoord[3] = 480;
	}

	ObjectHandle readBuffer;

	if (pFilteredBuffer->m_pTexture''')
replace("FrameBuffer.cpp", "const bool downscale = blitParams.srcWidth >= blitParams.dstWidth || blitParams.srcHeight >= blitParams.dstHeight;\n\tblitParams.filter = downscale || config.generalEmulation.enableHybridFilter > 0 ?\n\t\ttextureParameters::FILTER_LINEAR :\n\t\ttextureParameters::FILTER_NEAREST; //upscale; hybridFilter disabled\n\tif (config.frameBufferEmulation.copyDepthToMainDepthBuffer != 0) {\n\t\tblitParams.tex[1] = pBuffer->m_pDepthTexture;",
        "const bool downscale = blitParams.srcWidth >= blitParams.dstWidth || blitParams.srcHeight >= blitParams.dstHeight;\n\tblitParams.filter = !exactRGDS && (downscale || config.generalEmulation.enableHybridFilter > 0) ?\n\t\ttextureParameters::FILTER_LINEAR : textureParameters::FILTER_NEAREST;\n\tif (config.frameBufferEmulation.copyDepthToMainDepthBuffer != 0) {\n\t\tblitParams.tex[1] = pBuffer->m_pDepthTexture;")

replace("GraphicsDrawer.cpp", '#include "FrameBuffer.h"', '#include "FrameBuffer.h"\n#include "AzeezRgds.h"')
replace("GraphicsDrawer.cpp", "void GraphicsDrawer::updateScissor", r'''
static bool azWaveRaceMain(const FrameBuffer* buffer)
{
	return !VI.PAL && !VI.interlaced && buffer != nullptr && buffer->m_width == 320 &&
		buffer->m_size == G_IM_SIZ_16b && !buffer->m_cfb && !buffer->m_isDepthBuffer &&
		buffer->m_originX == 0 && buffer->m_originY == 0 &&
		azn64::waveRaceMainColor(buffer->m_startAddress) && azn64::expandWaveRace();
}

void GraphicsDrawer::updateScissor''')
replace("GraphicsDrawer.cpp", "\tif (u32(SX1) == 512", r'''
	if (azWaveRaceMain(_pBuffer) &&
	    (azn64::waveRaceOverscan(SX0, SY0, SX1, SY1) ||
	     (gDP.otherMode.cycleType == G_CYC_FILL && SX0 == 8 && SY0 == 20 && SX1 == 310 && SY1 == 218))) {
		SX0 = SY0 = 0;
		SX1 = 320;
		SY1 = 240;
		_pBuffer->m_azeezExpanded = true;
	}

	if (u32(SX1) == 512''')
replace("GraphicsDrawer.cpp", "\tm_drawingState = DrawingState::Rect;\n",
        r'''	m_drawingState = DrawingState::Rect;
	// Expand the matching GPU backdrop draw, not the emulated RDRAM write amount.
	if (gDP.otherMode.cycleType == G_CYC_FILL && azWaveRaceMain(frameBufferList().getCurrent()) &&
	    gDP.scissor.ulx == 8 && gDP.scissor.uly == 20 &&
	    gDP.scissor.lrx == 310 && gDP.scissor.lry == 218 &&
	    azn64::waveRaceBackdrop(_ulx, _uly, _lrx, _lry, 310, 218)) {
		_ulx = _uly = 0;
		_lrx = 320;
		_lry = 240;
	}
''')

replace("Performance.cpp", '#include "Performance.h"', '#include "Performance.h"\n#include "AzeezRgds.h"\n#include <cstdio>')
replace("Performance.cpp", "\tif (m_enabled)\n",
        '\tm_enabled = m_enabled || azn64::optIn("AZEEZ_N64_FRAME_STATS");\n\tif (m_enabled)\n')
replace("Performance.cpp", "\tif (elapsed < 0.5)\n",
        '\tconst bool log = azn64::optIn("AZEEZ_N64_FRAME_STATS");\n\tif (elapsed < (log ? 5.0 : 0.5))\n')
replace("Performance.cpp", "\tm_fps = (f32)(m_frames / elapsed);",
        '\tm_fps = (f32)(m_frames / elapsed);\n\tif (log)\n\t\tstd::fprintf(stderr, "AZN64 OpenGL: %.1f VI/s; %.1f presented frames/s\\n", m_vis, m_fps);')
