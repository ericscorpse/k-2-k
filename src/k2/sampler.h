// Part of K_2_K, by Corpsesoniq, 2026. AGPL-3.0.
#pragma once
// The sampling option's board as OS v3.87C uses it (engine $7F24, $8456-$8958, $F884, $5DB40): two registers at $7C0000.
// Read $7C0000: the converter's word. Read $7C0002: bit 7 set = no new word yet, bit 0 = its side (1 left, analog input).
// $7C0003: bit 7 = clipped since the last reset (bit 12 of the control word going low), bit 0 = no digital input.
// The digital input is not connected here and stays silent.
// Control word: bit 10 analog, bits 14-13 rate (00 48, 10 44.1, 01 32, 11 29.4 kHz), bits 9-8 gain (00 0, 10 7, 01 14, 11 21 dB),
// bit 15 the jacks (clear: the machine's own output), bit 5 the monitor.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace k2 {

class Sampler {
public:
    static constexpr int kTaps = 32, kPhases = 256, kRing = 1 << 14;
    bool fitted = false;
    void reset() { control_ = 0; clipped_ = false; live_ = false; }
    void external(float l, float r) { push(0, l, r); }  // the jacks, at 44.1 kHz
    void internal(float l, float r) { push(1, l, r); }  // the machine's own mix, at 48 kHz
    uint16_t control() const { return control_; }
    bool monitor() const { return fitted && (control_ & 0x20) && (control_ & 0x400) && !own(); }
    bool own() const { return !(control_ & 0x8000); }
    double gain() const { static const double g[4] = {1, 5.0119, 2.2387, 11.2202}; return g[control_ >> 8 & 3]; }
    void write(uint16_t v) {
        if ((control_ ^ v) & 0xE000) live_ = false;     // another rate or source: start afresh
        if (!(v & 0x1000)) clipped_ = false;
        control_ = v;
    }
    uint16_t status(uint64_t clock) {
        const uint64_t now = due(clock);
        const bool ready = now > taken_;
        return uint16_t((ready ? 0 : 0x8000) | (((ready ? now : taken_) & 1) ? 0x100 : 0) | (clipped_ ? 0x80 : 0) | 1);
    }
    uint16_t data(uint64_t clock) {
        const uint64_t now = due(clock);
        if (now > taken_) {
            taken_ = now;
            const uint64_t frame = (now - 1) / 2;       // odd words are the left side
            double v = !(control_ & 0x400) ? 0 : at(own() ? 1 : 0, base_ + double(frame) * step_, now & 1 ? 0 : 1) * gain() * 32768;
            if (std::fabs(v) >= 32767) clipped_ = true;
            word_ = int16_t(std::lround(std::clamp(v, -32767., 32767.)));
        }
        return uint16_t(word_);
    }

private:
    int rate() const { static const int r[4] = {48000, 32000, 44100, 29400}; return r[control_ >> 13 & 3]; }
    void push(int s, float l, float r) { ring_[s][written_[s] % kRing][0] = l; ring_[s][written_[s]++ % kRing][1] = r; }
    uint64_t due(uint64_t clock) {
        const int s = own() ? 1 : 0;
        if (live_) {
            const uint64_t n = (clock - zero_) * uint64_t(2 * rate()) / 16000000;
            const double lag = double(written_[s]) - (base_ + double(n / 2) * step_);
            if (lag > kTaps && lag < kRing / 2) return n;
        }
        live_ = true;                                   // first look, or the input ran away while nobody listened
        zero_ = clock;
        taken_ = 0;
        step_ = (s ? 48000. : 44100.) / rate();
        base_ = std::floor(double(written_[s])) - (s ? 64 : 512);
        const double cut = std::min(1., 0.96 / step_);
        if (cut != cut_) {
            cut_ = cut;
            table_.resize(size_t(kPhases + 1) * kTaps);
            for (int p = 0; p <= kPhases; ++p) {
                double sum = 0, h[kTaps];
                for (int k = 0; k < kTaps; ++k) {
                    const double x = k - (kTaps / 2 - 1) - double(p) / kPhases, w = std::fabs(x) >= kTaps / 2 ? 0 : 0.5 + 0.5 * std::cos(M_PI * x / (kTaps / 2));
                    h[k] = (std::fabs(x) < 1e-9 ? cut : std::sin(M_PI * cut * x) / (M_PI * x)) * w;
                    sum += h[k];
                }
                for (int k = 0; k < kTaps; ++k) table_[size_t(p) * kTaps + k] = float(h[k] / sum);
            }
        }
        return 0;
    }
    double at(int s, double pos, int side) const {
        const double whole = std::floor(pos), f = (pos - whole) * kPhases;
        const int p = int(f);
        const float a = float(f - p), *t = &table_[size_t(p) * kTaps];
        const int64_t first = int64_t(whole) - (kTaps / 2 - 1);
        if (first < 0) return 0;
        double v = 0;
        for (int k = 0; k < kTaps; ++k) v += (t[k] + (t[k + kTaps] - t[k]) * a) * ring_[s][uint64_t(first + k) % kRing][side];
        return v;
    }
    float ring_[2][kRing][2] = {};
    uint64_t written_[2] = {}, zero_ = 0, taken_ = 0;
    double base_ = 0, step_ = 1, cut_ = 0;
    std::vector<float> table_;
    uint16_t control_ = 0;
    int16_t word_ = 0;
    bool clipped_ = false, live_ = false;
};

}  // namespace k2
