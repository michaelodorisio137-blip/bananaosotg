#!/usr/bin/env python3
"""Reduce repeat CPU work; do not change RDP, synchronization or capture timing."""
import sys
from pathlib import Path
src = Path(sys.argv[1]) / "src"
def change(file, edits):
    p = src / file
    s = p.read_text()
    for old, new in edits:
        assert s.count(old) == 1, (file, old)
        s = s.replace(old, new)
    p.write_text(s)
change("SoftwareRender.cpp", [
    ("\tstd::vector<SPVertex> vResult;\n\tvResult.reserve(_numElements * 3);",
     """\t// Both drawers consume/copy the vertices before returning. Keep staging
\t// capacity on the producer thread rather than allocating it per draw.
\tstatic thread_local std::vector<SPVertex> vResult;
\tvResult.clear();
\tvResult.reserve(_numElements * 3);"""),
    ("\t// Reuse clipping storage across this batch instead of allocating per primitive.\n\tstd::vector<vertexclip> vclip;\n\tstd::vector<SPVertex> nativeDepthVertices;",
     """\tstatic thread_local std::vector<vertexclip> vclip;
\tstatic thread_local std::vector<SPVertex> nativeDepthVertices;
\tvclip.clear();
\tnativeDepthVertices.clear();"""),
])
change("GraphicsDrawer.cpp", [
    ("static FrameBuffer* profiledCandidate() {\n\tif (gSP.viewport.vscale[0] <= 0 || gSP.viewport.vscale[1] <= 0)\n\t\treturn nullptr;\n\tauto* f = edgeCandidate();\n\tif (!f) return nullptr;",
     "static FrameBuffer* profiledCandidate(FrameBuffer* f) {\n\tif (!f || gSP.viewport.vscale[0] <= 0 || gSP.viewport.vscale[1] <= 0)\n\t\treturn nullptr;"),
    ("return profiledCandidate() ? scenePlanes() : edge::ClipPlanes{};", "return profiledCandidate(edgeCandidate()) ? scenePlanes() : edge::ClipPlanes{};"),
    ("static FrameBuffer* beginEdgeDraw(bool profile) {\n\tauto* f = profile ? profiledCandidate() : edgeCandidate();", "static FrameBuffer* beginEdgeDraw(FrameBuffer* f, bool profile) {"),
    ("\t\tconst bool profile = profiledCandidate() != nullptr;\n\t\tauto* edgeBuffer = beginEdgeDraw(profile);",
     "\t\tauto* candidate = edgeCandidate();\n\t\tconst bool profile = profiledCandidate(candidate) != nullptr;\n\t\tauto* edgeBuffer = beginEdgeDraw(candidate, profile);"),
    ("beginEdgeDraw(false)", "beginEdgeDraw(edgeCandidate(), false)"),
])
# Bounds are calculated exactly as before. Collapse a tightly packed readback to
# one copy, while retaining the original strided branch for non-tight reads.
(src / "Graphics/RgdsCopyRows.h").write_text("""#pragma once
#include <cstddef>
#include <cstring>
namespace rgdsCopyRows {
inline void copy(unsigned char* dst, const unsigned char* src, std::size_t rows,
                 std::size_t rowBytes, std::size_t stride, std::size_t offsetRows) {
    if (!rows || !rowBytes) return;
    src += offsetRows * stride;
    if (rowBytes == stride) {
        std::memcpy(dst, src, rows * rowBytes);
        return;
    }
    for (std::size_t y = 0; y < rows; ++y)
        std::memcpy(dst + y * rowBytes, src + y * stride, rowBytes);
}
}
""")
change("Graphics/ColorBufferReader.cpp", [
    ("#include \"ColorBufferReader.h\"", "#include \"ColorBufferReader.h\"\n#include \"RgdsCopyRows.h\""),
    ("""\t\tfor (u32 index = 0; index < _height; ++index) {
\t\t\tmemcpy(pixelDataAlloc + index * widthBytes, _gpuData + ((index + _heightOffset) * strideBytes), widthBytes);
\t\t}""",
     "\t\trgdsCopyRows::copy(pixelDataAlloc, _gpuData, _height, widthBytes, strideBytes, _heightOffset);"),
])
