// K_2_K: rommix0's K2000 Reborn engine (AGPL-3.0) behind the hardware layer of Soniq Sixteen Plus (GPL-3.0),
// as a launcher app for the MPC One G2. Screen, touch, pads, knobs and audio are the MPC's own. AGPL-3.0.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>
#include <chrono>
#include <fcntl.h>
#include <sys/stat.h>
#include "app/image.h"
#include "app/rom_id.h"
#include "tempo.h"
#include "k2/buttons.h"
#include "k2/machine.h"
#include "k2/output.h"
#ifndef SIM
#include <dlfcn.h>
#include <drm/drm.h>
#include <drm/drm_mode.h>
#include <errno.h>
#include <linux/input.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#endif
#define VERSION "1.0.0"
static const int SR = 44100, BLOCK = 128;
static int MAIN_NOTE = 0x29; static uint8_t PAD_MODEL = 0x00;
static const int CW = 1280, CH = 800;

// ================================================================== clock and log
#ifdef SIM
static std::atomic<int64_t> g_sim_samples{0};
static double now_s() { return g_sim_samples.load() / (double)SR; }
#else
static double now_s() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
#endif
static double g_t0 = 0;
static FILE* g_log = nullptr;
static std::mutex g_log_mx;
static void logf(const char* fmt, ...) {
    char buf[600];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    std::lock_guard<std::mutex> lk(g_log_mx);
    if (g_log) { fprintf(g_log, "%9.3f  %s\n", now_s() - g_t0, buf); fflush(g_log); }
#ifdef SIM
    printf("%9.3f  %s\n", now_s() - g_t0, buf);
#endif
}

static std::string g_dir = ".";            // the launcher's folder: ROMs/, Disks/, skin.bin, logs

// ================================================================== images
struct Img { int w = 0, h = 0, n = 0; std::vector<uint32_t> px; const uint32_t* frame(int i) const { return px.data() + (size_t)w * h * std::max(0, std::min(i, n - 1)); } };
static std::map<std::string, Img> g_img;
static bool load_skin(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb"); if (!f) return false;
    for (;;) {
        char name[32]; uint32_t hdr[3];
        if (fread(name, 1, 32, f) != 32 || fread(hdr, 4, 3, f) != 3) break;
        Img im; im.w = hdr[0]; im.h = hdr[1]; im.n = hdr[2];
        im.px.resize((size_t)im.w * im.h * im.n);
        if (fread(im.px.data(), 4, im.px.size(), f) != im.px.size()) break;
        g_img[std::string(name, strnlen(name, 32))] = std::move(im);
    }
    fclose(f);
    return g_img.count("font_big") != 0;
}
static uint32_t g_canvas[CW * CH];
static inline void blend_px(uint32_t& d, uint32_t s, int extra = 255) {
    int a = ((s >> 24) * extra) / 255; if (!a) return;
    if (a == 255) { d = s | 0xff000000; return; }
    auto ch = [&](int sh) { int dc = (d >> sh) & 255, sc = (s >> sh) & 255; return (uint32_t)((dc * (255 - a) + sc * a) / 255) << sh; };
    d = 0xff000000 | ch(16) | ch(8) | ch(0);
}
static void blit(const Img& im, int frame, int x, int y, bool alpha = true) {
    const uint32_t* src = im.frame(frame);
    for (int j = 0; j < im.h; j++) {
        int Y = y + j; if (Y < 0 || Y >= CH) continue;
        for (int i = 0; i < im.w; i++) {
            int X = x + i; if (X < 0 || X >= CW) continue;
            if (alpha) blend_px(g_canvas[Y * CW + X], src[j * im.w + i]); else g_canvas[Y * CW + X] = src[j * im.w + i] | 0xff000000;
        }
    }
}
static void fill(int x, int y, int w, int h, uint32_t c) {
    for (int j = std::max(0, y); j < std::min(CH, y + h); j++)
        for (int i = std::max(0, x); i < std::min(CW, x + w); i++) g_canvas[j * CW + i] = c;
}
// text in a font strip (95 glyphs from ' '), tinted, clipped to max_w pixels
static void text(const char* fontname, int x, int y, const std::string& s, uint32_t col, int max_w = 100000) {
    auto it = g_img.find(fontname); if (it == g_img.end()) return;
    const Img& f = it->second;
    for (size_t k = 0; k < s.size(); k++, x += f.w) {
        if ((int)((k + 1) * f.w) > max_w) break;
        int c = (unsigned char)s[k]; if (c < 32 || c > 126) c = '?';
        const uint32_t* g = f.frame(c - 32);
        for (int j = 0; j < f.h; j++) for (int i = 0; i < f.w; i++) {
            int a = g[j * f.w + i] >> 24; if (!a) continue;
            int X = x + i, Y = y + j; if (X < 0 || X >= CW || Y < 0 || Y >= CH) continue;
            blend_px(g_canvas[Y * CW + X], (col & 0xffffff) | ((uint32_t)a << 24));
        }
    }
}
static bool ends_with(const std::string& s, const char* e) {
    size_t n = strlen(e); if (s.size() < n) return false;
    for (size_t i = 0; i < n; i++) if (tolower((unsigned char)s[s.size() - n + i]) != e[i]) return false;
    return true;
}

static std::vector<uint8_t> read_file(const std::string& p) {
    std::vector<uint8_t> v; FILE* f = fopen(p.c_str(), "rb"); if (!f) return v;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); if (n > 0) { v.resize((size_t)n); if (fread(v.data(), 1, v.size(), f) != v.size()) v.clear(); }
    fclose(f); return v;
}
static bool write_file(const std::string& p, const uint8_t* d, size_t n) {   // written beside the old one, then swapped in
    const std::string t = p + ".new"; FILE* f = fopen(t.c_str(), "wb"); if (!f) return false;
    bool ok = fwrite(d, 1, n, f) == n; ok = fflush(f) == 0 && ok; fsync(fileno(f)); fclose(f);
    return ok && rename(t.c_str(), p.c_str()) == 0;
}

// 48 kHz to 44.1 kHz: 160 in, 147 out, a windowed sinc of 32 taps for each of the 147 phases
class Down {
public:
    static const int T = 32;
    Down() {
        for (int p = 0; p < 147; p++) { double s = 0;
            for (int k = 0; k < T; k++) { double x = k - (T / 2 - 1) - p / 147.0, c = 0.90, w = 0.5 + 0.5 * std::cos(M_PI * x / (T / 2));
                double v = std::fabs(x) >= T / 2 ? 0 : (std::fabs(x) < 1e-9 ? c : std::sin(M_PI * c * x) / (M_PI * x)) * w; c_[p][k] = (float)v; s += v; }
            for (int k = 0; k < T; k++) c_[p][k] = (float)(c_[p][k] / s); }
    }
    int need(int out) const { return (phase_ + out * 160 - 1) / 147 + T - have_; }   // input frames still missing
    void push(float l, float r) { buf_[have_][0] = l; buf_[have_][1] = r; have_++; }
    void pull(float* out, int n) {
        int at = 0;
        for (int i = 0; i < n; i++) { float l = 0, r = 0; const float* c = c_[phase_ % 147];
            for (int k = 0; k < T; k++) { l += c[k] * buf_[at + k][0]; r += c[k] * buf_[at + k][1]; }
            out[2 * i] = l; out[2 * i + 1] = r; phase_ += 160; at += phase_ / 147; phase_ %= 147; }
        memmove(buf_, buf_ + at, sizeof(buf_[0]) * (size_t)(have_ - at)); have_ -= at;
    }
private:
    float c_[147][T]; float buf_[1024][2] = {}; int have_ = 0, phase_ = 0;
};

// ================================================================== the engine (runs the K2000)
enum EvType : uint8_t { DO_BTN, DO_WHEEL, DO_CTL, DO_MIDI, DO_BYTES, DO_SAMPLE, DO_CLOCK, DO_ALIGN, DO_RESTART, DO_TEMPO, DO_KEY, DO_TRANSPORT };
enum { T_PLAY = 1, T_STOP, T_REC };
struct Ev { uint8_t type, a, b, c; int n; };
class Engine {
    using Button = k2::Button;
public:
    bool post(const Ev& e) { int w = wr_.load(std::memory_order_relaxed), nx = (w + 1) & (Q - 1); if (nx == rd_.load(std::memory_order_acquire)) return false; q_[w] = e; wr_.store(nx, std::memory_order_release); return true; }
    void button(k2::Button b, bool on) { post({DO_BTN, (uint8_t)b, on, 0, 0}); }
    void wheel(int d) { post({DO_WHEEL, 0, 0, 0, d}); }
    void control(k2::Control c, int v) { post({DO_CTL, (uint8_t)c, 0, 0, v}); }
    void sample_page() { post({DO_SAMPLE, 0, 0, 0, 0}); }
    std::atomic<bool> sample_refused{false};                                            // set when the SAMPLE key could not get there
    void midi(uint8_t s, uint8_t d1, uint8_t d2) { post({DO_MIDI, s, d1, d2, 0}); }
    // Outside MIDI goes on as whole messages, each with its own status byte, so that the tempo's controllers can go in between.
    struct Port { uint8_t st = 0, d[2]; int n = 0; bool sysex = false; } ports[8];
    void bytes(size_t port, const uint8_t* b, int n) {
        Port& p = ports[port & 7];
        for (int i = 0; i < n; i++) { const uint8_t c = b[i];
            if (c >= 0xF8) { if (c == 0xF8 || (c >= 0xFA && c <= 0xFC)) realtime(c); continue; }
            if (c == 0xF0) { p.sysex = true; p.st = 0; post({DO_BYTES, c, 0, 0, 1}); continue; }
            if (p.sysex) { if (c == 0xF7 || c < 0x80) { post({DO_BYTES, c, 0, 0, 1}); if (c == 0xF7) p.sysex = false; continue; } p.sysex = false; post({DO_BYTES, 0xF7, 0, 0, 1}); }
            if (c & 0x80) { p.st = c < 0xF0 ? c : 0; p.n = 0; continue; }
            if (!p.st) continue;
            p.d[p.n++] = c; const int hi = p.st & 0xF0;
            if (p.n < (hi == 0xC0 || hi == 0xD0 ? 1 : 2)) continue;
            p.n = 0; post({DO_MIDI, p.st, p.d[0], (uint8_t)(hi == 0xC0 || hi == 0xD0 ? 0 : p.d[1]), 0});
        }
    }
    int take_out(uint8_t* dst, int max) { int r = or_.load(), w = ow_.load(std::memory_order_acquire), n = 0; while (r != w && n < max) { dst[n++] = oq_[r]; r = (r + 1) & 4095; } or_.store(r, std::memory_order_release); return n; }

