#include <bitset>
#include <functional>
#include <string>
#include <vector>
#include <cassert>
#include <fcntl.h>
#include <linux/input.h>
#include <unistd.h>
#define private public
#include "input.h"
#undef private

using namespace banana;

int main()
{
    int f[2];
    assert(pipe2(f, O_NONBLOCK | O_CLOEXEC) == 0);
    Input in;
    Input::Dev pad;
    pad.fd = f[0];
    for (auto& a : pad.sticks) a = {0, 1800, 0};
    in.devs.push_back(pad);
    std::vector<InputEvent> events;
    auto send = [&](int type, int code, int v) {
        input_event e{};
        e.type = type; e.code = code; e.value = v;
        assert(write(f[1], &e, sizeof e) == sizeof e);
        in.read(f[0], [&](const InputEvent& ev){ events.push_back(ev); });
    };
    auto check = [&](Key key, InputEvent::Type type) {
        assert(events.size() == 1 && events[0].key == key && events[0].type == type);
        events.clear();
    };
    send(EV_ABS, ABS_RY, -400); assert(events.empty());
    send(EV_ABS, ABS_RY, -1200); check(Key::UP, InputEvent::PRESS);
    send(EV_ABS, ABS_Y, -1800); assert(events.empty());
    send(EV_KEY, BTN_DPAD_UP, 1); assert(events.empty());
    send(EV_ABS, ABS_RY, 0); assert(events.empty());
    send(EV_ABS, ABS_Y, 0); assert(events.empty());
    send(EV_KEY, BTN_DPAD_UP, 0); check(Key::UP, InputEvent::RELEASE);
    send(EV_ABS, ABS_RX, 1800); check(Key::RIGHT, InputEvent::PRESS);
    send(EV_ABS, ABS_HAT0X, 1); assert(events.empty());
    send(EV_ABS, ABS_RX, 0); assert(events.empty());
    send(EV_ABS, ABS_HAT0X, 0); check(Key::RIGHT, InputEvent::RELEASE);
    send(EV_ABS, ABS_RX, -1300); check(Key::LEFT, InputEvent::PRESS);
    send(EV_ABS, ABS_RX, 0); check(Key::LEFT, InputEvent::RELEASE);
    send(EV_ABS, ABS_RY, 1600); check(Key::DOWN, InputEvent::PRESS);
    send(EV_ABS, ABS_RY, 0); check(Key::DOWN, InputEvent::RELEASE);
    in.devs[0].sticks[2].half = 0;
    send(EV_ABS, ABS_RX, 1800); assert(events.empty());
    close(f[1]);
}
