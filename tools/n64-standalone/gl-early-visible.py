"""Allow the shared color frustum at early HLE gates, including native-depth mode."""
from pathlib import Path
import sys
p = Path(sys.argv[1]) / 'src/GraphicsDrawer.cpp'
s = p.read_text()
old = '''edge::ClipPlanes azN64SceneClip() {
    if (config.frameBufferEmulation.copyDepthToRDRAM == Config::cdSoftwareRender)
        return {};
    return profiledCandidate() ? scenePlanes() : edge::ClipPlanes{};
}'''
new = '''edge::ClipPlanes azN64SceneClip() {
    // Visibility feeds the presentation geometry only. SoftwareRender clips
    // a separate copy against native bounds before writing emulated depth.
    return profiledCandidate() ? scenePlanes() : edge::ClipPlanes{};
}'''
assert s.count(old) == 1
p.write_text(s.replace(old, new))