    std::vector<std::string> notice;                                     // instead of the K2000's screen, when it cannot start
    std::mutex text_mx; std::string status = "STARTING";
    void set_status(const std::string& s) { { std::lock_guard<std::mutex> g(text_mx); status = s; } logf("STATUS %s", s.c_str()); }
    std::string get_status() { std::lock_guard<std::mutex> g(text_mx); return status; }

    std::atomic<bool> booted{false};
    std::atomic<int> peak_us{0}, late{0};
    std::atomic<float> load{0};
    std::atomic<uint8_t> leds{0};                                                        // the mode lights, as the OS sets them
    std::mutex pic_mx; uint8_t pic[k2::Lcd::kPictureSize] = {}; std::string text;       // the screen, copied for the UI
    std::vector<uint8_t> ram_out() { return m_ ? m_->ram() : std::vector<uint8_t>(); }   // only once the audio thread has ended

    // sample memory goes to the MPC's storage on quitting and comes back at the start; the real one forgets it
    void keep_samples() {
        const auto w = m_ ? m_->samples() : std::vector<int16_t>(); const std::string p = g_dir + "/samples.bin";
        if (w.empty()) { unlink(p.c_str()); return; }
        logf("samples saved: %d K %s", (int)(w.size() >> 9), write_file(p, (const uint8_t*)w.data(), w.size() * 2) ? "ok" : "FAILED");
    }
    // Our programs, keymaps and samples in front of what the K2000 needs from its own setup ROM: effects, tunings, velocity maps.
    // Objects there: a word of type and number, a word of length; in one block from $20 whose length is written negative.
    static bool setup_rom(const std::vector<uint8_t>& hi, const std::vector<uint8_t>& lo, const std::vector<uint8_t>& ours, std::vector<uint8_t>& outHi, std::vector<uint8_t>& outLo) {
        std::vector<uint8_t> x(hi.size() * 2); for (size_t i = 0; i < hi.size(); i++) { x[2 * i] = hi[i]; x[2 * i + 1] = lo[i]; }
        const auto w16 = [&](size_t a) { return (uint32_t)x[a] << 8 | x[a + 1]; }; const auto w32 = [&](size_t a) { return w16(a) << 16 | w16(a + 2); };
        const int32_t block = (int32_t)w32(32); if (block >= 0 || 32 + (size_t)-(int64_t)block > x.size() || ours.empty()) return false;
        const size_t end = 32 + (size_t)-(int64_t)block; std::vector<uint8_t> body = ours; int effects = 0;
        for (size_t q = 36; q + 4 <= end;) { const uint32_t t = w16(q), n = w16(q + 2); if (!t || n < 4 || q + n > end) break;
            const uint32_t type = t & 0x8000 ? t >> 10 : t >> 8; effects += type == 113; if (type < 36 || type > 39) body.insert(body.end(), x.begin() + (long)q, x.begin() + (long)(q + n)); q += n; }
        if (effects < 47 || body.size() + 40 > x.size()) return false;
        std::vector<uint8_t> y(x.begin(), x.begin() + 32); const auto p32 = [&](size_t a, uint32_t v) { for (int i = 0; i < 4; i++) y[a + (size_t)i] = (uint8_t)(v >> (24 - 8 * i)); };
        y.resize(36); p32(32, (uint32_t)-(int32_t)(body.size() + 4)); y.insert(y.end(), body.begin(), body.end()); p32(4, (uint32_t)y.size() + 4); y.resize(x.size());
        outHi.resize(hi.size()); outLo.resize(lo.size()); for (size_t i = 0; i < hi.size(); i++) { outHi[i] = y[2 * i]; outLo[i] = y[2 * i + 1]; }
        return true;
    }
    void boot() {
        set_status("LOADING");
        k2::Roms r; std::map<std::string, std::vector<uint8_t>> found;
        if (DIR* d = opendir((g_dir + "/ROMs").c_str())) {                   // whatever the files are called
            while (dirent* e = readdir(d)) { if (e->d_name[0] == '.') continue;
                auto v = read_file(g_dir + "/ROMs/" + e->d_name); const size_t size = v.size(); if (size < 1024 || size > (16u << 20)) continue;
                const char* n; do n = k2::app::romName(v); while (!n && k2::app::halveDump(v));
                logf("rom: %s, %d bytes: %s", e->d_name, (int)size, n ? n : "not one I know"); if (n) found[n] = std::move(v); }
            closedir(d); }
        std::vector<std::string> missing;
        const auto take = [&](const char* n, std::vector<uint8_t>& to, const char* what) { auto it = found.find(n); if (it == found.end()) missing.push_back(what); else to = it->second; };
        take("eng387_hi", r.engHi, "OPERATING SYSTEM 3.87C, HI"); take("eng387_lo", r.engLo, "OPERATING SYSTEM 3.87C, LO"); take("fx", r.fx, "EFFECTS (AUDIO) ROM, V4");
        std::string why = "SETUP ROM, HI AND LO (V6.0 IS THE TESTED ONE)";
        const std::vector<uint8_t> ours = read_file(g_dir + "/Factory/sounds.bin");
        for (const char* n : {"su6", "su", "suvx", "su1"}) { const std::string a = n; if (!r.setupHi.empty() || !found.count(a + "_hi") || !found.count(a + "_lo")) continue;
            if (setup_rom(found[a + "_hi"], found[a + "_lo"], ours, r.setupHi, r.setupLo)) logf("setup ROM: effects and tunings from %s", n); else why = "A SETUP ROM WITH THE EFFECTS IN IT (V6.0)"; }
        if (r.setupHi.empty()) missing.push_back(why);
        r.font = read_file(g_dir + "/Factory/font.bin");
        const std::vector<uint8_t> pcm = read_file(g_dir + "/Factory/waves.bin");
        if (pcm.size() != 8u << 20 || ours.empty()) missing.push_back("THE FACTORY FOLDER: COPY THE WHOLE APP AGAIN");
        if (!missing.empty()) {
            { std::lock_guard<std::mutex> g(text_mx); notice = {"THIS APP NEEDS DUMPS OF YOUR OWN K2000'S ROMS.", "PUT THEM IN THE APP'S ROMs FOLDER. ANY FILE NAMES WILL DO.", "", "STILL MISSING:"}; for (auto& m : missing) notice.push_back("  " + m); }
            set_status("ROMS MISSING"); return; }
        for (size_t i = 0; i < 8; i++) { r.pcm[i].resize(0x100000); for (size_t w = 0; w < 0x100000; w++) r.pcm[i][w] = pcm[((i / 2) * 0x100000 + w) * 2 + (i & 1)]; }
        std::string err; auto m = k2::Machine::create(r, err);
        if (!m) { set_status("ROMS: " + err); return; }
        if (auto v = read_file(g_dir + "/tempo.txt"); v.size() > 1) { const int b = atoi(std::string(v.begin(), v.end()).c_str()); if (b >= 20 && b <= 255) boot_bpm_ = b; }
        std::vector<uint8_t> ram = read_file(g_dir + "/memory.bin"); bool have = !ram.empty() && m->setRam(ram);
        if (have) if (auto v = read_file(g_dir + "/samples.bin"); v.size() > 1) { std::vector<int16_t> w(v.size() / 2); memcpy(w.data(), v.data(), w.size() * 2); logf("samples: %d K back in memory %s", (int)(v.size() >> 10), m->setSamples(w) ? "ok" : "FAILED"); }
        disks(*m);
        m->sampler.fitted = true;
#ifdef SIM
        if (getenv("K2_TRACE")) m->onDevice = [this](const auto& a) { static uint32_t last = ~0u; if (a.write && (a.addr >> 18) == 0x7C0000 >> 18 && a.addr < 0x7E0000 && a.value != last) { last = a.value; printf("ctl %.3f %04X pc %06X\n", samples_ / (double)SR, a.value, a.pc); } };
#endif
        m->powerOn(); need_enter_ = first_ = setting_up = !have;
        m_ = std::move(m); booted = true; set_status(have ? "RUNNING" : "FIRST START, ONE MINUTE");
    }

    // ---- disks: Disks/ becomes SCSI 0 (read only), Saves/K2000.img is SCSI 1
    void disks(k2::Machine& m) {
        std::vector<k2::app::DosFile> files; size_t total = 0; std::vector<std::string> names;
        if (DIR* d = opendir((g_dir + "/Disks").c_str())) { while (dirent* e = readdir(d)) { std::string n = e->d_name;
            if (n[0] != '.' && (ends_with(n, ".krz") || ends_with(n, ".k25") || ends_with(n, ".k26") || ends_with(n, ".wav") || ends_with(n, ".aif") || ends_with(n, ".mid"))) names.push_back(n); } closedir(d); }
        std::sort(names.begin(), names.end());
        for (auto& n : names) { auto v = read_file(g_dir + "/Disks/" + n); if (v.empty()) { logf("disk: cannot read %s", n.c_str()); continue; }
            if (total + v.size() > (300u << 20) || files.size() >= 500) { logf("disk: no room for %s", n.c_str()); continue; } total += v.size(); files.push_back({n, std::move(v)}); }
        std::string err;
        if (!files.empty()) { image1_ = k2::app::dosDisk(files, 0, err); if (image1_.empty()) logf("disk: %s", err.c_str()); else { med1_ = {1, (uint32_t)(image1_.size() / 512), true, false}; m.insert(k2::Drive::Scsi0, med1_); } }
        logf("disk: %d files, %d MB on SCSI 0", (int)files.size(), (int)(total >> 20));
        const std::string sp = g_dir + "/Saves/K2000.img"; struct stat st;
        if (stat(sp.c_str(), &st) != 0) { mkdir((g_dir + "/Saves").c_str(), 0755); auto v = k2::app::dosDisk({}, 32768, err); if (v.empty() || !write_file(sp, v.data(), v.size())) logf("disk: cannot make the save disk %s", err.c_str()); }
        fd0_ = open(sp.c_str(), O_RDWR | O_CLOEXEC);
        if (fd0_ >= 0 && fstat(fd0_, &st) == 0) { med0_ = {2, (uint32_t)(st.st_size / 512), false, false}; m.insert(k2::Drive::Scsi1, med0_); }
    }
    std::atomic<uint32_t> served{0};                 // disk requests answered: while it moves, the machine runs ahead
    void serve() {                                    // worker thread
        if (!booted) return;
        k2::SectorPort::Request r;
        auto& p1 = m_->port(k2::Drive::Scsi0);
        if (p1.pending(r)) { served++; if (r.write || r.medium != med1_.id || r.sector >= med1_.sectors) p1.reply(false); else p1.reply(true, &image1_[(size_t)r.sector * 512], (int)std::min<uint32_t>(64, med1_.sectors - r.sector)); }
        auto& p0 = m_->port(k2::Drive::Scsi1);
        if (p0.pending(r)) { served++;
            if (r.medium != med0_.id || r.sector >= med0_.sectors) p0.reply(false);
            else if (r.write) p0.reply(pwrite(fd0_, r.data, 512, (off_t)r.sector * 512) == 512);
            else { static uint8_t b[64 * 512]; int n = (int)std::min<uint32_t>(64, med0_.sectors - r.sector); p0.reply(pread(fd0_, b, (size_t)n * 512, (off_t)r.sector * 512) == n * 512, b, n); }
        }
        auto& pf = m_->port(k2::Drive::Floppy); if (pf.pending(r)) pf.reply(false);
    }
    void close_disks() { if (fd0_ >= 0) { fsync(fd0_); close(fd0_); fd0_ = -1; } }

