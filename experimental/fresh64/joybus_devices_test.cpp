#include "joybus_devices.hpp"
#include <cassert>
#include <iostream>

int main() {
    JoybusMouse mouse;
    JoybusVru vru;
    std::array<uint8_t, 37> out{};
    const uint8_t identify[]={0}, poll[]={1}, reset[]={0xff};
    assert(mouse.command(identify, 1, out.data(), 3) && out[0] == 2 && out[1] == 0 && out[2] == 0);
    mouse.sample(true, false, 25, -23);
    mouse.sample(false, true, 10, -5);
    assert(!mouse.command(poll, 1, out.data(), 3)); // failed read does not drain motion
    assert(mouse.command(poll, 1, out.data(), 4) && out[0] == 0x40 && out[1] == 0 && out[2] == 35 && out[3] == 228);
    assert(mouse.command(poll, 1, out.data(), 4) && out[0] == 0x40 && out[2] == 0 && out[3] == 0);
    mouse.sample(true, true, 500, -500);
    assert(mouse.command(poll, 1, out.data(), 4) && out[0] == 0xc0 && out[2] == 127 && out[3] == 128);

    assert(vru.command(identify, 1, out.data(), 3) && out[0] == 0 && out[1] == 1 && out[2] == 0);
    assert(!vru.command(poll, 1, out.data(), 4));
    constexpr uint8_t setup[]={0x0c,0,0,0,0,1,0};
    assert(!vru.command(setup, sizeof setup, out.data(), 1));
    constexpr uint8_t badCrc[]={0x0d,0x1e,0x0d};
    assert(vru.command(badCrc, sizeof badCrc, out.data(), 1) && out[0] == 1);
    const uint8_t init[][3]={{0x0d,0x1e,0x0c},{0x0d,0x6e,0x07},{0x0d,0x08,0x0e},{0x0d,0x56,0x18},{0x0d,0x03,0x0f}};
    for (auto& packet : init) assert(vru.command(packet, sizeof packet, out.data(), 1) && out[0] == 0);
    assert(vru.command(setup, sizeof setup, out.data(), 1) && out[0] == 0x97);
    const uint8_t status[]={0x0b,0,0};
    assert(vru.command(status, sizeof status, out.data(), 3) && out[0] == 0 && out[1] == 0 && out[2] == 0);
    const uint8_t dictionary[]={0x0c,0,0,2,0,52,0};
    assert(vru.command(dictionary, sizeof dictionary, out.data(), 1));
    const uint8_t word[]={0x0a,0,0,0,0,0,0,0,0,0,0,0,0,3,0,0,0,0xe4,0x82,0xab,0x82,0,0};
    assert(vru.command(word, sizeof word, out.data(), 1) && out[0] == 0x08);
    const uint8_t fetch[]={9,0,0};
    assert(!vru.command(fetch, sizeof fetch, out.data(), 37)); // never fabricate a result
    const JoybusVru::Result captured={0x80,0,0x0f,0,0,0,1,0,0xf3,3,0x76,9,0x60,4,0,0,0x4b,3,3,0,2,4,7,0,0x79,4,4,0,0xc9,4,0xff,0x7f,0x29,7,0x40,0};
    assert(vru.supplyResult(captured));
    assert(vru.command(fetch, sizeof fetch, out.data(), 37) && out[36] == 0x98);
    assert(std::equal(captured.begin(), captured.end(), out.begin()));
    assert(vru.command(reset, 1, out.data(), 3) && out[2] == 0);
    assert(!vru.command(fetch, sizeof fetch, out.data(), 37));
    std::cout << "PASS: Mouse motion and buttons; captured VRU init, word block and result checksums\n";
}
