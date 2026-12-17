"""Give HLE display-list and triangle culling the same real 240p frustum."""
from pathlib import Path
import sys
src = Path(sys.argv[1]) / "src"
def edit(file, a, b):
    p=src/file
    s=p.read_text()
    assert s.count(a)==1, (file,a,s.count(a))
    p.write_text(s.replace(a,b,1))

with (src/"AzeezEdge.h").open("a") as f:
    f.write(r"""
namespace edge {
constexpr unsigned xyBits=0x0f;
constexpr bool displayListOutside(unsigned commonExpandedBits) {
    return (commonExpandedBits & 0x1f) != 0;
}
inline unsigned sceneClipFlags(ClipPlanes p,unsigned native,float x,float y,float w,bool screenXY) {
    if(!p.valid || screenXY) return native;
    unsigned flags=native&~xyBits;
    // Keep the original near-camera and depth decisions.
    if(distance(p,1,x,y,w)<0)flags|=0x01;
    if(distance(p,2,x,y,w)<0)flags|=0x02;
    if(distance(p,3,x,y,w)<0)flags|=0x04;
    if(distance(p,4,x,y,w)<0)flags|=0x08;
    return flags;
}
}
edge::ClipPlanes azN64SceneClip();
""")
# These constants are part of the pinned GLideN64 CPU encoder.
edit("GraphicsDrawer.cpp","static FrameBuffer* beginEdgeDraw(bool profile) {",r"""
static_assert(CLIP_NEGX==1 && CLIP_POSX==2 && CLIP_NEGY==4 && CLIP_POSY==8 && CLIP_W==16,
              "azeez clip mask agrees with the game renderer");
static edge::ClipPlanes scenePlanes() {
    const auto& v=gSP.viewport;
    return edge::planes(v.vtrans[0],v.vtrans[1],v.vscale[0],-v.vscale[1]);
}
edge::ClipPlanes azN64SceneClip() {
    return profiledCandidate() ? scenePlanes() : edge::ClipPlanes{};
}
static FrameBuffer* beginEdgeDraw(bool profile) {""")
edit("GraphicsDrawer.cpp","""		const auto& view = gSP.viewport;
		const edge::ScopedClip profileClip(profile ?
			edge::planes(view.vtrans[0], view.vtrans[1], view.vscale[0], -view.vscale[1]) :
			edge::ClipPlanes{});""","""		const edge::ScopedClip profileClip(profile ? scenePlanes() : edge::ClipPlanes{});""")
edit("GraphicsDrawer.cpp","""	if ((common & (CLIP_POSX | CLIP_NEGX | CLIP_POSY | CLIP_NEGY)) != 0 &&
		((a.modify | b.modify | c.modify) & MODIFY_XY) == 0 && profiledCandidate())
		remaining &= ~(CLIP_POSX | CLIP_NEGX | CLIP_POSY | CLIP_NEGY);""",r"""	if ((common & edge::xyBits) != 0 && ((a.modify | b.modify | c.modify) & MODIFY_XY) == 0) {
		const auto p=azN64SceneClip();
		if(p.valid)
			remaining=edge::sceneClipFlags(p,a.clip,a.x,a.y,a.w,false)&
			          edge::sceneClipFlags(p,b.clip,b.x,b.y,b.w,false)&
			          edge::sceneClipFlags(p,c.clip,c.x,c.y,c.w,false);
	}""")
edit("gSP.cpp","""	u32 clip = 0;
	GraphicsDrawer & drawer = dwnd().getDrawer();
	for (u32 i = v0; i <= vn; ++i) {
		clip |= (~drawer.getVertex(i).clip) & CLIP_ALL;
		if (clip == CLIP_ALL)
			return false;
	}
	return true;""",r"""	u32 common = CLIP_ALL;
	GraphicsDrawer & drawer = dwnd().getDrawer();
	for (u32 i = v0; i <= vn; ++i) {
		common &= drawer.getVertex(i).clip;
		if (common == 0) return false; // ordinary visible lists pay no profile lookup
	}
	if (!(common & edge::xyBits) || (common & CLIP_W)) return true;
	const auto p=azN64SceneClip();
	if (!p.valid) return true;
	u32 expanded=CLIP_ALL;
	for(u32 i=v0;i<=vn;++i) {
		const auto& v=drawer.getVertex(i);
		// Screen-space/HUD vertices have already been mapped by the game.
		if(v.modify&MODIFY_XY) return true;
		expanded &= edge::sceneClipFlags(p,v.clip,v.x,v.y,v.w,false);
	}
	return edge::displayListOutside(expanded);""")
