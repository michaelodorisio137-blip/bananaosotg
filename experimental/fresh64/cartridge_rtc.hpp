#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <functional>
#include <utility>

// N64 cartridge Joybus RTC (channel 4), not the separate 64DD clock.
// Wire format: https://libdragon.dev/ref/group__rtc.html
// https://github.com/DragonMinded/libdragon/blob/trunk/src/rtc.c
// Functional model: control and calendar blocks, instantaneous commands,
// UTC by default, and explicit per-cartridge enablement.
class CartridgeRtc {
public:
    using Clock = std::function<int64_t()>;
    bool present = false;

    explicit CartridgeRtc(Clock clock = [] {
        using namespace std::chrono;
        return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
    }) : clock_(std::move(clock)) {}

    bool command(const uint8_t* in, unsigned tx, uint8_t* out, unsigned rx) {
        if (!present || !in || !out || tx == 0) return false;
        switch (in[0]) {
        case 0x06:
            if (tx != 1 || rx != 3) return false;
            out[0] = 0x00;
            out[1] = 0x10; // RTC device ID 0x1000, low byte first.
            out[2] = status();
            return true;
        case 0x07:
            if (tx != 2 || rx != 9) return false;
            if (in[1] == 0)
                std::copy(control_.begin(), control_.end(), out);
            else if (in[1] == 2)
                encodeTime(current(wall()), out);
            else
                return false;
            out[8] = status();
            return true;
        case 0x08:
            if (tx != 10 || rx != 1) return false;
            if (in[1] == 0) {
                const auto sampled = wall();
                reanchor(sampled);
                std::copy_n(in + 2, control_.size(), control_.begin());
            } else if (in[1] == 2) {
                // Protected writes acknowledge without modifying the clock.
                if ((control_[0] & 2) == 0) {
                    const auto parsed = decodeTime(in + 2);
                    if (!parsed.valid) return false;
                    inputAnchor_ = wall();
                    rtcAnchor_ = parsed.seconds;
                    weekdayBias_ = parsed.weekdayBias;
                    anchored_ = true;
                }
            } else {
                return false;
            }
            out[0] = status();
            return true;
        default:
            return false;
        }
    }

private:
    static constexpr int64_t epoch1900 = -2208988800LL;
    static constexpr int64_t lastSecond9999 = 253402300799LL;
    static constexpr int64_t daySeconds = 86400;
    static constexpr unsigned monthLengths[12] =
        {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    Clock clock_;
    std::array<uint8_t, 8> control_{3, 0, 0, 0, 0, 0, 0, 0};
    int64_t inputAnchor_ = 0, rtcAnchor_ = 0;
    unsigned weekdayBias_ = 0;
    bool anchored_ = false;

    bool stopped() const { return (control_[1] & 4) != 0; }

    uint8_t status() const { return stopped() ? 0x80 : 0x00; }

    int64_t wall() const { return limit(clock_ ? clock_() : int64_t{0}); }

    static int64_t limit(int64_t seconds) {
        return std::clamp(seconds, epoch1900, lastSecond9999);
    }

    int64_t current(int64_t sampled) const {
        if (!anchored_) return sampled;
        return stopped() ? rtcAnchor_ : limit(rtcAnchor_ + sampled - inputAnchor_);
    }

    void reanchor(int64_t sampled) {
        rtcAnchor_ = current(sampled);
        inputAnchor_ = sampled;
        anchored_ = true;
    }

    static bool leap(unsigned year) {
        return (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    }

    static unsigned daysInMonth(unsigned year, unsigned month) {
        return monthLengths[month-1] + (month == 2 && leap(year));
    }

    static unsigned leapYearsThrough(unsigned y) {
        return y / 4 - y / 100 + y / 400;
    }

    static unsigned firstDayOfYear(unsigned y) {
        return (y - 1900) * 365 + leapYearsThrough(y - 1) - leapYearsThrough(1899);
    }

    static unsigned weekday(unsigned days) { return (days + 1) % 7; } // 1900-01-01 Monday.

    static uint8_t bcd(unsigned value) {
        return uint8_t(((value / 10) << 4) | (value % 10));
    }

    static unsigned readBcd(uint8_t value) {
        const unsigned high = value >> 4, low = value & 15;
        return high > 9 || low > 9 ? 100 : high * 10 + low;
    }

    void encodeTime(int64_t seconds, uint8_t* out) const {
        const int64_t offset = seconds - epoch1900;
        const unsigned days = unsigned(offset / daySeconds);
        const unsigned timeOfDay = unsigned(offset % daySeconds);
        unsigned year = 1900 + days / 365;
        while (firstDayOfYear(year) > days) --year;
        unsigned day = days - firstDayOfYear(year), month = 1;
        while (day >= daysInMonth(year, month)) {
            day -= daysInMonth(year, month);
            ++month;
        }
        out[0] = bcd(timeOfDay % 60);
        out[1] = bcd(timeOfDay / 60 % 60);
        out[2] = uint8_t(0x80 | bcd(timeOfDay / 3600));
        out[3] = bcd(day + 1);
        out[4] = bcd((weekday(days) + weekdayBias_) % 7);
        out[5] = bcd(month);
        out[6] = bcd((year - 1900) % 100);
        out[7] = bcd((year - 1900) / 100);
    }

    struct Decoded {
        bool valid = false;
        int64_t seconds = 0;
        unsigned weekdayBias = 0;
    };

    static Decoded decodeTime(const uint8_t* p) {
        const unsigned second = readBcd(p[0]), minute = readBcd(p[1]);
        const unsigned hour = readBcd(uint8_t(p[2] & 0x7f)), day = readBcd(p[3]);
        const unsigned week = readBcd(p[4]), month = readBcd(p[5]);
        const unsigned low = readBcd(p[6]), high = readBcd(p[7]);
        const unsigned year = 1900 + high * 100 + low;
        if ((p[2] & 0x80) == 0 || second > 59 || minute > 59 || hour > 23 ||
            !day || week > 6 || !month || month > 12 || low > 99 || high > 99 ||
            year > 9999 || day > daysInMonth(year, month))
            return {};
        unsigned days = firstDayOfYear(year) + day - 1;
        for (unsigned m = 1; m < month; ++m) days += daysInMonth(year, m);
        return {true, epoch1900 + days * daySeconds + hour * 3600 + minute * 60 + second,
                (week + 7 - weekday(days)) % 7};
    }
};