    // ---- the CPU test: 24 held notes on heavy programs, into the log
    std::atomic<bool> bench{false};
    void bench_tick(k2::Machine& m) {
        static const int P[6] = {76, 41, 21, 171, 58, 199};
        auto M = [&](uint8_t a, uint8_t b, uint8_t c) { uint8_t x[3] = {a, b, c}; m.midi(x, 3); };
        const int64_t t = samples_ - bench_at_, step = SR * 5;
        const int i = (int)(t / step), ph = (int)(t % step);
        if (i != bench_i_) {
            if (bench_i_ >= 0) { for (int n = 0; n < 24; n++) M(0x80, (uint8_t)(36 + n * 2), 0); M(0xB0, 120, 0);
                logf("CPUTEST program %d, 24 notes: average %.0f%%, worst block %.0f%%, late blocks %d", P[bench_i_], 100 * bench_sum_ / std::max(1, bench_n_), 100 * bench_max_, bench_late_); best_ = std::max(best_, 100 * bench_sum_ / std::max(1, bench_n_)); }
            if (i >= 6) { bench = false; bench_i_ = -2; char b[60]; snprintf(b, sizeof b, "CPU TEST: HEAVIEST %.0f%%", best_); set_status(b); return; }
            bench_i_ = i; bench_sum_ = bench_max_ = 0; bench_n_ = bench_late_ = 0; M(0xB0, 0x20, (uint8_t)(P[i] / 100)); { uint8_t x[2] = {0xC0, (uint8_t)(P[i] % 100)}; m.midi(x, 2); } bench_on_ = false;
        }
        if (!bench_on_ && ph > SR / 2) { for (int n = 0; n < 24; n++) M(0x90, (uint8_t)(36 + n * 2), 90); bench_on_ = true; }
    }

    // ---- the very first start: the OS fills its memory, then this sets up the disk and the sampling page as a player would.
    // Each step waits for its page; if one does not come, the rest is left out.
    std::atomic<bool> setting_up{false};
    void first_start(k2::Machine& m) {
        struct Step { char what; int n; const char* page; };
        static const Step S[] = {{'b', (int)Button::Disk, "ProgramMode"}, {'w', 1, "DiskMode"}, {'b', (int)Button::Program, "DiskMode"},
            {'s', 0, "ProgramMode"}, {'a', 1, "SampleMode"}, {'b', (int)Button::Right, "SampleMode"}, {'w', 9, "SampleMode"}, {'b', (int)Button::Right, "SampleMode"}, {'b', (int)Button::Right, "SampleMode"}, {'b', (int)Button::Right, "SampleMode"},
            {'w', 1, "SampleMode"}, {'w', 1, "SampleMode"}, {'b', (int)Button::Left, "SampleMode"}, {'b', (int)Button::Left, "SampleMode"}, {'b', (int)Button::Left, "SampleMode"}, {'b', (int)Button::Left, "SampleMode"}, {'b', (int)Button::Program, "SampleMode"}};
        const int n = (int)(sizeof S / sizeof *S);
        const auto done = [&](const char* how) { first_ = false; setting_up = false; logf("first start: %s after %d steps, %.0f s", how, step_, samples_ / (double)SR); set_status("RUNNING"); };
        if (samples_ - step_at_ < SR * 7 / 10) return;
        if (step_ == n) { if (m.lcd.line(0).find("ProgramMode") != std::string::npos) done("ready"); return; }
        if (m.lcd.line(0).find(S[step_].page) == std::string::npos) { if (samples_ - step_at_ > SR * (step_ ? 6 : 100)) { m.scanner.button((uint8_t)Button::Program, true); m.scanner.button((uint8_t)Button::Program, false); done("gave up"); } return; }
        if (step_ == 0 && !step_at_) { step_at_ = samples_; return; }            // let the first page settle
        const Step& s = S[step_++]; step_at_ = samples_;
        if (s.what == 'b') { m.scanner.button((uint8_t)s.n, true); m.scanner.button((uint8_t)s.n, false); }
        else if (s.what == 'w') m.scanner.wheel(s.n);
        else if (s.what == 's') { go_ = 1; go_at_ = samples_; }
        else if (m.lcd.line(2).find("Digital") != std::string::npos) m.scanner.wheel(s.n);
    }

    // ---- the SAMPLE key: MASTER, then its Sample soft key, each only once the screen shows it is there.
    // From the keymap editor the OS has its own way in, the MIDI key.
    static bool recording(k2::Machine& m) { for (int i = 2; i < 6; i++) if (m.lcd.line(i).find("CLR] to stop") != std::string::npos) return true; return false; }
    void go_sample(k2::Machine& m) {
        const auto press = [&](Button b) { m.scanner.button((uint8_t)b, true); m.scanner.button((uint8_t)b, false); go_at_ = samples_; };
        const auto has = [&](int row, const char* t) { return m.lcd.line(row).find(t) != std::string::npos; };
        const bool late = samples_ - go_at_ > SR * 3 / 2;
        if (go_ == 1) {
            if (has(0, "SampleMode") || has(0, "SampleRecord")) go_ = 0;
            else if (has(0, "KeyMap")) { press(Button::Midi); go_ = 0; }
            else if (has(0, "Edit")) { go_ = 0; sample_refused = true; }              // MASTER is Mark in there
            else { press(Button::Master); go_ = 2; }
        } else if (go_ == 2) {
            if (has(0, "MasterMode") && has(7, "Sample") && samples_ - go_at_ > SR / 8) { press(Button::Soft4); go_ = 3; }
            else if (late) { go_ = 0; sample_refused = true; }
        } else if (has(0, "SampleMode") || late) go_ = 0;
    }

    // ---- tempo: the app keeps time and plays it to the K2000 as Ctl A-H (tempo.h)
    std::atomic<float> shown_bpm{120}; std::atomic<bool> clocked{false}, playing{false}, recording_song{false};
    void set_tempo(int bpm) { post({DO_TEMPO, 0, 0, 0, bpm}); }
    void key(int note, int vel) { post({DO_KEY, (uint8_t)note, (uint8_t)vel, 0, 0}); }          // the K2000's own keyboard: it plays whatever channel or track is current
    void transport(int what) { post({DO_TRANSPORT, (uint8_t)what, 0, 0, 0}); }
    std::atomic<bool> transport_refused{false};
    void realtime(uint8_t b) { post({DO_CLOCK, b, 0, 0, 0}); }
    void tapped() { post({DO_ALIGN, 0, 0, 0, 0}); }
    void from_the_top() { post({DO_RESTART, 0, 0, 0, 0}); }
    void heard(uint8_t st, uint8_t vel) { const int hi = st & 0xF0; if (hi == 0x90 || hi == 0x80) tempo_.note(hi == 0x90 && vel > 0); }

    // ---- PLAY, STOP and REC: the soft keys of the K2000's Song page, which this opens first if need be
    void go_transport(k2::Machine& m) {
        const auto press = [&](Button b) { m.scanner.button((uint8_t)b, true); m.scanner.button((uint8_t)b, false); };
        const std::string keys = m.lcd.line(7), top = m.lcd.line(0);
        const bool here = (keys.find("Play") != std::string::npos || keys.find("Pause") != std::string::npos) && keys.find("Stop") != std::string::npos;
        if (here && (tr_ != T_REC || keys.find("Record") != std::string::npos)) {
            if (samples_ - tr_at_ < SR / 8 && tr_asked_) return;                    // the page has just come
            press(tr_ == T_PLAY ? Button::Soft2 : tr_ == T_STOP ? Button::Soft3 : Button::Soft1); tr_ = 0;
        } else if (top.find("Edit") != std::string::npos) { tr_ = 0; transport_refused = true; }     // SONG is Jump in there
        else if (!tr_asked_) { press(Button::Song); tr_asked_ = true; tr_at_ = samples_; }
        else if (samples_ - tr_at_ > SR * 3 / 2) { tr_ = 0; transport_refused = true; }
    }
    // The Song page only shows a new tempo when it is drawn again.
    void refresh_song_page(k2::Machine& m) {
        if (samples_ - tempo_set_at_ < SR * 2 / 5) return;
        tempo_set_at_ = -1;
        const std::string l = m.lcd.line(1); const size_t at = l.find("Tempo:");
        if (m.lcd.line(0).find("SongMode:MAIN") == std::string::npos || at == std::string::npos || atoi(l.c_str() + at + 6) == (int)std::lround(tempo_.shown())) return;
        m.scanner.button((uint8_t)Button::Song, true); m.scanner.button((uint8_t)Button::Song, false);
    }

