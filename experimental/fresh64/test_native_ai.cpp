#include "native_ai.hpp"
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>
using namespace michael64;

int main() {
    NativeAi ai, pal(AiRegion::Pal), mpal(AiRegion::Mpal), old(AiRegion::Ntsc, AiRevision::Early15Bit);
    auto configure = [](NativeAi& d) {d.write(16, 1519); d.write(20, 15);};
    configure(ai); configure(pal); configure(mpal);
    assert(std::abs(ai.sampleRateHz() - 48681812.0 / 1520) < .001);
    assert(std::abs(pal.sampleRateHz() - 49656530.0 / 1520) < .001);
    assert(std::abs(mpal.sampleRateHz() - 48628316.0 / 1520) < .001);
    assert(ai.bitClockHz() == 48681812.0 / 32 && ai.serialPcmValid());
    auto queue = [](NativeAi& d, unsigned addr, unsigned length) {
        d.write(0, addr); d.write(4, length);
    };
    queue(old, 0, 0xffff8);
    assert(old.read(4) == 0x7ff8);
    NativeAi limit;
    queue(limit, 0, 0xffff8);
    assert(limit.read(4) == 0x3fff8);

    queue(ai, 0x1fff, 15); // align to 1ff8 and 8 bytes; ends exactly at 2000
    queue(ai, 0x4007, 8);  // delayed carry makes this start at 6000
    queue(ai, 0x8888, 8);  // refused while both slots occupied
    assert(ai.read(12) == (NativeAi::statusBusy | NativeAi::statusFull));
    assert(ai.read(0x24) == 8 && !ai.irqPending());
    std::vector<unsigned> addresses;
    std::vector<AiPcmFrame> frames;
    auto read = [&](unsigned a) {addresses.push_back(a); return 0x80007fffu;};
    auto out = [&](AiPcmFrame f) {frames.push_back(f);};
    ai.advance(1520, read, out);
    assert(frames.empty());  // DMA disabled
    ai.write(8, 1);
    ai.advance(1519, read, out);
    assert(frames.empty() && !ai.irqPending());
    ai.advance(1, read, out);
    assert(frames.size() == 1 && frames[0].left == -32768 && frames[0].right == 32767 && ai.irqPending());
    ai.write(12, 0);
    ai.advance(1520, read, out);
    assert(!ai.irqPending() && ai.read(12) == NativeAi::statusBusy);
    ai.advance(1520, read, out);
    assert(ai.irqPending());
    ai.advance(1520, read, out);
    assert((addresses == std::vector<unsigned>{0x1ff8,0x1ffc,0x6000,0x6004}));
    assert(ai.read(12) == 0 && ai.read(4) == 0 && frames.size() == 4);
    ai.write(20, 0); assert(!ai.serialPcmValid() && ai.bitClockHz() == 0);
    queue(ai, 0x1000, 8);
    ai.advance(3040, read, out);
    assert(frames.size() == 4 && addresses.size() == 6 && ai.read(12) == 0);
    ai.write(20, 15); ai.write(16, 20);
    assert(!ai.serialPcmValid());
    std::cout << "PASS: AI clock regions, both length revisions, DMA FIFO/IRQ, PCM, delayed carry, serial clock guard\n";
}
