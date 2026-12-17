"""Bounded readback and VI metrics for an actual RG DS performance comparison."""
from pathlib import Path
import sys
src = Path(sys.argv[1]) / "src"
def edit(name, old, new):
    p = src / name
    s = p.read_text()
    assert s.count(old) == 1, (name, old)
    p.write_text(s.replace(old, new, 1))

edit("BufferCopy/ColorBufferToRDRAM.cpp", '#include "AzeezEdge.h"',
     '#include "AzeezEdge.h"\n#include <chrono>\n#include <cstdio>')
edit("BufferCopy/ColorBufferToRDRAM.cpp",
     """	const u8* pPixels = m_pCurFrameBuffer->readPixels(x0, y0, width, height, m_pCurFrameBuffer->m_size, _sync);""",
     """	static const bool profile = edge::optIn("AZEEZ_N64_FRAME_STATS");
	using Clock = std::chrono::steady_clock;
	const auto start = profile ? Clock::now() : Clock::time_point{};
	const u8* pPixels = m_pCurFrameBuffer->readPixels(x0, y0, width, height, m_pCurFrameBuffer->m_size, _sync);
	if (profile) {
		static auto report = start;
		static unsigned counts[2]{};
		static double sum[2]{}, max[2]{};
		const auto end = Clock::now();
		const auto ms = std::chrono::duration<double,std::milli>(end - start).count();
		const int mode = _sync ? 1 : 0;
		++counts[mode];
		sum[mode] += ms;
		max[mode] = std::max(max[mode], ms);
		if (end - report >= std::chrono::seconds(5)) {
			for (int i = 0; i < 2; ++i) {
				if (counts[i])
					std::fprintf(stderr, "AZN64 readback %s: %u calls, %.3f ms mean, %.3f ms max\\n",
						i ? "sync" : "async/map", counts[i], sum[i] / counts[i], max[i]);
				counts[i] = 0;
				sum[i] = max[i] = 0.0;
			}
			report = end;
		}
	}""")
edit("Performance.cpp",
     'std::fprintf(stderr, "AZN64 OpenGL: %.1f VI/s; %.1f VI-origin changes/s\\n", m_vis, m_fps);',
     'std::fprintf(stderr, "AZN64 OpenGL: %.1f%% speed; %.1f VI/s; %.1f VI-origin changes/s\\n", getPercent(), m_vis, m_fps);')