    void process(int32_t* out, int n, const float* in = nullptr, int got = 0) {   // in: the MPC's inputs, whatever has arrived
        const double t0 = wall();
        if (!booted) { memset(out, 0, sizeof(int32_t) * 2 * (size_t)n); return; }
        k2::Machine& m = *m_;
        int r = rd_.load(std::memory_order_relaxed); const int w = wr_.load(std::memory_order_acquire);
        while (r != w) { const Ev e = q_[r]; r = (r + 1) & (Q - 1);
            if (setting_up && (e.type == DO_BTN || e.type == DO_WHEEL || e.type == DO_SAMPLE)) continue;
            switch (e.type) {
            case DO_BTN:                                                                    // any of the three keys ends a recording: three at once is no fun on glass
                if (e.b && (e.a == (uint8_t)Button::PlusMinus || e.a == (uint8_t)Button::Digit0 || e.a == (uint8_t)Button::Clear) && recording(m)) { m.panelInterrupt(); eaten_ = e.a; break; }
                if (!e.b && eaten_ == e.a) { eaten_ = -1; break; }
                m.scanner.button(e.a, e.b); break;
            case DO_WHEEL: m.scanner.wheel(e.n); break;
            case DO_SAMPLE: if (recording(m)) m.panelInterrupt(); else if (!go_) { go_ = 1; go_at_ = samples_; } break;
            case DO_CTL: m.scanner.control((k2::Control)e.a, e.n); break;
            case DO_CLOCK: m.midi(&e.a, 1); if (e.a == 0xF8) tempo_.clock(); else if (e.a == 0xFA) tempo_.start(); break;
            case DO_ALIGN: tempo_.align(); break;
            case DO_RESTART: tempo_.restart(); break;
            case DO_TEMPO: tempo_.set(m, e.n); tempo_set_at_ = samples_; break;
            case DO_KEY: m.scanner.key(e.a, e.b); tempo_.note(e.b > 0); break;
            case DO_TRANSPORT:
                if (e.a == T_STOP && !tempo_.playing() && !recording_song) { for (uint8_t c = 0; c < 16; c++) { const uint8_t off[6] = {(uint8_t)(0xB0 | c), 120, 0, (uint8_t)(0xB0 | c), 123, 0}; m.midi(off, 6); } tempo_.silence(); }
                else if (!setting_up) { tr_ = e.a; tr_asked_ = false; tr_at_ = samples_; }
                break;
            case DO_MIDI: { heard(e.a, e.c); if ((e.a & 0xF0) == 0xB0 && (e.b == 120 || e.b == 123)) tempo_.silence(); const uint8_t b[3] = {e.a, e.b, e.c}; const int hi = e.a & 0xF0; m.midi(b, hi == 0xC0 || hi == 0xD0 ? 2 : 3); break; }
            case DO_BYTES: { const uint8_t b[3] = {e.a, e.b, e.c}; m.midi(b, e.n); break; } } }
        rd_.store(r, std::memory_order_release);
        if (!up_ && samples_ > SR && m.lcd.line(0).find("Mode") != std::string::npos) up_ = true;    // the OS has filled its memory
        if (up_) {                                        // the tempo, on the channel last played
            if (boot_bpm_ && !setting_up) { if (!tempo_.has_song(m)) tempo_.set(m, boot_bpm_); boot_bpm_ = 0; }  // a saved song has its own
            tempo_.run(m, n); playing = tempo_.playing();
            if (const std::string t = m.lcd.line(0); t.find("REC READY") != std::string::npos || t.find("RECORDING") != std::string::npos) rec_seen_ = samples_;
            recording_song = rec_seen_ >= 0 && samples_ - rec_seen_ < SR * 3 / 2;                 // the page blinks it
            if (clocked && !tempo_.external()) tempo_set_at_ = samples_;                          // the clock stopped: its tempo stays
            shown_bpm = (float)tempo_.shown(); clocked = tempo_.external();
        }
        if (need_enter_ && samples_ > SR * 3) { m.scanner.button((uint8_t)k2::Button::Enter, true); need_enter_ = false; enter_up_ = samples_ + SR / 8; }
        if (enter_up_ && samples_ > enter_up_) { m.scanner.button((uint8_t)k2::Button::Enter, false); enter_up_ = 0; }
        if (go_) go_sample(m);
        if (tr_) go_transport(m);
        if (tempo_set_at_ >= 0) refresh_song_page(m);
        if (bench) { if (bench_i_ == -2) { bench_i_ = -1; bench_at_ = samples_; best_ = 0; } bench_tick(m); }
        for (int i = 0; i < got; i++) m.sampler.external(in[2 * i], in[2 * i + 1]);
        const int need = down_.need(n); double x[256][8];
        for (int left = need; left > 0;) { const int c = std::min(left, 256); m.render(x, c); for (int i = 0; i < c; i++) { float y[2]; mix_.process(x[i], y); down_.push(y[0], y[1]); } left -= c; }
        float f[BLOCK * 2]; down_.pull(f, n);
        if (m.sampler.monitor()) { const float g = (float)m.sampler.gain(); for (int i = 0; i < std::min(n, got) * 2; i++) f[i] += in[i] * g; }
        for (int i = 0; i < 2 * n; i++) { const float v = std::max(-1.0f, std::min(1.0f, f[i] * 0.8f)); out[i] = (int32_t)(v * 2147483520.0f); }
        uint8_t b; while (m.midiOut(b)) { int ww = ow_.load(), nx = (ww + 1) & 4095; if (nx != or_.load(std::memory_order_acquire)) { oq_[ww] = b; ow_.store(nx, std::memory_order_release); } }
        // Loading at the real thing's speed takes a minute for 16 MB. While the disk is busy and there is time to spare,
        // the machine runs on ahead without sound.
        { const uint32_t sv = served.load(); if (sv != served_seen_) { served_seen_ = sv; disk_at_ = samples_; } }
        if (disk_at_ >= 0 && samples_ - disk_at_ < SR / 4) for (int g = 0; g < 200 && (wall() - t0) < 0.6 * n / SR; g++) m.run(4000);
        samples_ += n;
        if (first_) first_start(m);
        if (samples_ - pic_at_ > SR / 40) { std::unique_lock<std::mutex> lk(pic_mx, std::try_to_lock); if (lk.owns_lock()) { pic_at_ = samples_; m.lcd.picture(pic); leds = m.scanner.leds(); } }
        const double us = (wall() - t0) * 1e6, real = 1e6 * n / SR; const float l = (float)(us / real);
        if ((int)us > peak_us) peak_us = (int)us;
        if (l > 1) late++;
        load = load * 0.99f + 0.01f * l;
        if (bench && bench_on_) { bench_sum_ += l; bench_n_++; bench_max_ = std::max(bench_max_, l); bench_late_ += l > 1; }
    }
private:
    static const int Q = 1024; Ev q_[Q]; std::atomic<int> wr_{0}, rd_{0};
    uint8_t oq_[4096]; std::atomic<int> ow_{0}, or_{0};
    std::unique_ptr<k2::Machine> m_; k2::Output mix_; Down down_;
    std::vector<uint8_t> image1_; k2::Medium med1_, med0_; int fd0_ = -1;
    Tempo tempo_; bool up_ = false; int tr_ = 0, boot_bpm_ = 0; bool tr_asked_ = false; int64_t tr_at_ = 0, tempo_set_at_ = -1, rec_seen_ = -1;
    int step_ = 0; int64_t step_at_ = 0;
    int go_ = 0, eaten_ = -1; int64_t go_at_ = 0;
    bool need_enter_ = false, first_ = false; uint32_t served_seen_ = 0; int64_t disk_at_ = -1, enter_up_ = 0, samples_ = 0, pic_at_ = 0;
    int64_t bench_at_ = 0; int bench_i_ = -2, bench_n_ = 0, bench_late_ = 0; bool bench_on_ = false; float bench_sum_ = 0, bench_max_ = 0, best_ = 0;
    static double wall() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
};
static Engine g_eng;

// ================================================================== the control surface
static void surface_send(const uint8_t* b, size_t n);   // platform
static void led(int cc, int v) { uint8_t m[3] = {0xB0, (uint8_t)cc, (uint8_t)v}; surface_send(m, 3); }
static void pad_rgb(int pad, int r, int g, int b) {
    uint8_t m[12] = {0xF0, 0x47, 0x7F, PAD_MODEL, 0x65, 0x00, 0x04, (uint8_t)pad, (uint8_t)(r & 127), (uint8_t)(g & 127), (uint8_t)(b & 127), 0xF7};
    surface_send(m, sizeof m);
}
static const uint8_t PAD_NOTES[16] = {0x25,0x24,0x2A,0x52, 0x28,0x26,0x2E,0x2C, 0x30,0x2F,0x2D,0x2B, 0x31,0x37,0x33,0x35};
static int pad_index(int note) { for (int i = 0; i < 16; i++) if (PAD_NOTES[i] == note) return i; return -1; }

