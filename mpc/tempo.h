// The K2000 has no tempo-synced LFOs, but its FUNs can sample, hold and gate on any controller. This plays that part: eight
// controllers the K2000 lists as sources, Ctl A to Ctl H (MIDI 16-19 and 80-83), in time with its own sequencer.
//   Ctl A quarter notes   Ctl B eighths    Ctl C sixteenths      Ctl D eighth triplets
//   Ctl E rises over a bar                 Ctl F dotted eighths  Ctl G random bursts on the sixteenths
//   Ctl H the last beat of every second bar
// There is one clock, the sequencer's: OS v3.87C counts 768 ticks to the quarter at $C60 whether a song plays or not. The controllers go
// straight into the OS's table of them, on all 16 channels: no MIDI is spent on it, and none of it is recorded into a track.
// With MIDI clock coming in, the sequencer's tempo is made to follow it. Runs on the audio thread, in samples.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

#include "k2/machine.h"

struct Tempo {
    double rate = 44100;
    bool external() const { return ext_left_ > 0; }
    double shown() const { return shown_; }
    bool playing() const { return playing_; }
    void restart() { again_ = true; }                                // the next block starts bar one
    // The first note after a beat of silence starts the bar, so a pattern begins under the finger. Not while a song plays: that has bars.
    void note(bool on) {
        if (on) { if (held_ == 0 && quiet_ > rate * 60 / std::max(20., shown_) && !external() && !playing_) restart(); held_++; }
        else if (held_ > 0 && --held_ == 0) quiet_ = 0;
    }
    void silence() { held_ = 0; }
    void align() { nudge_ = true; }                                  // a tap is a beat
    // The tempo of the current song, and so of everything. The K2000 drops a tempo set on its SONG page at the next Stop, so a saved song is
    // given it too.
    void set(k2::Machine& m, double bpm) {
        if (!m.read16(kTempo) || external()) return;
        const int b = std::clamp(int(std::lround(bpm)), 20, 255);
        if (const uint32_t s = song(m)) m.write16(s + 0x46, uint16_t(b));
        if (const uint32_t s = saved(m)) m.write16(s, uint16_t(b));
        write(m, b * 256, 1); mine_ = b; lost_ = 0;
    }
    bool has_song(k2::Machine& m) { return saved(m) != 0; }
    void clock() {                                                   // MIDI clock, 24 to the quarter
        if (since_tick_ > 0 && since_tick_ < rate / 4) {
            const double b = 60 * rate / (24 * since_tick_);
            ext_bpm_ = ext_bpm_ <= 0 || std::fabs(b - ext_bpm_) > 25 ? b : ext_bpm_ + (b - ext_bpm_) * .04;
        }
        since_tick_ = 0; ticks_++; ext_left_ = rate; follow_ = true;
    }
    void start() { ticks_ = -1; ext_left_ = rate; restart(); }       // the first clock after it is the downbeat
    void run(k2::Machine& m, int samples) {
        since_tick_ += samples;
        if (ext_left_ > 0 && (ext_left_ -= samples) <= 0 && ext_bpm_ > 0) { const double b = ext_bpm_; ext_left_ = ext_bpm_ = 0; set(m, b); }
        if (held_ == 0) quiet_ += samples;
        const uint32_t tick = uint32_t(m.read16(kTick)) << 16 | m.read16(kTick + 2);
        const bool was = playing_; playing_ = m.read16(kStopped) == 0;
        // Stop puts a saved song's own tempo back, so a tapped one is given again. Any other change (the Tempo field, another song) stands.
        stopped_ += samples; if (was && !playing_) stopped_ = 0;
        if (external()) mine_ = 0;
        else if (mine_ && m.read16(kTempo) != mine_ * 256) {
            if (!playing_ && stopped_ < rate / 2) set(m, mine_);
            else if ((lost_ += samples) > rate / 2) mine_ = 0;
        } else lost_ = 0;
        if (again_ || tick < last_ || (playing_ && !was)) { origin_ = tick; last16_ = -1; again_ = false; }
        last_ = tick;
        if (nudge_) { if (!playing_ && !external()) origin_ += (tick - origin_) - uint32_t(std::lround((tick - origin_) / 768.)) * 768; nudge_ = false; }
        const double b = double(int32_t(tick - origin_)) / 768;
        const uint16_t word = m.read16(kTempo);                      // 0: the song's Sync is Ext, and the OS follows MIDI clock itself
        if (follow_) { follow_ = false;
            if (word && ext_bpm_ > 0) {                              // steer the beat onto the clock's without jumping
                const double want = ticks_ / 24., off = std::clamp(want - b, -1., 1.);
                if (std::fabs(want - b) > .5) { origin_ = tick - uint32_t(std::lround(want * 768)); last16_ = -1; }
                write(m, int(std::lround(std::clamp(ext_bpm_, 20., 255.) * 256)), 1 + off * .25);
            } }
        shown_ = word ? word / 256. : ext_bpm_;
        const int64_t s16 = int64_t(std::floor(b * 4 + 1e-9));
        if (s16 != last16_) {                                        // bursts: one, two or three sixteenths, about one time in four
            last16_ = s16;
            seed_ ^= seed_ << 13; seed_ ^= seed_ >> 17; seed_ ^= seed_ << 5;
            if (burst_ > 0) burst_--;
            else if ((seed_ >> 8 & 255) < 72) burst_ = 1 + int(seed_ >> 20) % 3;
        }
        const auto gate = [b](double len) { const double x = b / len; return uint16_t(x - std::floor(x) < .5 ? 0x7FFF : 0); };
        const double bar = b / 4 - std::floor(b / 4), two = b / 8 - std::floor(b / 8);
        const uint16_t v[8] = {gate(1), gate(.5), gate(.25), gate(1 / 3.), uint16_t(bar * 0x7FFF), gate(.75), uint16_t(burst_ > 0 ? 0x7FFF : 0), uint16_t(two >= .875 ? 0x7FFF : 0)};
        static const uint32_t at[8] = {0, 2, 4, 6, 0x40, 0x42, 0x44, 0x46};
        for (uint32_t ch = 0; ch < 16; ch++) for (int i = 0; i < 8; i++) m.write16(kControls + ch * 0x136 + at[i], v[i]);
    }
private:
    // OS v3.87C's memory. Its globals start at $964.
    static constexpr uint32_t kStopped = 0xC4C, kTempo = 0xC5A, kTick = 0xC60, kStep = 0xC64, kSong = 0xF4E, kControls = 0x7B9C;
    static uint32_t song(k2::Machine& m) { const uint32_t s = uint32_t(m.read16(kSong)) << 16 | m.read16(kSong + 2); return s & 1 || s < 0x400000 || s > 0x4BFF00 ? 0 : s; }
    // Where the current song's saved object keeps its tempo; 0 if it is not saved in RAM. An object: minus its block's length (32 bits), type
    // and number, length, offset to the data from here, name, data. A song's data starts with its tempo.
    uint32_t saved(k2::Machine& m) {
        const uint32_t s = song(m); if (!s) return 0;
        const uint16_t id = uint16_t(0x7000 | (m.read16(s + 0x1E) & 0x3FF));
        const auto is = [&](uint32_t a) {
            if (m.read16(a) != id) return false;
            const int len = m.read16(a + 2), ofs = m.read16(a + 4), room = -int32_t(uint32_t(m.read16(a - 4)) << 16 | m.read16(a - 2)) - len;
            return room >= 8 && room < 12 && ofs >= 4 && ofs <= 20 && !(ofs & 1) && len > ofs + 6 && m.read16(a + 4 + ofs) >= 20 && m.read16(a + 4 + ofs) <= 400;
        };
        if (!at_ || !is(at_)) { at_ = 0; for (uint32_t a = 0x400004; a < 0x4BFF00; a += 2) if (is(a)) { at_ = a; break; } }
        return at_ ? at_ + 4 + m.read16(at_ + 4) : 0;
    }
    static void write(k2::Machine& m, int word, double pull) {       // what the OS's own routine at $3C88 does
        m.write16(kTempo, uint16_t(word));
        const uint32_t step = uint32_t(word * 65536. / 2500 * pull); m.write16(kStep, uint16_t(step >> 16)); m.write16(kStep + 2, uint16_t(step));
    }
    int mine_ = 0; uint32_t at_ = 0; double lost_ = 0, stopped_ = 1e9;
    double quiet_ = 1e9, since_tick_ = -1e9, ext_left_ = 0, ext_bpm_ = 0, shown_ = 120;
    int64_t last16_ = -1, ticks_ = 0;
    uint32_t origin_ = 0, last_ = 0, seed_ = 2463534242u;
    int held_ = 0, burst_ = 0;
    bool again_ = true, playing_ = false, nudge_ = false, follow_ = false;
};
