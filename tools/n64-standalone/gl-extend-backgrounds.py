"""Allow submitted S2DEX image backgrounds; exclude framebuffer/depth copies."""
from pathlib import Path
import sys
p=Path(sys.argv[1])/'src/uCodes/S2DEX.cpp'
s=p.read_text()
def edit(old,new,count=1):
    global s
    assert s.count(old)==count,(old,s.count(old))
    s=s.replace(old,new)
edit('void gSPDrawObjRect(const ObjCoordinates & _coords)', 'void gSPDrawObjRect(const ObjCoordinates & _coords, bool _extend = false)')
edit('drawer.drawScreenSpaceTriangle(4, graphics::drawmode::TRIANGLE_STRIP, true);','drawer.drawScreenSpaceTriangle(4, graphics::drawmode::TRIANGLE_STRIP, _extend);',2)
pos=s.index('static\nvoid gSPSetSpriteTile')
s=s[:pos]+s[pos:].replace('graphics::drawmode::TRIANGLE_STRIP, _extend);','graphics::drawmode::TRIANGLE_STRIP, true);',1)
for kind in ('gSPObjRectangle','gSPObjRectangleR'):
    blank = '\n' if kind.endswith('R') else ''
    edit('gSPDrawObjRect(objCoords);\n'+blank+'\tDebugMsg(DEBUG_NORMAL, "'+kind+'\\n");',
         'gSPDrawObjRect(objCoords, objSprite->imageFmt != G_IM_FMT_YUV);\n'+blank+'\tDebugMsg(DEBUG_NORMAL, "'+kind+'\\n");')
for kind in ('BgRect1CycOnePiece','BgRectCopyOnePiece'):
    old='\tgSPDrawObjRect(objCoords);\n\tdrawer.setBgDepthCopyMode(GraphicsDrawer::BgDepthCopyMode::eNone);\n\tDebugMsg(DEBUG_NORMAL, "'+kind+'\\n");'
    new='''    // Image-backed background only. Do not expand a screenshot, render-to-texture
    // operation, or title-specific depth-copy workaround.
    const bool allowEdge = !_fbImage && gSP.bgImage.format != G_IM_FMT_YUV &&
        (config.generalEmulation.hacks & (hack_ZeldaMM | hack_RE2)) == 0;
    gSPDrawObjRect(objCoords, allowEdge);
\tdrawer.setBgDepthCopyMode(GraphicsDrawer::BgDepthCopyMode::eNone);
\tDebugMsg(DEBUG_NORMAL, "'''+kind+'\\n");'
    edit(old,new)
p.write_text(s)