static const int BANK_BASE[4] = {36, 48, 60, 72};
static const char* NOTE_NAMES[12] = {"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
static std::string note_name(int n) { return std::string(NOTE_NAMES[n % 12]) + std::to_string(n / 12 - 1); }

using k2::Button;
enum Kind { KEY, SAMPLE };
struct Ctl { Kind kind; Button b; const char* name; int x, y, w, h; };
static const int LX = 160, LY = 14;
#include "panel_map.h"
static const int NCTL = sizeof(CTLS) / sizeof(CTLS[0]);

struct Ui {
    int bank = 1, acc[4] = {0, 0, 0, 0}, mod = 0, data = 0, touch_ctl[10], pad_note[16]; double main_down = -1; bool quit = false;
    std::string flash; double flash_until = 0; bool dirty = true;
    Ui() { for (int& t : touch_ctl) t = -1; for (int& p : pad_note) p = -1; }
    void say(const std::string& s) { flash = s; flash_until = now_s() + 2.0; dirty = true; }
    void show_bank() { for (int b = 0; b < 4; b++) led(0x23 + b, b == bank ? 3 : 0); for (int i = 0; i < 16; i++) if (pad_note[i] < 0) pad_rgb(i, 0, 0, 0); }
    void surface_start() { for (int c = 0; c < 128; c++) led(c, 0); show_bank(); led(0x36, 1); led(0x37, 1); }
    void surface_stop() { for (int i = 0; i < 16; i++) pad_rgb(i, 0, 0, 0); for (int c = 0; c < 128; c++) led(c, 0); }
    // TAP TEMPO, or a finger on the BPM: the average of the last few taps. The wheel with TAP held: one BPM a click.
    int leds_on = 0;
    std::vector<double> taps; bool tap_down = false;
    void set_bpm(double b) { want_bpm = std::max(20., std::min(255., b)); g_eng.set_tempo((int)want_bpm); char c[40]; snprintf(c, sizeof c, "TEMPO %.0f BPM", want_bpm); say(c); }
    double want_bpm = 120;
    void tap_tempo() {
        const double t = now_s(); if (!taps.empty() && t - taps.back() > 2.1) taps.clear();
        taps.push_back(t); if (taps.size() > 6) taps.erase(taps.begin());
        if (taps.size() >= 2) set_bpm(std::round(60. * (double)(taps.size() - 1) / (taps.back() - taps.front())));
        g_eng.tapped(); dirty = true;
    }
    void on_note(int ch, int note, int vel, bool on) {
        if (ch == 10) { int p = pad_index(note); if (p < 0) return;
            if (on) { int n = BANK_BASE[bank] + p; pad_note[p] = n; g_eng.key(n, std::max(1, vel)); pad_rgb(p, 127, 127, 127); }
            else if (pad_note[p] >= 0) { g_eng.key(pad_note[p], 0); pad_note[p] = -1; pad_rgb(p, 0, 0, 0); }
            return; }
        if (ch != 1) return;
        switch (note) {
        case 0x36: g_eng.button(Button::Plus, on); break;
        case 0x37: g_eng.button(Button::Minus, on); break;
        case 0x49: if (on) g_eng.transport(T_REC); break;                      // the documented transport notes, in case
        case 0x51: if (on) g_eng.transport(T_STOP); break;
        case 0x35: tap_down = on; if (on) { want_bpm = std::round(g_eng.shown_bpm); tap_tempo(); } break;
        case 0x52: if (on) g_eng.transport(T_PLAY); break;
        case 0x23: case 0x24: case 0x25: case 0x26: if (on) { bank = note - 0x23; show_bank(); say(std::string("PADS ") + "ABCD"[bank] + "  " + note_name(BANK_BASE[bank]) + " - " + note_name(BANK_BASE[bank] + 15)); } break;
        default: if (note == MAIN_NOTE) { main_down = on ? now_s() : -1; if (on) say("HOLD MAIN TO QUIT"); } else if (on) logf("button 0x%02X has no job", note); break;
        }
    }
    void tap(Button b) { g_eng.button(b, true); g_eng.button(b, false); }
    void on_cc(int ch, int cc, int v) {
        if (ch != 1) return;
        const int d = v <= 0x40 ? v : v - 0x80;
        switch (cc) {
        case 0x77: if (v > 0) g_eng.transport(T_REC); return;                  // the G2 sends the transport as controllers
        case 0x75: if (v > 0) g_eng.transport(T_STOP); return;
        case 0x76: if (v > 0) g_eng.transport(T_PLAY); return;
        case 0x13: { int s = steps(0, d); for (int i = 0; i < std::abs(s); i++) tap(s > 0 ? Button::Right : Button::Left); return; }
        case 0x12: { int s = steps(1, d); for (int i = 0; i < std::abs(s); i++) tap(s > 0 ? Button::Up : Button::Down); return; }
        case 0x11: mod = std::max(0, std::min(127, mod + d)); g_eng.control(k2::Control::ModWheel, mod); say("MOD WHEEL " + std::to_string(mod)); return;
        case 0x10: data = std::max(0, std::min(127, data + d)); g_eng.control(k2::Control::DataSlider, data); say("DATA SLIDER " + std::to_string(data)); return;
        case 0x64: if (tap_down) { taps.clear(); set_bpm(want_bpm + d); } else g_eng.wheel(d); return;
        }
    }
    static const int DETENT = 8;
    int steps(int q, int d) { if ((d > 0) != (acc[q] > 0) && acc[q] != 0) acc[q] = 0; acc[q] += d; int s = acc[q] / DETENT; acc[q] -= s * DETENT; return s; }
    void on_poly(int, int v) { g_eng.control(k2::Control::Pressure, v); }   // the K2000 has one pressure for all its keys
    int hit(int x, int y) { int best = -1; double bd = 14.0;
        for (int i = 0; i < NCTL; i++) { const Ctl& c = CTLS[i]; double dx = std::max({0, c.x - x, x - (c.x + c.w - 1)}), dy = std::max({0, c.y - y, y - (c.y + c.h - 1)}), dd = std::sqrt(dx * dx + dy * dy); if (dd < bd) { bd = dd; best = i; } }
        return best; }
    void touch_down(int slot, int x, int y) {
        if (slot < 0 || slot >= 10) return;
        if (y > 705 && x > 960) { tap_tempo(); return; }
        const int i = hit(x, y); touch_ctl[slot] = i; dirty = true; logf("touch %d,%d -> %s", x, y, i >= 0 ? CTLS[i].name : "-"); if (i < 0) return;
        const Ctl& c = CTLS[i];
        if (c.kind == KEY) g_eng.button(c.b, true); else g_eng.sample_page();
    }
    void touch_up(int slot) { if (slot < 0 || slot >= 10) return; const int i = touch_ctl[slot]; touch_ctl[slot] = -1; dirty = true; if (i >= 0 && CTLS[i].kind == KEY) g_eng.button(CTLS[i].b, false); }
    bool held(int i) { for (int t : touch_ctl) if (t == i) return true; return false; }
    void tick() {
        if (g_eng.transport_refused.exchange(false)) say("PRESS EXIT TO LEAVE THIS PAGE FIRST");
        { const int want = (g_eng.playing ? 1 : 0) | (g_eng.recording_song && ((int)(now_s() * 2.5) & 1 || g_eng.playing) ? 2 : 0);
          if (want != leds_on) { leds_on = want; for (int c : {0x52, 0x76}) led(c, want & 1 ? 3 : 0); for (int c : {0x49, 0x77, 0x4A}) led(c, want & 2 ? 3 : 0); } }
        if (g_eng.sample_refused.exchange(false)) say("PRESS EXIT TO LEAVE THIS PAGE, THEN SAMPLE");
        if (main_down > 0 && now_s() - main_down > 3.0) quit = true;
    }
    std::string last_sig;
    void centred(const char* font, int cw, int ch, const Ctl& c, uint32_t col) { const std::string s = c.name; text(font, c.x + (c.w - (int)s.size() * cw) / 2, c.y + (c.h - ch) / 2, s, col); }
    bool render(bool force) {
        uint8_t p[k2::Lcd::kPictureSize]; { std::lock_guard<std::mutex> g(g_eng.pic_mx); memcpy(p, g_eng.pic, sizeof p); }
        std::string sig((const char*)p, sizeof p); char t[200];
        snprintf(t, sizeof t, "%-26s PADS %c %s-%s   CPU %3d%%   LATE %d", g_eng.get_status().c_str(), "ABCD"[bank], note_name(BANK_BASE[bank]).c_str(), note_name(BANK_BASE[bank] + 15).c_str(), (int)(g_eng.load * 100), (int)g_eng.late);
        const uint8_t leds = g_eng.leds; sig += (char)leds; char bp[40]; snprintf(bp, sizeof bp, g_eng.clocked ? "%3.0f BPM  MIDI CLOCK" : "TAP  %3.0f BPM", (double)g_eng.shown_bpm); sig += bp; const bool fl = now_s() < flash_until; sig += t; sig += fl ? flash : "";
        if (!force && !dirty && sig == last_sig) return false;
        last_sig = sig; dirty = false;
        const auto put = [](const char* n, int x, int y, int w, int h) {          // a piece of one of the three pictures
            auto it = g_img.find(n); if (it == g_img.end()) return; const uint32_t* q = it->second.frame(0);
            for (int j = std::max(0, y); j < std::min(CH, y + h); j++) for (int i = std::max(0, x); i < std::min(CW, x + w); i++) g_canvas[j * CW + i] = q[j * CW + i] | 0xff000000; };
        put("bg", 0, 0, CW, CH);
        for (auto& l : LAMPS) if (leds >> l[0] & 1) put("lit", l[1] - 24, l[2] - 24, 48, 38);
        for (int i = 0; i < NCTL; i++) if (held(i)) put("down", CTLS[i].x, CTLS[i].y, CTLS[i].w, CTLS[i].h);
        for (int y = 0; y < 64; y++) for (int x = 0; x < 240; x++) { const bool on = p[(y * 240 + x) >> 3] >> (7 - (x & 7)) & 1; fill(LX + x * 4, LY + y * 4, 4, 4, on ? 0xffeef2ff : 0xff1832be); }
        { std::vector<std::string> nt; { std::lock_guard<std::mutex> g(g_eng.text_mx); nt = g_eng.notice; } int y = LY + 14; for (auto& l : nt) { text("font_big", LX + 24, y, l, 0xeef2ff); y += 28; } }
        text("font_big", 20, 720, fl ? flash : std::string(t), fl ? 0xffffff : 0x9fb2ff);
        text("font_big", 1010, 720, bp, 0xff6a5a);
        text("font_small", 20, 764, "DATA WHEEL = ALPHA WHEEL   Q1 LEFT/RIGHT   Q2 UP/DOWN   Q3 MOD WHEEL   Q4 DATA SLIDER   STOP = NOTES OFF   PLAY, STOP, REC = SONG   HOLD MAIN 3 S TO QUIT", 0x8a8d98);
        return true;
    }
};
static Ui g_ui;

// ================================================================== surface MIDI parser
struct MidiParser {
    uint8_t st = 0, d[2]; int n = 0, need = 0; bool sysex = false;
    void feed(uint8_t b) {
        if (b == 0xF0) { sysex = true; return; }
        if (sysex) { if (b == 0xF7) sysex = false; return; }
        if (b >= 0xF8) return;
        if (b & 0x80) { st = b; n = 0; int hi = b & 0xF0; need = (hi == 0xC0 || hi == 0xD0) ? 1 : 2; return; }
        if (!st) return;
        d[n++] = b; if (n < need) return; n = 0;
        const int ch = (st & 0x0F) + 1, hi = st & 0xF0;
        if (hi == 0x90) g_ui.on_note(ch, d[0], d[1], d[1] > 0);
        else if (hi == 0x80) g_ui.on_note(ch, d[0], 0, false);
        else if (hi == 0xB0) g_ui.on_cc(ch, d[0], d[1]);
        else if (hi == 0xA0 && ch == 10) g_ui.on_poly(d[0], d[1]);
    }
};
static MidiParser g_mp;
static void open_log() {
    char name[256]; time_t tt = time(0); strftime(name, sizeof name, "/k-2-k-%Y%m%d-%H%M%S.log", gmtime(&tt));
    g_log = fopen((g_dir + name).c_str(), "w");
}

#ifndef SIM
static int g_midi = -1;
static void surface_send(const uint8_t* b, size_t n) { if (g_midi >= 0) { ssize_t r = write(g_midi, b, n); (void)r; } }
// ---- the MIDI jacks and USB MIDI devices, through libasound's rawmidi
// The jacks are further ports on the MPC's own internal USB MIDI device (card 1), next to the
// control surface's port: the ones named for MIDI are used and the private one is left alone.
// Any other card with MIDI on it - a USB keyboard in the host port - is used whole.
struct ExtPort { void* in = nullptr; void* out = nullptr; std::string name; };
static std::vector<ExtPort> g_ext;
typedef int (*rm_open_t)(void**, void**, const char*, int);
typedef long (*rm_rw_t)(void*, void*, size_t);
typedef long (*rm_write_t)(void*, const void*, size_t);
typedef int (*rm_close_t)(void*);
typedef int (*rm_info_malloc_t)(void**);
typedef int (*rm_info_t)(void*, void*);
typedef const char* (*rm_info_str_t)(void*);
static rm_open_t rm_open; static rm_rw_t rm_read; static rm_write_t rm_write; static rm_close_t rm_close;
static rm_info_malloc_t rm_info_malloc; static rm_info_t rm_info; static rm_info_str_t rm_info_name, rm_info_subname;
static void* g_rminfo = nullptr;
static double g_ext_scan = -100;
static bool ext_has(const std::string& id) { for (auto& p : g_ext) if (p.name.rfind(id + " ", 0) == 0) return true; return false; }
static void ext_scan() {
    if (!rm_open) {
        void* lib = dlopen("libasound.so.2", RTLD_NOW); if (!lib) return;
        rm_open = (rm_open_t)dlsym(lib, "snd_rawmidi_open"); rm_read = (rm_rw_t)dlsym(lib, "snd_rawmidi_read");
        rm_write = (rm_write_t)dlsym(lib, "snd_rawmidi_write"); rm_close = (rm_close_t)dlsym(lib, "snd_rawmidi_close");
        rm_info_malloc = (rm_info_malloc_t)dlsym(lib, "snd_rawmidi_info_malloc"); rm_info = (rm_info_t)dlsym(lib, "snd_rawmidi_info");
        rm_info_name = (rm_info_str_t)dlsym(lib, "snd_rawmidi_info_get_name"); rm_info_subname = (rm_info_str_t)dlsym(lib, "snd_rawmidi_info_get_subdevice_name");
        if (!rm_open || !rm_info_malloc) { rm_open = nullptr; return; }
        rm_info_malloc(&g_rminfo);
    }
    auto try_open = [&](const std::string& id, bool internal) {
        if (ext_has(id)) return;
        void *in = nullptr, *out = nullptr;
        if (rm_open(&in, &out, id.c_str(), 2 /*SND_RAWMIDI_NONBLOCK*/) < 0) { in = out = nullptr;
            if (rm_open(&in, nullptr, id.c_str(), 2) < 0) in = nullptr;
            if (rm_open(nullptr, &out, id.c_str(), 2) < 0) out = nullptr; }
        if (!in && !out) return;
        std::string nm = "?", sub = "?";
        void* h = in ? in : out;
        if (rm_info(h, g_rminfo) >= 0) { nm = rm_info_name(g_rminfo); sub = rm_info_subname(g_rminfo); }
        std::string lo = sub; for (char& c : lo) c = (char)tolower((unsigned char)c);
        // inMusic names them "... Public", "... Private", "... MIDI Port A": only the lettered ports are jacks
        const bool use = !internal || (lo.find("port") != std::string::npos && lo.find("private") == std::string::npos
                                       && lo.find("public") == std::string::npos);
        static std::map<std::string, bool> told;          // each port is reported once, not at every look
        if (use || !told[id]) logf("midi: %s '%s' / '%s'%s%s -> %s", id.c_str(), nm.c_str(), sub.c_str(), in ? " in" : "", out ? " out" : "", use ? "USING" : "left alone");
        told[id] = true;
        if (!use) { if (in) rm_close(in); if (out) rm_close(out); return; }
        g_ext.push_back({in, out, id + " " + sub});
    };
    for (int sd = 1; sd < 8; sd++) try_open("hw:1,0," + std::to_string(sd), true);
    for (int c = 2; c < 8; c++) { char p[32]; snprintf(p, sizeof p, "/dev/snd/midiC%dD0", c); if (access(p, F_OK) == 0) try_open("hw:" + std::to_string(c) + ",0", false); }
}
static void ext_pump() {
    if (now_s() - g_ext_scan > (g_ext_scan < 0 ? 0 : 5.0)) { g_ext_scan = now_s(); ext_scan(); }   // a USB keyboard plugged in later is found too
    uint8_t b[256];
    for (size_t i = 0; i < g_ext.size(); i++) {
        if (!g_ext[i].in) continue;
        long r = rm_read(g_ext[i].in, b, sizeof b);
        if (r > 0) g_eng.bytes(i, b, (int)r);
        else if (r < 0 && r != -11) { logf("midi: %s gone", g_ext[i].name.c_str()); rm_close(g_ext[i].in); if (g_ext[i].out) rm_close(g_ext[i].out); g_ext.erase(g_ext.begin() + i); i--; }
    }
    int n = g_eng.take_out(b, sizeof b);
    if (n > 0) for (auto& p : g_ext) if (p.out) rm_write(p.out, b, n);
}

static int open_surface() { return open("/dev/snd/midiC1D0", O_RDWR | O_NONBLOCK); }
static uint32_t* g_fb = nullptr; static int g_fbw = 0, g_fbh = 0, g_pitch = 0;
// 270 / 90: turned a quarter either way (the Gen 2 is 270).
// 1 / 2: the two mirrored ways, for a panel wired the other way round.
static int g_rot = 270;                 // both MPC Ones
static inline void canvas_to_panel(int cx, int cy, int& px, int& py) {
    switch (g_rot) {
    case 90: px = g_fbw - 1 - cy; py = cx; break;
    case 1: px = cy; py = cx; break;
    case 2: px = g_fbw - 1 - cy; py = g_fbh - 1 - cx; break;
    default: px = cy; py = g_fbh - 1 - cx; break;
    }
}
static inline void panel_to_canvas(int px, int py, int& cx, int& cy) {
    switch (g_rot) {
    case 90: cy = g_fbw - 1 - px; cx = py; break;
    case 1: cy = px; cx = py; break;
    case 2: cy = g_fbw - 1 - px; cx = g_fbh - 1 - py; break;
    default: cy = px; cx = g_fbh - 1 - py; break;
    }
}
static bool drm_init() {
    int fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (fd < 0) { logf("drm: open failed %d", errno); return false; }
    ioctl(fd, DRM_IOCTL_SET_MASTER, 0);
    drm_mode_card_res res{};
    if (ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res)) { logf("drm: getresources %d", errno); return false; }
    std::vector<uint32_t> conns(res.count_connectors), crtcs(res.count_crtcs), encs(res.count_encoders), fbs(res.count_fbs);
    res.connector_id_ptr = (uint64_t)conns.data(); res.crtc_id_ptr = (uint64_t)crtcs.data();
    res.encoder_id_ptr = (uint64_t)encs.data(); res.fb_id_ptr = (uint64_t)fbs.data();
    ioctl(fd, DRM_IOCTL_MODE_GETRESOURCES, &res);
    for (uint32_t cid : conns) {
        drm_mode_get_connector c{}; c.connector_id = cid;
        ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c);
        if (c.connection != 1 || c.count_modes == 0) continue;
        std::vector<drm_mode_modeinfo> modes(c.count_modes);
        std::vector<uint32_t> cencs(c.count_encoders), props(c.count_props); std::vector<uint64_t> pvals(c.count_props);
        c.modes_ptr = (uint64_t)modes.data(); c.encoders_ptr = (uint64_t)cencs.data();
        c.props_ptr = (uint64_t)props.data(); c.prop_values_ptr = (uint64_t)pvals.data();
        ioctl(fd, DRM_IOCTL_MODE_GETCONNECTOR, &c);
        drm_mode_modeinfo mode = modes[0];
        uint32_t crtc_id = 0, enc_id = c.encoder_id ? c.encoder_id : (cencs.empty() ? 0 : cencs[0]);
        if (enc_id) { drm_mode_get_encoder en{}; en.encoder_id = enc_id; ioctl(fd, DRM_IOCTL_MODE_GETENCODER, &en); crtc_id = en.crtc_id; }
        if (!crtc_id && !crtcs.empty()) crtc_id = crtcs[0];
        drm_mode_create_dumb cd{}; cd.width = mode.hdisplay; cd.height = mode.vdisplay; cd.bpp = 32;
        if (ioctl(fd, DRM_IOCTL_MODE_CREATE_DUMB, &cd)) { logf("drm: create dumb %d", errno); return false; }
        drm_mode_fb_cmd fb{}; fb.width = cd.width; fb.height = cd.height; fb.bpp = 32; fb.depth = 24; fb.pitch = cd.pitch; fb.handle = cd.handle;
        if (ioctl(fd, DRM_IOCTL_MODE_ADDFB, &fb)) { logf("drm: addfb %d", errno); return false; }
        drm_mode_map_dumb md{}; md.handle = cd.handle; ioctl(fd, DRM_IOCTL_MODE_MAP_DUMB, &md);
        void* p = mmap(0, cd.size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, md.offset);
        if (p == MAP_FAILED) { logf("drm: mmap %d", errno); return false; }
        memset(p, 0, cd.size);
        drm_mode_crtc cr{}; cr.crtc_id = crtc_id; cr.fb_id = fb.fb_id; cr.set_connectors_ptr = (uint64_t)&cid;
        cr.count_connectors = 1; cr.mode = mode; cr.mode_valid = 1;
        if (ioctl(fd, DRM_IOCTL_MODE_SETCRTC, &cr)) { logf("drm: setcrtc %d", errno); return false; }
        g_fb = (uint32_t*)p; g_fbw = cd.width; g_fbh = cd.height; g_pitch = cd.pitch / 4;
        logf("drm: %ux%u", cd.width, cd.height);
        return true;
    }
    return false;
}
static void present() {
    if (!g_fb) return;
    // portrait panel 800x1280; rotate the landscape canvas into it, a tile at a time for the cache
    for (int ty = 0; ty < CH; ty += 32) for (int tx = 0; tx < CW; tx += 32)
        for (int cy = ty; cy < ty + 32; cy++) {
            const uint32_t* row = g_canvas + cy * CW;
            for (int cx = tx; cx < tx + 32; cx++) {
                int px, py;
                canvas_to_panel(cx, cy, px, py);
                g_fb[py * g_pitch + px] = row[cx];
            }
        }
}

