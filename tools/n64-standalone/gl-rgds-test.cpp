#include "gl-rgds.hpp"
#include <cassert>

int main()
{
    using namespace azn64;
    assert(waveRace(0x492F4B61, 0x04E5146A));
    assert(!waveRace(0x7DE11F53, 0x74872F9D));
    assert(waveRaceMainColor(0x38F800) && waveRaceMainColor(0x3B5000) && waveRaceMainColor(0x3DA800));
    assert(!waveRaceMainColor(0x2A0000));
    assert(waveRaceOverscan(8,20,311,219));
    assert(waveRaceOverscan(8,12,311,229));
    assert(!waveRaceOverscan(8,12,311,120));
    assert(!waveRaceOverscan(8,121,311,229));
    assert(!waveRaceOverscan(0,0,319,239));
    assert(waveRaceBackdrop(8,20,311,220,310,218));
    assert(!waveRaceBackdrop(8,20,311,219,310,218));
    for (int scale = 1; scale <= 2; ++scale) {
        assert(exactScanout(320*scale,240*scale,640,480));
        assert(!exactScanout(320*scale,220*scale,640,480));
        assert(!exactScanout(320*scale,240*scale,800,600));
    }
}
