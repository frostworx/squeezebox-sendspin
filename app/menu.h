// Menue (Haus-Taste): Netzwerk, WLAN wählen, Helligkeit, Info, Neustart, Originaloberflaeche.
// Grosses Rad = waehlen, druecken = bestaetigen, Pfeil links = zurueck.
#pragma once
#include "i18n.h"
#include "ui.h"

#include <arpa/inet.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

#include <sstream>

namespace radio {

/// Programm ohne Shell starten (SSID/Passwort koennen beliebige Zeichen enthalten).
inline std::string run(std::vector<std::string> args) {
    int p[2];
    if (pipe(p) != 0) return "";
    const pid_t pid = fork();
    if (pid == 0) {
        dup2(p[1], 1);
        close(p[0]);
        std::vector<char*> a;
        for (auto& s : args) a.push_back(s.data());
        a.push_back(nullptr);
        execvp(a[0], a.data());
        _exit(127);
    }
    close(p[1]);
    std::string out;
    char buf[512];
    for (ssize_t n; (n = read(p[0], buf, sizeof(buf))) > 0;) out.append(buf, n);
    close(p[0]);
    if (pid > 0) waitpid(pid, nullptr, 0);
    return out;
}
inline std::string wpa(std::vector<std::string> args) {
    args.insert(args.begin(), {"wpa_cli", "-ieth1"});
    std::string r = run(args);
    while (!r.empty() && r.back() == '\n') r.pop_back();
    return r;
}
inline std::string ip_of(const char* ifname) {
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    ifreq r{};
    strncpy(r.ifr_name, ifname, IFNAMSIZ - 1);
    std::string out = "-";
    if (ioctl(s, SIOCGIFADDR, &r) == 0)
        out = inet_ntoa(reinterpret_cast<sockaddr_in*>(&r.ifr_addr)->sin_addr);
    close(s);
    return out;
}

struct Battery {
    int percent{-1};  // -1 = kein Akku
    bool charging{false}, on_ac{true};
    static int num(const char* name) {
        const std::string path = std::string("/sys/bus/i2c/devices/1-0010/") + name;
        int v = -1;
        if (FILE* f = fopen(path.c_str(), "r")) {
            if (fscanf(f, "%d", &v) != 1) v = -1;
            fclose(f);
        }
        return v;
    }
    // charger_state wie in der Originaloberflaeche: 1 kein Akku, 2 voll, 3 Akkubetrieb, 35 fast leer, 8 laedt
    void read() {
        const int s = num("charger_state"), c = num("battery_charge"), cap = num("battery_capacity");
        charging = s > 0 && (s & 8);
        on_ac = s != 3 && s != 35;
        percent = (s == 1 || s < 0 || cap <= 0) ? -1 : std::clamp(c * 100 / cap, 0, 100);
        if (s == 2) percent = 100;
    }
};

inline void draw_battery(Screen& sc, const Battery& b, int x, int y) {
    if (b.percent < 0) return;
    const uint16_t col = b.charging ? ACCENT : b.percent < 15 ? rgb(230, 60, 50) : GREY;
    sc.fill(x, y, 24, 12, col);
    sc.fill(x + 24, y + 3, 2, 6, col);
    sc.fill(x + 2, y + 2, 20, 8, BG);
    sc.fill(x + 3, y + 3, 18 * b.percent / 100, 6, col);
    sc.text(std::to_string(b.percent) + " %", x - 46, y - 3, 44, 1, 16, false, GREY);
}

/// Netz-Symbol: Kabel (Stecker) oder WLAN-Balken.
struct Link {
    int bars{0};  // -1 = Kabel, 0 = nichts, 1..4 = WLAN
    void read() {
        int carrier = 0;
        if (FILE* f = fopen("/sys/class/net/eth0/carrier", "r")) {
            if (fscanf(f, "%d", &carrier) != 1) carrier = 0;
            fclose(f);
        }
        if (carrier == 1 && ip_of("eth0") != "-") {
            bars = -1;
            return;
        }
        bars = 0;
        if (ip_of("eth1") == "-") return;
        if (FILE* f = fopen("/proc/net/wireless", "r")) {
            char line[200];
            while (fgets(line, sizeof(line), f)) {
                unsigned status;
                float quality, level;
                if (sscanf(line, " eth1: %x %f %f", &status, &quality, &level) == 3) {
                    const int dbm = level > 0 ? int(level) - 256 : int(level);
                    bars = dbm > -55 ? 4 : dbm > -65 ? 3 : dbm > -75 ? 2 : 1;
                }
            }
            fclose(f);
        }
    }
};

inline void draw_link(Screen& sc, const Link& l, int x, int y) {
    if (l.bars < 0) {  // Netzwerkstecker
        sc.fill(x + 6, y, 6, 4, GREY);
        sc.fill(x + 8, y + 4, 2, 3, GREY);
        sc.fill(x + 2, y + 6, 14, 2, GREY);
        for (int i = 0; i < 2; i++) {
            sc.fill(x + 2 + i * 12, y + 7, 2, 2, GREY);
            sc.fill(x + i * 12, y + 9, 6, 4, GREY);
        }
        return;
    }
    for (int i = 0; i < 4; i++)
        sc.fill(x + i * 5, y + 9 - i * 3, 3, 3 + i * 3, i < l.bars ? GREY : DARK);
}

/// Symbole fuer Zufall und Wiederholen, je 18 x 14 Pixel.
inline void draw_modes(Screen& sc, bool shuffle, bool repeat, bool one, int x, int y) {
    static const char* const SHUFFLE[14] = {
        "..................", ".............##...", ".............###..", "###.....##########",
        "####...###########", "...##.##.....###..", "....###......##...", "....###......##...",
        "...##.##.....###..", "####...###########", "###.....##########", ".............###..",
        ".............##...", ".................."};
    static const char* const REPEAT[14] = {
        "............#.....", "............##....", "...##############.", "..###############.",
        ".##.........##....", ".##.........#..##.", ".##............##.", ".##............##.",
        ".##..#.........##.", "....##.........##.", ".###############..", ".##############...",
        "....##............", ".....#............"};
    auto icon = [&](const char* const* rows, int px) {
        for (int r = 0; r < 14; r++)
            for (int c = 0; c < 18; c++)
                if (rows[r][c] == '#') sc.fill(px + c, y + r, 1, 1, ACCENT);
    };
    if (shuffle) icon(SHUFFLE, repeat ? x - 28 : x);
    if (repeat) {
        icon(REPEAT, x);
        if (one) sc.text("1", x + 19, y - 1, 9, 1, 14, true, ACCENT);
    }
}

class Menu {
public:
    int brightness{0};  // 0 = automatisch, sonst Prozent
    int off_minutes{0};  // Display aus nach so vielen Minuten ohne Wiedergabe, 0 = nie
    int clock_theme{0};  // 0 = klassisch, 1 = kompakt, 2 = Fokus, 3 = Fat
    bool clock_color_default{true};  // Standard = weisse Uhr/tuerkise Akzente, sonst freie RGB-Farbe
    int clock_rgb[3]{240, 240, 240};  // RGB888; aktiv sobald clock_color_default == false
    static constexpr int OFF_MINUTES[5] = {0, 1, 5, 15, 60};
    static constexpr int CLOCK_THEMES = 4;
    static constexpr int COLOR_STEPS = 32;
    static int color_from_step(int step) {
        return std::clamp(step, 0, COLOR_STEPS - 1) * 255 / (COLOR_STEPS - 1);
    }
    static int color_step(int value) {
        return std::clamp((std::clamp(value, 0, 255) * (COLOR_STEPS - 1) + 127) / 255, 0, COLOR_STEPS - 1);
    }
    uint16_t clock_accent() const { return clock_color_default ? ACCENT : rgb(clock_rgb[0], clock_rgb[1], clock_rgb[2]); }
    uint16_t clock_foreground() const { return clock_color_default ? WHITE : clock_accent(); }
    static const char* clock_theme_name(int theme) {
        switch (theme) {
            case 1: return tr(T::THEME_COMPACT);
            case 2: return tr(T::THEME_FOCUS);
            case 3: return tr(T::THEME_FAT);
            default: return tr(T::THEME_CLASSIC);
        }
    }
    bool active() const { return page_ != Page::Off; }
    void open() { go(Page::Main); }
    void close() { page_ = Page::Off; }