static int g_touch = -1;
static input_absinfo g_ax{}, g_ay{};
static bool g_swap = false;
static void touch_to_canvas(int rx, int ry, int& cx, int& cy) {
    double nx = (rx - g_ax.minimum) / double(g_ax.maximum - g_ax.minimum + 1);
    double ny = (ry - g_ay.minimum) / double(g_ay.maximum - g_ay.minimum + 1);
    if (g_swap) std::swap(nx, ny);
    int px = (int)(nx * g_fbw), py = (int)(ny * g_fbh);
    panel_to_canvas(px, py, cx, cy);
}

typedef int (*pcm_open_t)(void**, const char*, int, int);
typedef int (*pcm_set_params_t)(void*, int, int, unsigned, unsigned, int, unsigned);
typedef long (*pcm_writei_t)(void*, const void*, unsigned long);
typedef int (*pcm_recover_t)(void*, int, int);
typedef int (*pcm_close_t)(void*);
typedef const char* (*strerror_t)(int);
typedef long (*pcm_readi_t)(void*, void*, unsigned long);
static std::atomic<bool> g_run{true};
static std::atomic<int> g_xruns{0}, g_in_xruns{0}, g_in_empty{0};
static std::atomic<int64_t> g_in_frames{0};
static std::atomic<float> g_in_raw_peak{0};
// What the codec's mixer says, so a silent input can be explained from the log.
static void dump_mixer(void* lib) {
    typedef int (*f_open)(void**, int); typedef int (*f_attach)(void*, const char*); typedef int (*f_reg)(void*, void*, void*);
    typedef int (*f_load)(void*); typedef void* (*f_first)(void*); typedef void* (*f_next)(void*); typedef const char* (*f_name)(void*);
    typedef int (*f_has)(void*); typedef int (*f_getsw)(void*, int, int*); typedef int (*f_range)(void*, long*, long*);
    typedef int (*f_getvol)(void*, int, long*); typedef int (*f_enum_item)(void*, int, unsigned*); typedef int (*f_enum_name)(void*, unsigned, size_t, char*);
    typedef int (*f_enum_items)(void*);
    auto o = (f_open)dlsym(lib, "snd_mixer_open"); auto at = (f_attach)dlsym(lib, "snd_mixer_attach");
    auto rg = (f_reg)dlsym(lib, "snd_mixer_selem_register"); auto ld = (f_load)dlsym(lib, "snd_mixer_load");
    auto first = (f_first)dlsym(lib, "snd_mixer_first_elem"); auto next = (f_next)dlsym(lib, "snd_mixer_elem_next");
    auto name = (f_name)dlsym(lib, "snd_mixer_selem_get_name");
    auto hcs = (f_has)dlsym(lib, "snd_mixer_selem_has_capture_switch"); auto gcs = (f_getsw)dlsym(lib, "snd_mixer_selem_get_capture_switch");
    auto hcv = (f_has)dlsym(lib, "snd_mixer_selem_has_capture_volume"); auto gcr = (f_range)dlsym(lib, "snd_mixer_selem_get_capture_volume_range");
    auto gcv = (f_getvol)dlsym(lib, "snd_mixer_selem_get_capture_volume");
    auto hps = (f_has)dlsym(lib, "snd_mixer_selem_has_playback_switch"); auto gps = (f_getsw)dlsym(lib, "snd_mixer_selem_get_playback_switch");
    auto hpv = (f_has)dlsym(lib, "snd_mixer_selem_has_playback_volume"); auto gpr = (f_range)dlsym(lib, "snd_mixer_selem_get_playback_volume_range");
    auto gpv = (f_getvol)dlsym(lib, "snd_mixer_selem_get_playback_volume");
    auto ise = (f_has)dlsym(lib, "snd_mixer_selem_is_enumerated"); auto gei = (f_enum_item)dlsym(lib, "snd_mixer_selem_get_enum_item");
    auto gen = (f_enum_name)dlsym(lib, "snd_mixer_selem_get_enum_item_name"); auto gni = (f_enum_items)dlsym(lib, "snd_mixer_selem_get_enum_items");
    if (!o || !at || !rg || !ld || !first) { logf("mixer: API missing"); return; }
    void* mx = nullptr;
    if (o(&mx, 0) < 0 || at(mx, "hw:0") < 0 || rg(mx, nullptr, nullptr) < 0 || ld(mx) < 0) { logf("mixer: cannot open hw:0"); return; }
    int n = 0;
    for (void* el = first(mx); el; el = next(el), n++) {
        std::string line = std::string("mixer: '") + name(el) + "'";
        char t[160];
        if (hcs(el)) { int v = 0; gcs(el, 0, &v); snprintf(t, sizeof t, "  capture switch %d", v); line += t; }
        if (hcv(el)) { long a = 0, b = 0, v = 0; gcr(el, &a, &b); gcv(el, 0, &v); snprintf(t, sizeof t, "  capture vol %ld (%ld..%ld)", v, a, b); line += t; }
        if (hps(el)) { int v = 0; gps(el, 0, &v); snprintf(t, sizeof t, "  playback switch %d", v); line += t; }
        if (hpv(el)) { long a = 0, b = 0, v = 0; gpr(el, &a, &b); gpv(el, 0, &v); snprintf(t, sizeof t, "  playback vol %ld (%ld..%ld)", v, a, b); line += t; }
        if (ise(el)) {
            unsigned it = 0; gei(el, 0, &it); char nm[64] = ""; gen(el, it, sizeof nm, nm);
            snprintf(t, sizeof t, "  = '%s' of", nm); line += t;
            for (int k = 0; k < gni(el); k++) { gen(el, k, sizeof nm, nm); line += std::string(" '") + nm + "'"; }
        }
        logf("%s", line.c_str());
    }
    logf("mixer: %d controls", n);
}

