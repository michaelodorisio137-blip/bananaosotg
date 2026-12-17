#include "AzeezEdge.h"
#include <cassert>
int main() {
    // 304-pixel viewport centered in native 320 pixels.
    const auto p=edge::planes(160,120,152,-100);
    // Previously rejected as entirely to the right; now lies in actual output.
    assert(edge::sceneClipFlags(p,2,1.025f,0,1,false)==0);
    assert(edge::sceneClipFlags(p,2,1.2f,0,1,false)==2);
    assert(edge::sceneClipFlags(p,1,-1.025f,0,1,false)==0);
    assert(edge::sceneClipFlags(p,4,0,-1.1f,1,false)==0);
    assert(edge::sceneClipFlags(p,8,0,1.3f,1,false)==8);
    assert(edge::sceneClipFlags(p,2,1.025f,0,1,true)==2);
    assert(edge::sceneClipFlags(p,16,0,0,-1,false)&16);
    assert(edge::sceneClipFlags({},2,1.025f,0,1,false)==2);
    assert(!edge::displayListOutside(edge::sceneClipFlags(p,2,1.025f,0,1,false)&
                                     edge::sceneClipFlags(p,2,1.1f,0,1,false)));
}