    void turn(int dir) {
        const int n = count();
        if (n > 0) sel_ = (sel_ + dir + n) % n;
    }

    void back() {
        if (page_ == Page::Password) {
            if (!pass_.empty()) pass_.pop_back();
            else go(Page::Networks);
        } else {
            go(page_ == Page::Main ? Page::Off : Page::Main);
        }
    }

    void press(int64_t now) {
        switch (page_) {
            case Page::Main:
                if (sel_ == 0) go(Page::Network);
                else if (sel_ == 1) {
                    wpa({"scan"});
                    go(Page::Networks);
                    nets_.clear();
                    wait_until_ = now + 4000;
                    status_ = tr(T::SEARCHING);
                } else if (sel_ == 2) go(Page::Bright);
                else if (sel_ == 3) {
                    go(Page::ScreenOff);
                    for (int i = 0; i < 5; i++)
                        if (OFF_MINUTES[i] == off_minutes) sel_ = i;
                } else if (sel_ == 4) {
                    go(Page::ClockTheme);
                    sel_ = clock_theme;
                } else if (sel_ == 5) {
                    go(Page::ClockColor);
                    sel_ = clock_color_default ? 0 : 1 + color_channel_;
                } else if (sel_ == 6) {
                    go(Page::Language);
                    sel_ = lang;
                } else if (sel_ == 7) go(Page::Info);
                else if (sel_ == 8) go(Page::Reboot);
                else go(Page::Original);
                break;
            case Page::ClockTheme:
                clock_theme = sel_;
                go(Page::Main);
                break;
            case Page::ClockColor:
                if (sel_ == 0) clock_color_default = true;
                else {
                    color_channel_ = sel_ - 1;
                    go(Page::ClockColorChannel);
                    sel_ = color_step(clock_rgb[color_channel_]);
                    return;
                }
                go(Page::Main);
                break;
            case Page::ClockColorChannel:
                clock_rgb[color_channel_] = color_from_step(sel_);
                clock_color_default = false;
                go(Page::Main);
                break;
            case Page::Language:
                set_lang(sel_);
                go(Page::Main);
                break;
            case Page::ScreenOff:
                off_minutes = OFF_MINUTES[sel_];
                go(Page::Main);
                break;
            case Page::Bright:
                brightness = sel_ * 25;
                go(Page::Main);
                break;
            case Page::Reboot:
                if (sel_ == 1) run({"reboot"});
                else go(Page::Main);
                break;
            case Page::Original:
                if (sel_ == 1) {  // rcS.local laesst genau einen Start aus
                    if (FILE* f = fopen("/etc/sendspin-einmal", "w")) fclose(f);
                    run({"reboot"});
                } else go(Page::Main);
                break;
            case Page::Networks:
                if (sel_ < int(nets_.size())) {
                    ssid_ = nets_[sel_];
                    const std::string id = known(ssid_);
                    if (!id.empty()) connect(id, false, now);
                    else {
                        pass_.clear();
                        go(Page::Password);
                    }
                }
                break;
            case Page::Password: {
                const int n = int(chars().size());
                if (sel_ < n) pass_ += chars()[sel_];
                else if (sel_ == n) {  // Verbinden
                    if (pass_.size() < 8) return;
                    const std::string id = wpa({"add_network"});
                    wpa({"set_network", id, "ssid", "\"" + ssid_ + "\""});
                    wpa({"set_network", id, "psk", "\"" + pass_ + "\""});
                    connect(id, true, now);
                } else {
                    if (!pass_.empty()) pass_.pop_back();
                }
                break;
            }
            default: go(Page::Main);
        }
    }