static void audio_thread() {
    cpu_set_t cs; CPU_ZERO(&cs); CPU_SET(7, &cs);           // a big A76 core of its own
    pthread_setaffinity_np(pthread_self(), sizeof cs, &cs);
    sched_param sp{}; sp.sched_priority = 20;
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp)) logf("audio: no realtime priority");
    void* lib = dlopen("libasound.so.2", RTLD_NOW);
    if (!lib) { logf("audio: no libasound"); return; }
    auto p_open = (pcm_open_t)dlsym(lib, "snd_pcm_open");
    auto p_set = (pcm_set_params_t)dlsym(lib, "snd_pcm_set_params");
    auto p_write = (pcm_writei_t)dlsym(lib, "snd_pcm_writei");
    auto p_recover = (pcm_recover_t)dlsym(lib, "snd_pcm_recover");
    auto p_close = (pcm_close_t)dlsym(lib, "snd_pcm_close");
    auto p_err = (strerror_t)dlsym(lib, "snd_strerror");
    dump_mixer(lib);
    void* pcm = nullptr;
    int e = p_open(&pcm, "hw:0,0", 0, 0);
    if (e < 0) { logf("audio: open failed: %s", p_err(e)); return; }
    e = p_set(pcm, 10 /*S32_LE*/, 3 /*RW_INTERLEAVED*/, 2, SR, 1, 8707);
    if (e < 0) { logf("audio: params failed: %s", p_err(e)); p_close(pcm); return; }
    // The inputs, for sampling: same codec, same format. Build 2 let the capture read pace the
    // loop, and when the input had nothing to give the machine sat waiting for ALSA's timeout -
    // the minutes-long boot. Now the output paces everything and the input is read without
    // waiting: whatever has arrived goes to the EPS, and an empty read just means no input yet.
    auto p_read = (pcm_readi_t)dlsym(lib, "snd_pcm_readi");
    auto p_start = (int (*)(void*))dlsym(lib, "snd_pcm_start");
    void* cap = nullptr;
    e = p_open(&cap, "hw:0,0", 1 /*capture*/, 1 /*SND_PCM_NONBLOCK*/);
    if (e < 0) { logf("audio: no input: %s", p_err(e)); cap = nullptr; }
    else if ((e = p_set(cap, 10, 3, 2, SR, 1, 8707)) < 0) { logf("audio: input params: %s", p_err(e)); p_close(cap); cap = nullptr; }
    int32_t buf[BLOCK * 2], ibuf[BLOCK * 2];
    float fin[BLOCK * 2];
    memset(buf, 0, sizeof buf);
    for (int i = 0; i < 2; i++) p_write(pcm, buf, BLOCK);      // a little silence first, so the output is running
    if (cap) { e = p_start(cap); logf("audio: input start %s", e < 0 ? p_err(e) : "ok"); }
    logf(cap ? "audio: running, inputs open" : "audio: running, no inputs");
    while (g_run) {
        const float* in = nullptr; int got = 0;
        if (cap) {
            long r = p_read(cap, ibuf, BLOCK);
            if (r == -11 /*EAGAIN*/) g_in_empty++;
            else if (r < 0) { g_in_xruns++; p_recover(cap, (int)r, 1); p_start(cap); }
            else if (r > 0) {
                got = (int)r;
                for (int i = 0; i < got * 2; i++) fin[i] = ibuf[i] / 2147483648.0f;
                for (int i = 0; i < got * 2; i++) { float a = std::fabs(fin[i]); if (a > g_in_raw_peak) g_in_raw_peak = a; }
                in = fin; g_in_frames += got;
            }
        }
        g_eng.process(buf, BLOCK, in, got);
        long w = p_write(pcm, buf, BLOCK);
        if (w < 0) { g_xruns++; p_recover(pcm, (int)w, 1); }
    }
    if (cap) p_close(cap);
    p_close(pcm);
}
int main() {
    if (const char* d = getenv("K2_DIR")) g_dir = d;
    g_t0 = now_s();
    open_log();
    logf("K_2_K " VERSION " starting");
    { FILE* f = fopen((g_dir + "/rotation.txt").c_str(), "r"); int v = g_rot; if (f) { if (fscanf(f, "%d", &v) != 1) v = g_rot; fclose(f); }
      g_rot = (v == 90 || v == 270 || v == 1 || v == 2) ? v : g_rot; }
    if (!load_skin(g_dir + "/Factory/fonts.bin")) logf("fonts.bin missing");
    if (!load_skin(g_dir + "/Factory/skin.bin") || !g_img.count("bg")) logf("skin.bin missing");
    if (!drm_init()) logf("no screen");

    for (int i = 0; i < 16 && g_touch < 0; i++) {        // the touchscreen, by name ("...Touchscreen")
        char p[40]; snprintf(p, sizeof p, "/dev/input/event%d", i);
        int fd = open(p, O_RDONLY | O_NONBLOCK | O_CLOEXEC); if (fd < 0) continue;
        char nm[128] = ""; ioctl(fd, EVIOCGNAME(sizeof nm), nm);
        if (strstr(nm, "ouch")) { g_touch = fd; logf("touch: %s '%s'", p, nm); } else close(fd);
    }
    if (g_touch >= 0) {
        ioctl(g_touch, EVIOCGABS(ABS_MT_POSITION_X), &g_ax); ioctl(g_touch, EVIOCGABS(ABS_MT_POSITION_Y), &g_ay);
        g_swap = (g_ax.maximum - g_ax.minimum) > (g_ay.maximum - g_ay.minimum);
    }
    g_midi = open_surface();
    logf("touch %d  surface %d", g_touch, g_midi);
    g_ui.surface_start();

    std::thread worker([] { while (g_run) { g_eng.serve(); usleep(500); } });
    std::thread loader([] { g_eng.boot(); });
    std::thread audio(audio_thread);

    struct Slot { int id = -1, x = 0, y = 0; bool was = false; } slots[10];
    int slot = 0;
    double last_frame = 0, last_stat = now_s();
    g_ui.render(true); present();
    while (!g_ui.quit) {
        pollfd pf[2]; int np = 0;
        if (g_touch >= 0) pf[np++] = {g_touch, POLLIN, 0};
        if (g_midi >= 0) pf[np++] = {g_midi, POLLIN, 0};
        poll(pf, np, 4);                    // short, so MIDI from the jacks keeps good timing
        ext_pump();

        input_event ev[64]; ssize_t r;
        while (g_touch >= 0 && (r = read(g_touch, ev, sizeof ev)) > 0) {
            for (size_t k = 0; k < r / sizeof(input_event); k++) {
                const input_event& e = ev[k];
                if (e.type == EV_ABS) {
                    if (e.code == ABS_MT_SLOT) slot = std::max(0, std::min(9, e.value));
                    else if (e.code == ABS_MT_TRACKING_ID) slots[slot].id = e.value;
                    else if (e.code == ABS_MT_POSITION_X) slots[slot].x = e.value;
                    else if (e.code == ABS_MT_POSITION_Y) slots[slot].y = e.value;
                } else if (e.type == EV_SYN && e.code == SYN_REPORT) {
                    for (int s = 0; s < 10; s++) {
                        bool on = slots[s].id >= 0;
                        if (on && !slots[s].was) { int cx, cy; touch_to_canvas(slots[s].x, slots[s].y, cx, cy); g_ui.touch_down(s, cx, cy); }
                        if (!on && slots[s].was) g_ui.touch_up(s);
                        slots[s].was = on;
                    }
                }
            }
        }
        uint8_t in[256];
        while (g_midi >= 0 && (r = read(g_midi, in, sizeof in)) > 0) for (ssize_t k = 0; k < r; k++) g_mp.feed(in[k]);

        g_ui.tick();
        if (now_s() - last_frame > 1.0 / 30) {
            if (g_ui.render(false)) present();
            last_frame = now_s();
        }
        if (now_s() - last_stat > 10) {
            last_stat = now_s();
            logf("STAT load %.0f%%  worst block %d us of 2902  late %d  xruns %d  input peak %.4f empty %d xruns %d  status %s", g_eng.load * 100, (int)g_eng.peak_us, (int)g_eng.late, (int)g_xruns, (float)g_in_raw_peak, (int)g_in_empty, (int)g_in_xruns, g_eng.get_status().c_str()); g_in_raw_peak = 0;
            g_eng.peak_us = 0;
        }
    }
    logf("quit: MAIN held");
    g_run = false;
    audio.join(); worker.join(); loader.join();
    { char c[16]; const int n = snprintf(c, sizeof c, "%.0f\n", (double)g_eng.shown_bpm); write_file(g_dir + "/tempo.txt", (const uint8_t*)c, (size_t)n); }
    if (g_eng.booted) { g_eng.keep_samples(); auto r = g_eng.ram_out(); logf("memory saved: %s", write_file(g_dir + "/memory.bin", r.data(), r.size()) ? "ok" : "FAILED"); }
    g_eng.close_disks();
    g_ui.surface_stop();
    usleep(100000);
    if (g_log) fclose(g_log);
    return 0;
}

