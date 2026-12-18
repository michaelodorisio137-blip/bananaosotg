#include "cartridge_rtc.hpp"

#include <array>
#include <iostream>
#include <stdexcept>

static void require(bool pass, const char* reason) {
    if (!pass) throw std::runtime_error(reason);
}

void testCartridgeRtc() {
    // 2024-02-29 23:59:59 UTC, Thursday.
    int64_t now = 1709251199;
    CartridgeRtc rtc([&now] { return now; });
    const uint8_t identify[]{0x06}, readControl[]{0x07, 0}, readTime[]{0x07, 2};
    const uint8_t stop[]{0x08, 0, 0, 4, 1, 2, 3, 4, 5, 6};
    const uint8_t run[]{0x08, 0, 3, 0, 1, 2, 3, 4, 5, 6};
    const uint8_t setLeap[]{0x08, 2, 0x58, 0x59, 0xa3, 0x28, 1, 2, 0, 1};
    const uint8_t invalid[]={0x08, 2, 0x58, 0x59, 0xa3, 0x29, 1, 2, 0, 2}; // 2100.
    const uint8_t unsupported[]{0x07, 1};
    std::array<uint8_t, 9> reply{};
    require(!rtc.command(identify, 1, reply.data(), 3), "RTC responded when absent");
    rtc.present = true;
    require(rtc.command(identify, 1, reply.data(), 3) &&
            reply[0] == 0 && reply[1] == 0x10 && reply[2] == 0, "RTC identify byte order");
    const std::array<uint8_t, 9> leapDay{0x59, 0x59, 0xa3, 0x29, 4, 2, 0x24, 1, 0};
    require(rtc.command(readTime, 2, reply.data(), 9) &&
            reply == leapDay, "RTC base clock/BCD");
    require(rtc.command(setLeap, 10, reply.data(), 1), "Protected write did not acknowledge");
    require(rtc.command(readTime, 2, reply.data(), 9) &&
            reply == leapDay, "Write protection did not hold");
    ++now;
    require(rtc.command(readTime, 2, reply.data(), 9) &&
            reply == std::array<uint8_t, 9>{0, 0, 0x80, 1, 5, 3, 0x24, 1, 0}, "RTC leap month rollover");
    require(rtc.command(stop, 10, reply.data(), 1) && reply[0] == 0x80, "RTC stop status");
    require(rtc.command(readControl, 2, reply.data(), 9) &&
            reply == std::array<uint8_t, 9>{0, 4, 1, 2, 3, 4, 5, 6, 0x80}, "RTC calibration retention");
    now += 80;
    require(rtc.command(readTime, 2, reply.data(), 9) &&
            reply == std::array<uint8_t, 9>{0, 0, 0x80, 1, 5, 3, 0x24, 1, 0x80}, "RTC stopped clock advanced");
    require(!rtc.command(invalid, 10, reply.data(), 1), "RTC accepted 2100 leap day");
    require(!rtc.command(unsupported, 2, reply.data(), 9), "RTC falsely reported unsupported block");
    require(!rtc.command(readTime, 2, reply.data(), 8), "RTC accepted truncated RX");
    require(rtc.command(setLeap, 10, reply.data(), 1) && reply[0] == 0x80, "RTC set calendar");
    require(rtc.command(run, 10, reply.data(), 1) && reply[0] == 0, "RTC run status");
    now += 2;
    require(rtc.command(readTime, 2, reply.data(), 9) &&
            reply == std::array<uint8_t, 9>{0, 0, 0x80, 0x29, 2, 2, 0, 1, 0}, "RTC did not resume at set time");
    std::cout << "PASS: cartridge RTC identification, BCD, leap-day rollover, protected writes, stop/set/resume\n";
}

#ifdef FRESH64_RTC_TEST_MAIN
int main() { testCartridgeRtc(); }
#endif
