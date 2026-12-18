#pragma once
#include <algorithm>
#include <array>
#include <cstdint>

// Device-level protocol only. CPU/SI timing and host pointer/audio live above
// these types. References: Console Protocols hardware captures (VRU / Mouse),
// and Zoinkity's VRU command notes (https://pastebin.com/TcsfwpSM).
struct JoybusVru {
    using Result = std::array<uint8_t, 36>;
    bool supplyResult(const Result& payload) {
        if (!initialized_) return false;
        result_ = payload;
        resultValid_ = true;
        return true;
    }

    bool command(const uint8_t* data, unsigned tx, uint8_t* out, unsigned rx) {
        if (!tx || !data || !out) return false;
        if (tx == 1 && rx == 3 && (data[0] == 0 || data[0] == 0xff)) {
            if (data[0] == 0xff) *this = JoybusVru{};
            out[0] = 0; out[1] = 1;
            out[2] = uint8_t(configured_ && !initialized_);
            return true;
        }
        if (tx < 3) return false;
        const unsigned addr = (unsigned(data[1]) << 8) | data[2];
        const bool goodAddress = (addr & 31u) == addressCrc(addr & 0xffe0u);
        if (data[0] == 0x0d && tx == 3 && rx == 1) {
            out[0] = uint8_t(!goodAddress);
            if (goodAddress) {
                static constexpr unsigned sequence[] = {0x1e00, 0x6e00, 0x0800, 0x5600, 0x0300};
                if (initSteps_ < 5 && (addr & 0xffe0u) == sequence[initSteps_])
                    ++initSteps_;
            }
            return true;
        }
        if (addr != 0) return false; // Only the captured zero-address mode/data exchange.
        switch (data[0]) {
        case 0x0b:
            if (tx != 3 || rx != 3) return false;
            if (configured_) initialized_ = true;
            out[0] = out[1] = out[2] = 0;
            return true;
        case 0x0c:
            if (tx != 7 || rx != 1) return false;
            // Init and dictionary capacity resets from the documented exchange.
            if (data[3] == 0 && data[4] == 0 && data[5] == 1 && data[6] == 0 && initSteps_ == 5) {
                configured_ = true;
            } else if (initialized_ && data[3] == 2 && data[4] == 0 && data[6] == 0) {
                expectedWords_ = data[5]; blockCount_ = 0; resultValid_ = false;
            } else {
                return false;
            }
            out[0] = dataCrc(data + 3, 4);
            return true;
        case 0x0a:
            if (tx != 23 || rx != 1 || !initialized_ ||
                !expectedWords_ || blockCount_ >= std::min(2u * expectedWords_ + 1, unsigned(dictionary_.size()))) return false;
            // Keep raw dictionary blocks. Phoneme and mask decoding remain a
            // recognizer task; do not invent an accepted word or hit.
            std::copy_n(data + 3, 20, dictionary_[blockCount_++].begin());
            out[0] = dataCrc(data + 3, 20);
            return true;
        case 0x09:
            if (tx != 3 || rx != 37 || !resultValid_) return false;
            std::copy(result_.begin(), result_.end(), out);
            out[36] = dataCrc(out, 36);
            return true;
        default:
            return false;
        }
    }

private:
    static unsigned addressCrc(unsigned addr) {
        unsigned crc = 0;
        for (unsigned bit = 16; bit-- != 0;) {
            const bool top = crc & 16;
            crc = ((crc << 1) | ((addr >> bit) & 1u)) & 31u;
            if (top) crc ^= 0x15;
        }
        return crc;
    }
    static uint8_t dataCrc(const uint8_t* data, unsigned count) {
        uint8_t crc = 0;
        for (unsigned i = 0; i <= count; ++i) {
            const unsigned byte = i < count ? data[i] : 0;
            for (unsigned bit = 8; bit-- != 0;) {
                const bool top = crc & 128;
                crc = uint8_t((unsigned(crc) << 1) | ((byte >> bit) & 1u));
                if (top) crc ^= 0x85;
            }
        }
        return crc;
    }
    unsigned initSteps_ = 0, expectedWords_ = 0, blockCount_ = 0;
    bool configured_ = false, initialized_ = false, resultValid_ = false;
    std::array<std::array<uint8_t, 20>, 511> dictionary_{};
    Result result_{};
};

struct JoybusMouse {
    void sample(bool left, bool right, int x, int y) {
        buttons_ = uint8_t((left ? 0x80u : 0) | (right ? 0x40u : 0));
        // Saturate host accumulation at the signed wire-format limits.
        dx_ = accumulate(dx_, x);
        dy_ = accumulate(dy_, y);
    }
    bool command(const uint8_t* data, unsigned tx, uint8_t* out, unsigned rx) {
        if (tx != 1 || !data || !out) return false;
        if ((data[0] == 0 || data[0] == 0xff) && rx == 3) {
            if (data[0] == 0xff) dx_ = dy_ = 0;
            out[0] = 2; out[1] = out[2] = 0;
            return true;
        }
        if (data[0] != 1 || rx != 4) return false;
        out[0] = buttons_;
        out[1] = 0;
        out[2] = uint8_t(dx_); out[3] = uint8_t(dy_);
        dx_ = dy_ = 0;
        return true;
    }

private:
    static int accumulate(int current, int delta) {
        return std::clamp(current + std::clamp(delta, -255, 255), -128, 127);
    }
    int dx_ = 0, dy_ = 0;
    uint8_t buttons_ = 0;
};
