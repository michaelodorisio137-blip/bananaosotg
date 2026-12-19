#pragma once
#include <array>
#include <cstdint>

namespace michael64 {

enum class AiRegion { Ntsc, Pal, Mpal };
enum class AiRevision { Early15Bit, Retail18Bit };

struct AiPcmFrame { std::int16_t left, right; };

// Functional AI device. Time uses video oscillator ticks, not CPU instruction
// counts. RDRAM reads and the native-rate audio sink belong to the caller.
// References: Nintendo SDK rcp.h, Nintendo Programming Manual ch. 8 and 19,
// libdragon AI_regs_t and audio.c (hardware carry workaround).
class NativeAi {
    struct Dma { std::uint32_t start = 0, length = 0; };
    AiRegion region_;
    AiRevision revision_;
    std::array<Dma, 2> queue_{};
    std::uint32_t address_ = 0, dac_ = 0, bit_ = 0;
    std::uint32_t current_ = 0, used_ = 0;
    unsigned count_ = 0;
    std::uint64_t phase_ = 0;
    bool enabled_ = false, started_ = false, irq_ = false, carry_ = false;

    static constexpr std::int16_t sample(std::uint32_t value) {
        const auto raw = static_cast<std::int32_t>(value & 0xffff);
        return static_cast<std::int16_t>(raw < 0x8000 ? raw : raw - 0x10000);
    }
    std::uint32_t period() const { return dac_ + 1; }

public:
    static constexpr std::uint32_t base = 0x04500000u;
    static constexpr std::uint32_t statusFull = 0x80000001u;
    static constexpr std::uint32_t statusBusy = 0x40000000u;
    static constexpr std::uint32_t miBit = 1u << 2;

    explicit NativeAi(AiRegion region = AiRegion::Ntsc, AiRevision rev = AiRevision::Retail18Bit)
        : region_(region), revision_(rev) {}

    static constexpr std::uint32_t clockHz(AiRegion region) {
        switch (region) {
        case AiRegion::Pal: return 49656530u;
        case AiRegion::Mpal: return 48628316u;
        default: return 48681812u;
        }
    }
    uint32_t samplePeriodTicks() const { return period(); }
    double sampleRateHz() const { return static_cast<double>(clockHz(region_)) / period(); }
    double bitClockHz() const {
        return bit_ == 0 ? 0 : static_cast<double>(clockHz(region_)) / (2 * (bit_ + 1));
    }
    bool serialPcmValid() const { return bit_ >= 3 && period() >= 66u * (bit_ + 1u); }
    bool irqPending() const { return irq_; }
    // A zero deadline means no DMA word can be fetched until a guest write.
    std::uint64_t ticksUntilWord()const{return enabled_&&count_?period()-phase_:0;}


    // The AI aperture is mirrored every 32 bytes. Only AI_LEN and AI_STATUS
    // are documented as readable; unimplemented/reserved reads return zero.
    std::uint32_t read(std::uint32_t offset) const {
        switch (offset & 31u) {
        case 4: return count_ ? ((queue_[0].length - used_ + 7u) & ~7u) : 0;
        case 12: return (count_ ? statusBusy : 0u) | (count_ == 2 ? statusFull : 0u);
        default: return 0;
        }
    }
    void write(std::uint32_t offset, std::uint32_t value) {
        switch (offset & 31u) {
        case 0: address_ = value & 0x00fffff8u; break;
        case 4: {
            const std::uint32_t len = value & (revision_ == AiRevision::Early15Bit ? 0x7ff8u : 0x3fff8u);
            if (len != 0 && count_ < queue_.size()) queue_[count_++] = {address_, len};
            break;
        }
        case 8: enabled_ = (value & 1u) != 0; break;
        case 12: irq_ = false; break;
        case 16: dac_ = value & 0x3fffu; phase_ %= period(); break;
        case 20: bit_ = value & 15u; break;
        default: break;
        }
    }
    // readWordBE(physicalAddress) returns left in high half, right in low
    // half. Out-of-installed-RDRAM policy is delegated to the machine.
    // emitFrame(AiPcmFrame) receives only a valid native-rate frame. Neither
    // analog underrun decay nor corrupt serial-clock modes are synthesized.
    template<class ReadWord, class EmitFrame>
    void advance(std::uint64_t ticks, ReadWord&& readWordBE, EmitFrame&& emitFrame) {
        if (!enabled_) return;
        while (count_) {
            const std::uint64_t until = period() - phase_;
            if (ticks < until) { phase_ += ticks; return; }
            ticks -= until;
            phase_ = 0;
            if (!started_) {
                current_ = (queue_[0].start + (carry_ ? 0x2000u : 0u)) & 0x00ffffffu;
                started_ = true;
                // First fetch is the functional buffer-activation IRQ edge.
                irq_ = true;
            }
            const auto pcm = static_cast<std::uint32_t>(readWordBE(current_));
            if (serialPcmValid()) emitFrame(AiPcmFrame{sample(pcm >> 16), sample(pcm)});
            current_ = (current_ + 4u) & 0x00ffffffu;
            used_ += 4;
            if (used_ == queue_[0].length) {
                carry_ = (current_ & 0x1fffu) == 0;
                if (count_ == 2) queue_[0] = queue_[1];
                --count_;
                used_ = 0;
                started_ = false;
            }
        }
        phase_ = (phase_ + ticks % period()) % period();
    }
};
} // namespace michael64
