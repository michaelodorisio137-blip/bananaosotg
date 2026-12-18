"""Restore submitted S2DEX sprite fragments at the RG DS presentation edge."""
from pathlib import Path
import sys
src=Path(sys.argv[1])/'src'
def edit(path,old,new,count=1):
    f=src/path
    s=f.read_text()
    assert s.count(old)==count,(path,s.count(old),count)
    f.write_text(s.replace(old,new))
edit('GraphicsDrawer.h','void drawScreenSpaceTriangle(u32 _numVtx, graphics::DrawModeParam _mode = graphics::drawmode::TRIANGLE_STRIP);',
     'void drawScreenSpaceTriangle(u32 _numVtx, graphics::DrawModeParam _mode = graphics::drawmode::TRIANGLE_STRIP, bool _s2dexObject = false);')
edit('uCodes/S2DEX.cpp','drawer.drawScreenSpaceTriangle(4);',
     'drawer.drawScreenSpaceTriangle(4, graphics::drawmode::TRIANGLE_STRIP, true);',2)
edit('GraphicsDrawer.cpp','void GraphicsDrawer::drawScreenSpaceTriangle(u32 _numVtx, graphics::DrawModeParam _mode)', '''// Only real object commands request this pass. Internal texture and depth passes
// retain the RDP scissor. No position, texture coordinate or TMEM state changes.
static FrameBuffer* spriteEdgeBuffer()
{
    if (!edge::enabled() || RSP.LLE || VI.PAL || VI.interlaced || VI.width != 320 ||
        gDP.scissor.mode != 0 || dwnd().isAdjustScreen() ||
        gDP.otherMode.depthUpdate != 0)
        return nullptr;
    auto* f = frameBufferList().getCurrent();
    if (!f || !f->m_isMainBuffer || f->m_cfb || f->m_isDepthBuffer || !f->m_pTexture ||
        f->m_originX || f->m_originY || f->m_width != 320 ||
        (f->m_scale != 1.0f && f->m_scale != 2.0f) ||
        f->m_pTexture->width != 320*f->m_scale || f->m_pTexture->height != 240*f->m_scale)
        return nullptr;
    const auto r = currentBounds();
    if (!edge::outer(r, r))
        return nullptr;
    static edge::LiveBounds detected;
    if (!edge::profileMatches(r) && (!edge::liveEnabled() ||
        !detected.observe(r,dwnd().getBuffersSwapCount())))
        return nullptr;
    return f;
}

void GraphicsDrawer::drawScreenSpaceTriangle(u32 _numVtx, graphics::DrawModeParam _mode, bool _s2dexObject)''')
# Scope the presentation scissor to the actual GPU sprite draw, before native bookkeeping.
p=src/'GraphicsDrawer.cpp'
s=p.read_text()
a=s.index('void GraphicsDrawer::drawScreenSpaceTriangle(')
b=s.index('void GraphicsDrawer::drawDMATriangles(',a)
fn=s[a:b]
anchor='\tgfxContext.drawTriangles(triParams);'
assert fn.count(anchor)==1
fn=fn.replace(anchor,'''    auto* spriteTarget = _s2dexObject ? spriteEdgeBuffer() : nullptr;
    if (spriteTarget) {
        spriteTarget->m_edgeDrawn = spriteTarget->m_profileDrawn = true;
        spriteTarget->m_profileBounds = currentBounds();
        spriteTarget->m_edgeSwap = dwnd().getBuffersSwapCount();
        gfxContext.setScissor(0,0,static_cast<s32>(320*spriteTarget->m_scale),
                                  static_cast<s32>(240*spriteTarget->m_scale));
    }
\tgfxContext.drawTriangles(triParams);
    if (spriteTarget)
        updateScissor(spriteTarget);''')
p.write_text(s[:a]+fn+s[b:])