    /// Wartezeiten abarbeiten (Suche, Verbindungsaufbau); true = neu zeichnen.
    bool tick(int64_t now) {
        if (!wait_until_ || now < wait_until_) return false;
        wait_until_ = 0;
        if (page_ == Page::Networks) {
            nets_.clear();
            std::istringstream in(wpa({"scan_results"}));
            std::string line;
            std::getline(in, line);
            while (std::getline(in, line)) {  // bssid freq signal flags ssid
                size_t pos = 0;
                for (int i = 0; i < 4 && pos != std::string::npos; i++) pos = line.find('\t', pos) + 1;
                const std::string s = line.substr(pos);
                if (!s.empty() && std::find(nets_.begin(), nets_.end(), s) == nets_.end()) nets_.push_back(s);
            }
            status_ = nets_.empty() ? tr(T::NO_NETWORKS) : "";
            return true;
        }
        if (page_ == Page::Connecting) {
            const std::string st = wpa({"status"});
            const bool ok = st.find("wpa_state=COMPLETED") != std::string::npos &&
                            st.find("\nssid=" + ssid_ + "\n") != std::string::npos;
            if (!ok && added_) wpa({"remove_network", new_id_});
            wpa({"enable_network", "all"});  // die anderen Netze bleiben nutzbar
            if (ok) wpa({"save_config"});
            else wpa({"reassociate"});
            status_ = ok ? std::string(tr(T::CONNECTED_TO)) + " " + ssid_ : std::string(tr(T::FAILED));
            return true;
        }
        return false;
    }