#else
static void surface_send(const uint8_t*, size_t) {}
struct Act { double t; std::string what; std::vector<std::string> a; };
int main(int argc, char** argv) {
    if (argc < 4) return 1;
    g_dir = argv[1]; const std::string outdir = argv[3]; std::vector<Act> all;
    FILE* f = fopen(argv[2], "r"); char line[256];
    while (f && fgets(line, sizeof line, f)) { char* k = strtok(line, " \t\n"); if (!k || *k == '#') continue; Act a; a.t = atof(k); a.what = strtok(nullptr, " \t\n"); while ((k = strtok(nullptr, " \t\n"))) a.a.push_back(k); all.push_back(a);
        const double h = a.what == "touch" ? .1 : a.what == "pad" ? .4 : 0; if (h > 0) { Act u = a; u.t += a.a.size() > 2 ? atof(a.a[2].c_str()) : h; u.what = "un" + a.what; all.push_back(u); } }
    std::stable_sort(all.begin(), all.end(), [](const Act& x, const Act& y) { return x.t < y.t; });
    open_log(); if (!load_skin(g_dir + "/Factory/fonts.bin")) return 2;
    load_skin(g_dir + "/Factory/skin.bin");
    g_eng.boot(); FILE* wav = fopen((outdir + "/sim.s16").c_str(), "wb"); size_t next = 0; bool done = false; int32_t buf[BLOCK * 2];
    while (!done) {
        while (next < all.size() && all[next].t <= now_s()) { Act& a = all[next++]; auto I = [&](size_t i) { return (int)strtol(a.a[i].c_str(), nullptr, 0); };
            if (a.what == "touch") g_ui.touch_down(0, I(0), I(1)); else if (a.what == "untouch") g_ui.touch_up(0);
            else if (a.what == "pad") { g_mp.feed(0x99); g_mp.feed(PAD_NOTES[I(0) - 1]); g_mp.feed((uint8_t)I(1)); }
            else if (a.what == "unpad") { g_mp.feed(0x89); g_mp.feed(PAD_NOTES[I(0) - 1]); g_mp.feed(0); }
            else if (a.what == "cc") { g_mp.feed(0xB0); g_mp.feed((uint8_t)I(0)); g_mp.feed((uint8_t)(I(1) & 127)); }
            else if (a.what == "snap") { g_ui.render(true); FILE* q = fopen((outdir + "/" + a.a[0] + ".ppm").c_str(), "wb"); fprintf(q, "P6 %d %d 255\n", CW, CH); for (int i = 0; i < CW * CH; i++) { uint8_t c[3] = {(uint8_t)(g_canvas[i] >> 16), (uint8_t)(g_canvas[i] >> 8), (uint8_t)g_canvas[i]}; fwrite(c, 1, 3, q); } fclose(q); }
            else if (a.what == "ext") { std::vector<uint8_t> v; for (auto& h : a.a) v.push_back((uint8_t)strtol(h.c_str(), nullptr, 16)); g_eng.bytes(0, v.data(), (int)v.size()); }
            else if (a.what == "note") { g_mp.feed(I(1) ? 0x90 : 0x80); g_mp.feed((uint8_t)strtol(a.a[0].c_str(), nullptr, 16)); g_mp.feed((uint8_t)I(1)); }   // a button, by its hex number
            else if (a.what == "end") done = true; }
        for (int i = 0; i < 4; i++) g_eng.serve();
        float fin[BLOCK * 2]; for (int i = 0; i < BLOCK; i++) { const double t = (g_sim_samples + i) / (double)SR; fin[2 * i] = (float)(0.4 * std::sin(2 * M_PI * 440 * t)); fin[2 * i + 1] = (float)(0.2 * std::sin(2 * M_PI * 1000 * t)); }   // the jacks: 440 Hz left, 1 kHz right at half the level
        g_eng.process(buf, BLOCK, fin, BLOCK); int16_t s[BLOCK * 2]; for (int i = 0; i < BLOCK * 2; i++) s[i] = (int16_t)(buf[i] >> 16); fwrite(s, 2, BLOCK * 2, wav);
        g_sim_samples += BLOCK; g_ui.tick(); if (next >= all.size()) done = true;
    }
    fclose(wav); g_eng.keep_samples(); auto r = g_eng.ram_out(); write_file(g_dir + "/memory.bin", r.data(), r.size()); logf("load %.2f late %d", (float)g_eng.load, (int)g_eng.late); g_eng.close_disks(); return 0;
}
#endif
