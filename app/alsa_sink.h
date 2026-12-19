// ALSA-Ausgabe direkt ueber die Kernel-ioctls (kein alsa-lib, damit statisch linkbar).
// Schreibt PCM, meldet die Abspielzeit fuer die Synchronisation und regelt die Lautstaerke.
#pragma once
#include "sendspin/player_role.h"

#include <fcntl.h>
#include <sound/asound.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <functional>
#include <span>
#include <thread>
#include <vector>

namespace sendspin {

class AlsaSink {
public:
    std::function<void(uint32_t frames, int64_t timestamp)> on_frames_played;

    ~AlsaSink() { close_dev(); }

    size_t write(std::span<const uint8_t> pcm, const AudioFormat& f, uint32_t timeout_ms) {
        if (f.bits_per_sample != 16 || f.channels != 2) return 0;
        if ((fd_ < 0 || f.sample_rate != rate_) && !open_dev(f.sample_rate)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(timeout_ms));
            return 0;
        }
        if (drop_.exchange(false)) {
            ioctl(fd_, SNDRV_PCM_IOCTL_DROP);
            ioctl(fd_, SNDRV_PCM_IOCTL_PREPARE);
        }
        const size_t frames = pcm.size() / 4;
        const int32_t gain = muted_ ? 0 : gain_.load();
        buf_.resize(frames * 2);
        const auto* in = reinterpret_cast<const int16_t*>(pcm.data());
        for (size_t i = 0; i < frames * 2; i++) buf_[i] = static_cast<int16_t>((in[i] * gain) >> 15);
        size_t done = 0;
        while (done < frames) {
            snd_xferi x{};
            x.buf = buf_.data() + done * 2;
            x.frames = frames - done;
            if (ioctl(fd_, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &x) < 0) {
                if (errno == EPIPE) {
                    underruns_++;
                    fprintf(stderr, "ALSA underrun #%u\n", underruns_);
                    ioctl(fd_, SNDRV_PCM_IOCTL_PREPARE);
                    continue;
                }
                perror("ALSA write");
                close_dev();
                break;
            }
            done += x.result;
        }
        if (done > 0 && on_frames_played) {
            snd_pcm_sframes_t delay = 0;
            if (ioctl(fd_, SNDRV_PCM_IOCTL_DELAY, &delay) < 0) delay = 0;
            timespec ts{};
            clock_gettime(CLOCK_MONOTONIC, &ts);  // wie platform_time_us()
            const int64_t now = int64_t(ts.tv_sec) * 1000000 + ts.tv_nsec / 1000;
            on_frames_played(done, now + int64_t(delay) * 1000000 / rate_);
        }
        return done * 4;
    }
    void clear() { drop_ = true; }
    void set_volume(uint8_t v) { gain_ = int32_t(v) * v * 32768 / 10000; }
    void set_muted(bool m) { muted_ = m; }

private:
    static constexpr unsigned PERIOD = 256, PERIODS = 48;  // 256 ms: ueberbrueckt Aussetzer des langsamen Prozessors

    void close_dev() {
        if (fd_ >= 0) close(fd_);
        fd_ = -1;
    }
    static void set_int(snd_pcm_hw_params& p, int par, unsigned v) {
        snd_interval& i = p.intervals[par - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL];
        i.min = i.max = v;
        i.integer = 1;
    }
    static void set_mask(snd_pcm_hw_params& p, int par, unsigned v) {
        snd_mask& m = p.masks[par - SNDRV_PCM_HW_PARAM_FIRST_MASK];
        std::memset(&m, 0, sizeof(m));
        m.bits[v >> 5] = 1u << (v & 31);
    }
    bool open_dev(uint32_t rate) {
        close_dev();
        fd_ = open("/dev/snd/pcmC0D0p", O_RDWR | O_NONBLOCK);
        if (fd_ < 0) { perror("ALSA open"); return false; }
        fcntl(fd_, F_SETFL, fcntl(fd_, F_GETFL) & ~O_NONBLOCK);
        snd_pcm_hw_params p{};
        for (auto& m : p.masks) std::memset(&m, 0xff, sizeof(m));
        for (auto& i : p.intervals) i.max = ~0u;
        p.rmask = ~0u;
        p.info = ~0u;
        set_mask(p, SNDRV_PCM_HW_PARAM_ACCESS, SNDRV_PCM_ACCESS_RW_INTERLEAVED);
        set_mask(p, SNDRV_PCM_HW_PARAM_FORMAT, SNDRV_PCM_FORMAT_S16_LE);
        set_mask(p, SNDRV_PCM_HW_PARAM_SUBFORMAT, SNDRV_PCM_SUBFORMAT_STD);
        set_int(p, SNDRV_PCM_HW_PARAM_CHANNELS, 2);
        set_int(p, SNDRV_PCM_HW_PARAM_RATE, rate);
        set_int(p, SNDRV_PCM_HW_PARAM_PERIOD_SIZE, PERIOD);
        set_int(p, SNDRV_PCM_HW_PARAM_PERIODS, PERIODS);
        if (ioctl(fd_, SNDRV_PCM_IOCTL_HW_PARAMS, &p) < 0 || ioctl(fd_, SNDRV_PCM_IOCTL_PREPARE) < 0) {
            perror("ALSA setup");
            close_dev();
            return false;
        }
        rate_ = rate;
        fprintf(stderr, "ALSA: %u Hz, %u x %u frames\n", rate, PERIODS, PERIOD);
        return true;
    }

    int fd_{-1};
    uint32_t rate_{0};
    unsigned underruns_{0};
    std::vector<int16_t> buf_;
    std::atomic<int32_t> gain_{1311};  // 20 %
    std::atomic<bool> muted_{false}, drop_{false};
};

}  // namespace sendspin