    void draw(Screen& sc, const Battery& bat, const Link& link, const std::string& name, bool server) {
        sc.fill(0, 0, W, H, BG);
        std::string title = tr(T::SETTINGS);
        std::vector<std::string> rows, info;
        switch (page_) {
            case Page::Main: rows = {tr(T::NETWORK), tr(T::CHOOSE_WLAN), tr(T::BRIGHTNESS), tr(T::SCREEN_OFF),
                                     tr(T::CLOCK_THEME), tr(T::CLOCK_COLOR), tr(T::LANGUAGE), tr(T::INFO),
                                     tr(T::REBOOT), tr(T::ORIGINAL)}; break;
            case Page::ClockTheme:
                title = tr(T::CLOCK_THEME);
                rows = {tr(T::THEME_CLASSIC), tr(T::THEME_COMPACT), tr(T::THEME_FOCUS), tr(T::THEME_FAT)};
                break;
            case Page::ClockColor:
                title = tr(T::CLOCK_COLOR);
                rows = {tr(T::COLOR_DEFAULT), tr(T::COLOR_RED_CHANNEL), tr(T::COLOR_GREEN_CHANNEL),
                        tr(T::COLOR_BLUE_CHANNEL)};
                break;
            case Page::ClockColorChannel:
                title = tr(color_channel_ == 0 ? T::COLOR_RED_CHANNEL : color_channel_ == 1 ? T::COLOR_GREEN_CHANNEL
                                                                                            : T::COLOR_BLUE_CHANNEL);
                for (int index = 0; index < COLOR_STEPS; index++) rows.push_back(std::to_string(color_from_step(index)));
                break;
            case Page::ScreenOff: title = tr(T::SCREEN_OFF); rows = {tr(T::NEVER), "1 min", "5 min", "15 min", "60 min"}; break;
            case Page::Language: title = tr(T::LANGUAGE); rows.assign(LANG_NAME, LANG_NAME + LANGS); break;
            case Page::Bright: title = tr(T::BRIGHTNESS); rows = {tr(T::AUTOMATIC), "25 %", "50 %", "75 %", "100 %"}; break;
            case Page::Reboot: title = tr(T::REBOOT_Q); rows = {tr(T::NO), tr(T::YES)}; break;
            case Page::Original: title = tr(T::ORIGINAL_Q); rows = {tr(T::NO), tr(T::YES_UNTIL_REBOOT)}; break;
            case Page::Network: {
                title = tr(T::NETWORK);
                std::string ssid = "-";
                const std::string st = wpa({"status"});
                const size_t a = st.find("\nssid=");
                if (a != std::string::npos) ssid = st.substr(a + 6, st.find('\n', a + 6) - a - 6);
                info = {"WLAN: " + ssid, std::string(tr(T::WIFI_IP)) + ": " + ip_of("eth1"),
                        std::string(tr(T::WIRED_IP)) + ": " + ip_of("eth0"),
                        std::string("Music Assistant: ") + tr(server ? T::CONNECTED : T::DISCONNECTED)};
                break;
            }
            case Page::Info:
                title = tr(T::INFO);
                info = {"Name: " + name, "Sendspin-Radio 0.6",
                        bat.percent < 0 ? std::string(tr(T::NO_BATTERY))
                                        : std::string(tr(T::BATTERY)) + " " + std::to_string(bat.percent) + " %" +
                                              (bat.charging ? std::string(", ") + tr(T::CHARGING)
                                               : bat.on_ac  ? std::string(", ") + tr(T::MAINS)
                                                            : std::string())};
                break;
            case Page::Networks: title = tr(T::CHOOSE_WLAN); rows = nets_;
                if (!status_.empty()) info = {status_};
                break;
            case Page::Password: title = ssid_; break;
            case Page::Connecting: title = "WLAN";
                info = {wait_until_ ? std::string(tr(T::CONNECTING_TO)) + " " + ssid_ + " ..." : status_};
                break;
            default: break;
        }
        // Ruhiger Kopfbereich mit Trennlinie; Statusicons bleiben rechts oben.
        sc.fill(0, 0, W, 32, rgb(20, 28, 34));
        sc.fill(0, 32, W, 1, rgb(35, 75, 78));
        sc.text(title, 12, 5, 196, 1, 21, true, ACCENT);
        draw_battery(sc, bat, 288, 10);
        draw_link(sc, link, 222, 9);
        int y = 42;
        if (!info.empty()) {  // Informationsseiten als einzelne Karten statt Textblock
            for (auto& s : info) {
                const int lines = s.size() > 38 ? 2 : 1;
                const int h = lines == 2 ? 48 : 32;
                sc.fill(8, y - 4, W - 16, h, rgb(20, 25, 32));
                sc.rect(8, y - 4, W - 16, h, rgb(38, 46, 56));
                y = sc.text(s, 18, y + 2, W - 36, lines, 17, false, WHITE) + 10;
            }
            y += 2;
        }
        if (!rows.empty()) {
            const int visible = std::max(1, std::min(6, (H - 12 - y) / 30));
            const int first = std::max(0, std::min(sel_ - visible + 1, int(rows.size()) - visible));
            for (int i = first; i < int(rows.size()) && i < first + visible; i++, y += 30) {
                const bool selected = i == sel_;
                if (selected) {  // Karte plus Akzentbalken: Auswahl auch bei wenig Licht erkennbar
                    sc.fill(8, y - 3, W - 16, 27, rgb(25, 55, 58));
                    sc.rect(8, y - 3, W - 16, 27, ACCENT);
                    sc.fill(8, y - 3, 4, 27, ACCENT);
                } else {
                    sc.fill(8, y - 3, W - 16, 27, rgb(18, 23, 30));
                }
                sc.text(rows[i], 20, y + 1, W - 36, 1, 19, selected, selected ? WHITE : GREY);
            }
            if (int(rows.size()) > visible) {  // dezente Bildlaufanzeige am rechten Rand
                const int track_y = 42, track_h = H - 50;
                sc.fill(W - 4, track_y, 2, track_h, DARK);
                const int bar_h = std::max(12, track_h * visible / int(rows.size()));
                const int bar_y = track_y + (track_h - bar_h) * first / std::max(1, int(rows.size()) - visible);
                sc.fill(W - 4, bar_y, 2, bar_h, ACCENT);
            }
        }
        if (page_ == Page::ClockColorChannel) {  // Vorschau des aktuell gewaehlten Kanalwerts
            int rgb_value[3] = {clock_rgb[0], clock_rgb[1], clock_rgb[2]};
            rgb_value[color_channel_] = color_from_step(sel_);
            sc.fill(244, 40, 64, 20, rgb(rgb_value[0], rgb_value[1], rgb_value[2]));
            sc.rect(244, 40, 64, 20, WHITE);
        }
        if (page_ == Page::Password) {
            const int n = int(chars().size());
            sc.fill(8, 40, W - 16, 66, rgb(18, 23, 30));
            sc.rect(8, 40, W - 16, 66, rgb(38, 46, 56));
            sc.text(tr(T::PASSWORD_HINT), 18, 46, W - 36, 1, 16, false, GREY);
            sc.text(pass_ + "_", 18, 72, W - 36, 2, 22, false, WHITE);
            const std::string pick = sel_ < n ? (chars()[sel_] == ' ' ? std::string(tr(T::SPACE))
                                                                       : std::string(1, chars()[sel_]))
                                     : std::string(tr(sel_ == n ? T::CONNECT : T::DELETE));
            sc.fill(60, 122, 200, 62, rgb(25, 55, 58));
            sc.rect(60, 122, 200, 62, ACCENT);
            sc.text(pick, 60, sel_ < n && chars()[sel_] != ' ' ? 126 : 140, 200, 1,
                    sel_ < n && chars()[sel_] != ' ' ? 48 : 26, true, WHITE, true);
            sc.fill(0, 196, W, 1, rgb(35, 75, 78));
            sc.text(tr(T::WHEEL_HINT), 0, 207, W, 1, 15, false, GREY, true);
        }
    }

private:
    enum class Page { Off, Main, Network, Networks, Password, Connecting, Bright, ClockTheme, ClockColor,
                      ClockColorChannel, Info, Reboot, Original, Language, ScreenOff };

