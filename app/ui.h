// Anzeige und Bedienung der Squeezebox Radio: Framebuffer (240x320 RGB565, um 90 Grad
// gedreht eingebaut, sichtbar 320x240 quer) und die Eingabegeraete /dev/input/event0..2.
#pragma once
#define STB_TRUETYPE_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_NO_STDIO
#include "stb_image.h"
#include "stb_truetype.h"

#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>
#include <vector>

namespace radio {

constexpr int W = 320, H = 240, COVER = 132;

inline uint16_t rgb(int r, int g, int b) { return uint16_t((r >> 3) << 11 | (g >> 2) << 5 | b >> 3); }
const uint16_t BG = rgb(12, 14, 18), WHITE = rgb(240, 240, 240), GREY = rgb(150, 155, 165),
               DARK = rgb(45, 50, 60), ACCENT = rgb(0, 190, 180);

struct Track {
    std::string title, artist, album;
};

class Font {
public:
    bool load(const char* path) {
        FILE* f = fopen(path, "rb");
        if (!f) return false;
        fseek(f, 0, SEEK_END);
        data_.resize(ftell(f));
        rewind(f);
        const bool ok = fread(data_.data(), 1, data_.size(), f) == data_.size();
        fclose(f);
        return ok && stbtt_InitFont(&info_, data_.data(), 0);
    }
    stbtt_fontinfo info_{};

private:
    std::vector<unsigned char> data_;
};

class Screen {
public:
    bool open() {
        fd_ = ::open("/dev/fb0", O_RDWR);
        if (fd_ < 0) return false;
        void* m = mmap(nullptr, 240 * 320 * 2, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
        if (m == MAP_FAILED) return false;
        fb_ = static_cast<uint16_t*>(m);
        // Konsolen-Bildschirmschoner abschalten (er sieht die Tasten nicht) und Display wecken
        if (FILE* t = fopen("/dev/tty0", "w")) {
            fputs("\033[9;0]\033[?25l", t);  // Schoner und Textcursor aus
            fclose(t);
        }
        ioctl(fd_, FBIOBLANK, FB_BLANK_UNBLANK);
        fb_var_screeninfo v{};
        if (ioctl(fd_, FBIOGET_VSCREENINFO, &v) == 0) {
            v.yoffset = 0;
            ioctl(fd_, FBIOPAN_DISPLAY, &v);
        }
        return regular_.load("/usr/share/jive/fonts/FreeSans.ttf") &&
               bold_.load("/usr/share/jive/fonts/FreeSansBold.ttf");
    }
    void fill(int x, int y, int w, int h, uint16_t c) {
        for (int j = std::max(y, 0); j < std::min(y + h, H); j++)
            for (int i = std::max(x, 0); i < std::min(x + w, W); i++) px_[j * W + i] = c;
    }
    void rect(int x, int y, int w, int h, uint16_t c) {
        fill(x, y, w, 1, c);
        fill(x, y + h - 1, w, 1, c);
        fill(x, y, 1, h, c);
        fill(x + w - 1, y, 1, h, c);
    }
    void image(int x, int y, const std::vector<uint16_t>& img) {
        for (int j = 0; j < COVER; j++) std::memcpy(&px_[(y + j) * W + x], &img[j * COVER], COVER * 2);
    }
    /// Breite einer einzelnen Zeile ohne Umbruch; fuer die bildschirmfuellende Fat-Uhr.
    int text_width(const std::string& s, int size, bool bold) const {
        const stbtt_fontinfo* f = bold ? &bold_.info_ : &regular_.info_;
        const float sc = stbtt_ScaleForPixelHeight(f, float(size));
        int width = 0, advance, left;
        for (int c : decode(s)) {
            stbtt_GetCodepointHMetrics(f, c, &advance, &left);
            width += int(advance * sc + 0.5f);
        }
        return width;
    }
    /// Zeichnet UTF-8-Text mit Umbruch in hoechstens `lines` Zeilen, liefert das neue y.
    int text(const std::string& s, int x, int y, int maxw, int lines, int size, bool bold,
             uint16_t color, bool center = false) {
        const stbtt_fontinfo* f = bold ? &bold_.info_ : &regular_.info_;
        const float sc = stbtt_ScaleForPixelHeight(f, float(size));
        int asc, desc, gap;
        stbtt_GetFontVMetrics(f, &asc, &desc, &gap);
        std::vector<int> cp = decode(s);
        size_t pos = 0;
        auto adv = [&](int c) {
            int a, l;
            stbtt_GetCodepointHMetrics(f, c, &a, &l);
            return int(a * sc + 0.5f);
        };
        for (int line = 0; line < lines && pos < cp.size(); line++) {
            size_t end = pos, space = 0;
            int width = 0;
            while (end < cp.size() && width + adv(cp[end]) <= maxw) {
                if (cp[end] == ' ') space = end;
                width += adv(cp[end++]);
            }
            std::vector<int> part;
            if (end < cp.size() && line == lines - 1) {  // abschneiden
                part.assign(cp.begin() + pos, cp.begin() + (end > pos + 2 ? end - 2 : end));
                part.push_back(0x2026);
                pos = cp.size();
            } else {
                const size_t cut = (end < cp.size() && space > pos) ? space : std::max(end, pos + 1);
                part.assign(cp.begin() + pos, cp.begin() + cut);
                pos = cut;
                while (pos < cp.size() && cp[pos] == ' ') pos++;
            }
            int total = 0;
            for (int c : part) total += adv(c);
            int cx = center ? x + (maxw - total) / 2 : x;
            const int base = y + int(asc * sc);
            for (int c : part) {
                int w, h, ox, oy;
                unsigned char* g = stbtt_GetCodepointBitmap(f, 0, sc, c, &w, &h, &ox, &oy);
                for (int j = 0; g && j < h; j++)
                    for (int i = 0; i < w; i++) blend(cx + ox + i, base + oy + j, color, g[j * w + i]);
                if (g) stbtt_FreeBitmap(g, nullptr);
                cx += adv(c);
            }
            y += size + 2;
        }
        return y;
    }
    /// Eine Zeile ohne Umbruch oder Ellipse zeichnen; bei center bezieht sich x auf die Bildschirmmitte.
    void text_line(const std::string& s, int x, int y, int size, bool bold, uint16_t color, bool center = false) {
        const stbtt_fontinfo* f = bold ? &bold_.info_ : &regular_.info_;
        const float sc = stbtt_ScaleForPixelHeight(f, float(size));
        int asc, desc, gap;
        stbtt_GetFontVMetrics(f, &asc, &desc, &gap);
        int cx = x - (center ? text_width(s, size, bold) / 2 : 0);
        const int base = y + int(asc * sc);
        for (int c : decode(s)) {
            int advance, left, w, h, ox, oy;
            stbtt_GetCodepointHMetrics(f, c, &advance, &left);
            unsigned char* g = stbtt_GetCodepointBitmap(f, 0, sc, c, &w, &h, &ox, &oy);
            for (int j = 0; g && j < h; j++)
                for (int i = 0; i < w; i++) blend(cx + ox + i, base + oy + j, color, g[j * w + i]);
            if (g) stbtt_FreeBitmap(g, nullptr);
            cx += int(advance * sc + 0.5f);
        }
    }
    std::vector<uint16_t> save() const { return px_; }
    void restore(const std::vector<uint16_t>& s) { px_ = s; }
    void flush() {  // quer -> gedrehter Framebuffer: fbx = y, fby = 319 - x
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) fb_[(W - 1 - x) * 240 + y] = px_[y * W + x];
    }

private:
    static std::vector<int> decode(const std::string& s) {
        std::vector<int> out;
        for (size_t i = 0; i < s.size();) {
            const unsigned char c = s[i];
            const int n = c < 0x80 ? 1 : c >> 5 == 6 ? 2 : c >> 4 == 14 ? 3 : 4;
            int v = n == 1 ? c : c & (0x7f >> n);
            for (int k = 1; k < n && i + k < s.size(); k++) v = v << 6 | (s[i + k] & 0x3f);
            out.push_back(v);
            i += n;
        }
        return out;
    }
    void blend(int x, int y, uint16_t c, int a) {
        if (a == 0 || x < 0 || y < 0 || x >= W || y >= H) return;
        uint16_t& d = px_[y * W + x];
        const int r = ((c >> 11) * a + (d >> 11) * (255 - a)) / 255;
        const int g = (((c >> 5) & 63) * a + ((d >> 5) & 63) * (255 - a)) / 255;
        const int b = ((c & 31) * a + (d & 31) * (255 - a)) / 255;
        d = uint16_t(r << 11 | g << 5 | b);
    }
    int fd_{-1};
    uint16_t* fb_{nullptr};
    std::vector<uint16_t> px_ = std::vector<uint16_t>(W * H, 0);
    Font regular_, bold_;
};

/// Cover aus dem JPEG auf COVER x COVER verkleinern (laeuft im Artwork-Thread).
class Cover {
public:
    void decode(const uint8_t* data, size_t len) {
        int w, h, n;
        unsigned char* p = stbi_load_from_memory(data, int(len), &w, &h, &n, 3);
        std::vector<uint16_t> img;
        if (p) {
            img.resize(COVER * COVER);
            for (int y = 0; y < COVER; y++)
                for (int x = 0; x < COVER; x++) {
                    const unsigned char* s = p + 3 * ((y * h / COVER) * w + x * w / COVER);
                    img[y * COVER + x] = rgb(s[0], s[1], s[2]);
                }
            stbi_image_free(p);
        }
        std::lock_guard<std::mutex> l(m_);
        img_ = std::move(img);
        changed_ = true;
    }
    void clear() {
        std::lock_guard<std::mutex> l(m_);
        img_.clear();
        changed_ = true;
    }
    bool take(std::vector<uint16_t>& out) {
        std::lock_guard<std::mutex> l(m_);
        if (!changed_) return false;
        changed_ = false;
        out = img_;
        return true;
    }

private:
    std::mutex m_;
    std::vector<uint16_t> img_;
    bool changed_{false};
};

/// Helligkeit folgt dem Lichtsensor, in kleinen Schritten (alle 200 ms aufrufen).
/// Der Sensor (msp430, /sys/bus/i2c/devices/1-0010/ambient) ist invertiert und logarithmisch:
/// stockdunkel liefert 100000, relativ dunkler Raum einige Tausend, normales Zimmerlicht
/// um 120, helles Zimmer um 24 (am Radio .58 gemessen). Die Kennlinie bildet deshalb
/// log10(100000/ambient) auf 10..255 ab, mit Gamma 2, damit es bei Dunkelheit wirklich
/// dunkel bleibt. Bei fixed > 0 gilt stattdessen der feste Prozentwert (Menue/Home Assistant).
class Backlight {
public:
    bool trace{false};  // Diagnose: Sensorwert und Zielhelligkeit loggen (aus /etc/sendspin-log)
    bool is_off() const { return now_ == 0; }
    int percent() const { return now_ < 0 ? 0 : (now_ * 100 + 127) / 255; }
    void step(bool off, int fixed = 0) {
        if (off) {
            if (now_ != 0) set(now_ = 0);
            return;
        }
        if (fixed > 0) {
            const int v = fixed * 255 / 100;
            if (now_ != v) set(now_ = v);
            return;
        }
        int ambient = 0;
        FILE* f = fopen("/sys/bus/i2c/devices/1-0010/ambient", "r");
        if (!f) return;
        const bool ok = fscanf(f, "%d", &ambient) == 1;
        fclose(f);
        if (!ok || ambient <= 0) return;
        smooth_ = smooth_ < 0 ? ambient : (smooth_ * 7 + ambient) / 8;
        // log10(100000/ambient): 0 = stockdunkel, ~2.9 = Zimmerlicht, ~3.6 = hell;
        // 3.7 entspricht ambient 20 und darueber bleibt es volle Helligkeit.
        const float l = std::log10(100000.0f / smooth_);
        const float t = std::clamp(l / 3.7f, 0.0f, 1.0f);
        const int target = 10 + int(245 * t * t + 0.5f);  // Gamma 2: dunkler Bereich bleibt flach
        if (trace) fprintf(stderr, "LIGHT ambient=%d smooth=%d target=%d now=%d\n", ambient, smooth_, target, now_);
        if (now_ < 0) now_ = target;
        if (target == now_) return;
        now_ = now_ == 0 ? target : now_ + std::clamp(target - now_, -4, 4);
        set(now_);
    }

private:
    static void set(int v) {
        if (FILE* b = fopen("/sys/class/backlight/mxc_lcdc_bl.0/brightness", "w")) {
            fprintf(b, "%d", v);
            fclose(b);
        }
    }
    int smooth_{-1}, now_{-1};
};

// Ereignisformat des 32-Bit-Kernels (16 Byte). struct input_event aus den Headern
// hat mit 64-Bit-time_t 24 Byte und passt hier nicht.
struct KernelEvent {
    uint32_t sec, usec;
    uint16_t type, code;
    int32_t value;
};
static_assert(sizeof(KernelEvent) == 16);

class Keys {
public:
    Keys() {
        const char* dev[] = {"/dev/input/event0", "/dev/input/event1", "/dev/input/event2"};
        for (int i = 0; i < 3; i++) {
            fd_[i] = ::open(dev[i], O_RDONLY | O_NONBLOCK);
            if (fd_[i] >= 0) ioctl(fd_[i], EVIOCGRAB, 1);
        }
    }
    template <typename F>
    void poll(F&& handle) {
        for (int i = 0; i < 3; i++) {
            KernelEvent e{};
            while (fd_[i] >= 0 && read(fd_[i], &e, sizeof(e)) == sizeof(e))
                if (e.type == EV_KEY || e.type == EV_REL) handle(i, int(e.type), int(e.code), int(e.value));
        }
    }

private:
    int fd_[3];
};

}  // namespace radio
