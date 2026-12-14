#include "edge-policy.hpp"
#include <cassert>
#include <cstdio>

int main() {
    using namespace edge;
    constexpr Rect full{0,0,320,240}, waverace{8,20,311,219};
    constexpr Rect compact{16,12,304,228}, split{8,20,311,115};
    assert(outer(waverace, full));
    assert(outer(compact, full));
    assert(!outer(full, full) && !outer(split, full) && !outer(waverace, split));
    assert(!outer({8,20,311,218},{0,0,250,220}));
    assert(!outer({-8,20,311,219},full));
    assert(exact(320,240,640,480) && exact(640,480,640,480));
    assert(!exact(320,200,640,480) && !exact(320,240,800,600));
    // This exact pair of rectangles drives the GLES raster fixture.
    std::printf("8 20 311 219\n0 0 320 240\n");
}