    static const std::string& chars() {
        static const std::string c =
            "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 !\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~";
        return c;
    }
    void go(Page p) {
        page_ = p;
        sel_ = 0;
        wait_until_ = 0;
        status_.clear();
    }
    int count() const {
        switch (page_) {
            case Page::Main: return 10;
            case Page::ClockTheme: return CLOCK_THEMES;
            case Page::ClockColor: return 4;  // Standard sowie Rot-, Gruen- und Blau-Regler
            case Page::ClockColorChannel: return COLOR_STEPS;  // 0..255 in 32 gleichmaessigen Schritten
            case Page::ScreenOff: return 5;
            case Page::Language: return LANGS;
            case Page::Bright: return 5;
            case Page::Reboot: case Page::Original: return 2;
            case Page::Networks: return int(nets_.size());
            case Page::Password: return int(chars().size()) + 2;
            default: return 0;
        }
    }
    static std::string known(const std::string& ssid) {
        std::istringstream in(wpa({"list_networks"}));
        std::string line;
        while (std::getline(in, line)) {
            const size_t a = line.find('\t'), b = line.find('\t', a + 1);
            if (a != std::string::npos && line.substr(a + 1, b - a - 1) == ssid) return line.substr(0, a);
        }
        return "";
    }
    void connect(const std::string& id, bool added, int64_t now) {
        new_id_ = id;
        added_ = added;
        wpa({"select_network", id});
        go(Page::Connecting);
        wait_until_ = now + 15000;
    }

    Page page_{Page::Off};
    int sel_{0}, color_channel_{0};
    int64_t wait_until_{0};
    std::vector<std::string> nets_;
    std::string ssid_, pass_, status_, new_id_;
    bool added_{false};
};

}  // namespace radio
