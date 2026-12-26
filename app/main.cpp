// Sendspin-Player fuer die Squeezebox Radio: Ton, Anzeige, Knoepfe.
#include "alsa_sink.h"
#include "ui.h"
#include "ha.h"
#include "menu.h"

#include "file_persistence_provider.h"
#include "sendspin/client.h"
#include "sendspin/config.h"
#include "sendspin/artwork_role.h"
#include "sendspin/controller_role.h"
#include "sendspin/metadata_role.h"
#include "sendspin/player_role.h"

#include <csignal>
#include <cstdlib>
#include <sys/resource.h>
#include <cstring>
#include <getopt.h>

using namespace sendspin;

static std::atomic<bool> running{true};
static void stop_handler(int) { running = false; }

struct State {
    radio::Track track;
    radio::Cover cover;
    std::vector<uint16_t> cover_img;
    bool playing{false}, dirty{true}, off{false};
    int preset{0};
    int64_t volume_until{0}, key_until{0};
    std::string key_text;
};

struct Player : PlayerRoleListener {
    AlsaSink& sink;
    State& st;
    Player(AlsaSink& s, State& t) : sink(s), st(t) {}
    size_t on_audio_output(std::span<const uint8_t> pcm, const AudioFormat& f, uint32_t t) override {
        return sink.write(pcm, f, t);
    }
    void on_stream_start() override { st.playing = st.dirty = true; }
    void on_stream_end() override {
        sink.clear();
        st.playing = false;
        st.dirty = true;
    }
};

struct Meta : MetadataRoleListener {
    State& st;
    explicit Meta(State& t) : st(t) {}
    void on_track_metadata(const TrackMetadata& md) override {
        radio::Track t{std::string(md.title.value_or("")), std::string(md.artist.value_or("")),
                       std::string(md.album.value_or(""))};
        if (t.title != st.track.title || t.artist != st.track.artist || t.album != st.track.album) {
            st.track = t;
            st.dirty = true;
        }
    }
    void on_metadata_clear() override {
        st.track = {};
        st.dirty = true;
    }
};

struct Art : ArtworkRoleListener {
    State& st;
    ArtworkRole* role{nullptr};
    explicit Art(State& t) : st(t) {}
    void on_image_decode(uint8_t slot, const uint8_t* d, size_t n, SendspinImageFormat) override {
        st.cover.decode(d, n);
        role->frame_done(slot);
    }
    void on_image_clear(uint8_t) override { st.cover.clear(); }
};

struct Network : SendspinNetworkProvider {
    bool is_network_ready() override { return true; }
};

static int64_t now_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

int main(int argc, char** argv) {
    setpriority(PRIO_PROCESS, 0, -10);  // Vorrang vor allem anderen (vererbt sich auf die Threads)
    std::signal(SIGINT, stop_handler);
    std::signal(SIGTERM, stop_handler);
    std::string url;
    int opt;
    while ((opt = getopt(argc, argv, "u:")) != -1)
        if (opt == 'u') url = optarg;
    const std::string name = optind < argc ? argv[optind] : "Radio";
    // Ueberschrift im Display, unabhaengig vom Namen in Music Assistant
    std::string title = "Sendspin";
    if (FILE* f = fopen("/etc/sendspin-titel", "r")) {
        char line[64] = "";
        if (fgets(line, sizeof(line), f)) title.assign(line, strcspn(line, "\r\n"));
        fclose(f);
    }
    // Von install.sh/der HA-Integration beim Installieren abgelegt: welches GitHub-Release das ist
    // (fuer die Update-Anzeige in Home Assistant, siehe custom_components/.../update.py).
    std::string fw_version;
    if (FILE* f = fopen("/etc/sendspin-version", "r")) {
        char line[32] = "";
        if (fgets(line, sizeof(line), f)) fw_version.assign(line, strcspn(line, "\r\n"));
        fclose(f);
    }

    SendspinClientConfig config;
    config.name = name;
    config.product_name = "Squeezebox Radio";
    config.manufacturer = "Logitech";
    config.software_version = "0.2.0";

    static AlsaSink sink;
    static State st;
    FilePersistenceProvider persistence(FilePersistenceProvider::default_path(".sendspin.json"));
    SendspinClient client(std::move(config));
    client.set_persistence_provider(&persistence);
    client.set_unpaired_access_enabled(true);

    PlayerRoleConfig pc;
    pc.audio_formats = {{SendspinCodecFormat::FLAC, 2, 44100, 16},
                        {SendspinCodecFormat::FLAC, 2, 48000, 16},
                        {SendspinCodecFormat::PCM, 2, 44100, 16},
                        {SendspinCodecFormat::PCM, 2, 48000, 16}};
    pc.audio_buffer_capacity = 600000;
    auto& player = client.add_player(std::move(pc));
    player.set_output_delay_adjustable(true);
    player.set_volume_adjustable(true);
    player.set_mute_adjustable(true);
    auto& control = client.add_controller();
    auto& meta = client.add_metadata();

    ArtworkRoleConfig ac;
    ImageSlotPreference slot;
    slot.source = SendspinImageSource::ALBUM;
    slot.format = SendspinImageFormat::JPEG;
    slot.width = radio::COVER;
    slot.height = radio::COVER;
    ac.preferred_formats = {slot};
    auto& art = client.add_artwork(std::move(ac));

    Player pl(sink, st);
    Meta ml(st);
    Art al(st);
    al.role = &art;
    Network net;
    player.set_listener(&pl);
    meta.set_listener(&ml);
    art.set_listener(&al);
    client.set_network_provider(&net);
    sink.on_frames_played = [&player](uint32_t f, int64_t t) { player.notify_audio_played(f, t); };

    if (!client.start()) return 1;
    // Lautstaerke ueber Neustarts merken (Start sonst bei 0)
    const std::string vol_file = FilePersistenceProvider::default_path(".sendspin.vol");
    int saved = 25;
    if (FILE* f = fopen(vol_file.c_str(), "r")) {
        if (fscanf(f, "%d", &saved) != 1) saved = 25;
        fclose(f);
    }
    player.update_volume(uint8_t(std::clamp(saved, 0, 100)));
    if (!url.empty()) client.connect_to(url);

    static radio::Screen screen;
    const bool display = screen.open();
    if (!display) fprintf(stderr, "Display nicht verfuegbar\n");
    radio::Keys keys;
    radio::Menu menu;
    int64_t opt_until = 0, preset_until = 0;  // Overlay Zufall/Wiederholen offen bis; Preset-Bestaetigung bis
    int opt_sel = 0, shown_modes = -1;
    bool shown_muted = false;
    radio::Battery battery;
    radio::Link link;
    int64_t next_battery = 0;
    const std::string bright_file = FilePersistenceProvider::default_path(".sendspin.hell");
    if (FILE* f = fopen(bright_file.c_str(), "r")) {
        if (fscanf(f, "%d", &menu.brightness) != 1) menu.brightness = 0;
        fclose(f);
    }
    int saved_brightness = menu.brightness;
    const std::string off_file = FilePersistenceProvider::default_path(".sendspin.timeout");
    if (FILE* f = fopen(off_file.c_str(), "r")) {
        if (fscanf(f, "%d", &menu.off_minutes) != 1) menu.off_minutes = 0;
        fclose(f);
    }
    int saved_off = menu.off_minutes;
    const std::string theme_file = FilePersistenceProvider::default_path(".sendspin.uhr");
    if (FILE* f = fopen(theme_file.c_str(), "r")) {
        if (fscanf(f, "%d", &menu.clock_theme) != 1) menu.clock_theme = 0;
        fclose(f);
    }
    menu.clock_theme = std::clamp(menu.clock_theme, 0, radio::Menu::CLOCK_THEMES - 1);
    int saved_theme = menu.clock_theme;
    const std::string color_file = FilePersistenceProvider::default_path(".sendspin.farbe");
    if (FILE* f = fopen(color_file.c_str(), "r")) {
        int standard = 1, red = 240, green = 240, blue = 240;
        if (fscanf(f, "%d %d %d %d", &standard, &red, &green, &blue) == 4) {
            menu.clock_color_default = standard != 0;
            menu.clock_rgb[0] = std::clamp(red, 0, 255);
            menu.clock_rgb[1] = std::clamp(green, 0, 255);
            menu.clock_rgb[2] = std::clamp(blue, 0, 255);
        }
        fclose(f);
    }
    const auto color_state = [&] {
        return std::to_string(menu.clock_color_default ? 1 : 0) + " " + std::to_string(menu.clock_rgb[0]) + " " +
               std::to_string(menu.clock_rgb[1]) + " " + std::to_string(menu.clock_rgb[2]);
    };
    std::string saved_color = color_state();
    int64_t last_active = now_ms();  // letzte Wiedergabe oder Bedienung
    bool dark = false;               // Display per Zeitablauf oder Home Assistant aus
    bool ha_off = false;             // von Home Assistant ausgeschaltet
    int ha_level = 0;                // Helligkeit von Home Assistant, 0 = Menue
    std::string reported;            // zuletzt gemeldeter Zustand
    int64_t next_report = 0, next_repeat = 0;
    // true, bis ein Report tatsaechlich fehlschlaegt (z.B. Home Assistant kurz nach dem Boot noch
    // nicht erreichbar) - dann wird in 2s erneut versucht statt die vollen 5 Minuten zu warten.
    auto report_ok = std::make_shared<std::atomic<bool>>(true);
    radio::Backlight light;
    int64_t next_light = 0;

    std::vector<uint16_t> base;
    radio::ha.load(url);
    radio::button_filter.load();
    radio::debug_log.load();
    light.trace = radio::debug_log.light;
    radio::load_lang();
    radio::serve_display();
    int64_t next_frame = 0, next_connect = now_ms() + 10000, next_clock = 0;
    while (running) {
        client.loop();
        if (now_ms() >= next_connect) {  // Netz noch nicht da oder Server neu gestartet
            next_connect = now_ms() + 10000;
            if (!url.empty() && !client.is_connected()) client.connect_to(url);
        }
        if (now_ms() >= next_clock) {
            radio::sync_clock();
            next_clock = now_ms() + (time(nullptr) < 1700000000 ? 10000 : 3600000);
        }

        keys.poll([&](int dev, int type, int code, int value) {
            if (radio::debug_log.keys)
                fprintf(stderr, "KEY dev=%d type=%d code=%d value=%d\n", dev, type, code, value);
            last_active = now_ms();
            next_light = 0;  // sofort wieder hell
            const bool was_dark = dark;
            dark = ha_off = false;
            if (was_dark && type == EV_KEY && code == KEY_POWER) {
                if (value == 1) radio::notify_ha(name, "power");
                return;  // nur aufwecken, nicht stumm
            }
            if (type == EV_REL) {
                if (code == REL_WHEEL && menu.active()) {
                    menu.turn(value < 0 ? 1 : -1);
                    st.dirty = true;
                    next_frame = 0;
                    return;
                }
                if (code == REL_WHEEL && opt_until) {
                    opt_sel = 1 - opt_sel;
                    opt_until = now_ms() + 8000;
                    st.dirty = true;
                    next_frame = 0;
                    return;
                }
                if (code == REL_WHEEL) {  // grosses Rad: Preset waehlen (rechts = negativ)
                    st.preset = (st.preset - 1 + (value < 0 ? 1 : 5)) % 6 + 1;
                    st.key_text = "Preset " + std::to_string(st.preset) + " - " + radio::tr(radio::T::PRESS);
                    st.key_until = preset_until = now_ms() + 4000;
                    st.dirty = true;
                    next_frame = 0;
                    return;
                }
                if (code != REL_MISC) return;  // REL_MISC = Lautstaerkeknopf
                radio::notify_ha(name, value > 0 ? "volume_down" : "volume_up");
                const int v = std::clamp<int>(player.get_volume() + (value > 0 ? -2 : 2), 0, 100);
                player.update_volume(uint8_t(v));
                st.volume_until = now_ms() + 2000;
                next_frame = 0;
            } else if (value == 1) {
                auto send = [&](SendspinControllerCommand cmd) {
                    ClientCommandControllerObject c;
                    c.command = cmd;
                    control.send_command(c);
                };
                auto show = [&](const std::string& text) {
                    st.key_text = text;
                    st.key_until = now_ms() + 2000;
                    st.dirty = true;
                };
                if (code >= KEY_F1 && code <= KEY_F6) {  // Presets 1-6
                    const std::string nr = std::to_string(code - KEY_F1 + 1);
                    radio::notify_ha(name, "preset_" + nr);
                    show("Preset " + nr);
                    return;
                }
                if (code == KEY_HOME) {
                    radio::notify_ha(name, "home");
                    if (menu.active()) menu.close();
                    else menu.open();
                    st.key_until = 0;
                    st.dirty = true;
                    next_frame = 0;
                    return;
                }
                if (code == KEY_BACK) radio::notify_ha(name, "back");  // zusaetzlich, ohne bisherige Bedienung zu aendern
                if (menu.active() && (code == KEY_RIGHT || code == KEY_LEFT)) {
                    radio::notify_ha(name, code == KEY_RIGHT ? "wheel_press" : "back");
                    if (code == KEY_RIGHT) menu.press(now_ms());
                    else menu.back();
                    st.dirty = true;
                    next_frame = 0;
                    return;
                }
                if (opt_until && (code == KEY_RIGHT || code == KEY_LEFT || code == KEY_HOME)) {
                    radio::notify_ha(name, code == KEY_RIGHT ? "wheel_press" : code == KEY_HOME ? "home" : "back");
                    if (code != KEY_RIGHT) {
                        opt_until = 0;
                    } else {
                        const auto& cs = control.get_controller_state();
                        send(opt_sel == 0 ? (cs.shuffle ? SendspinControllerCommand::UNSHUFFLE
                                                        : SendspinControllerCommand::SHUFFLE)
                             : cs.repeat == SendspinRepeatMode::OFF ? SendspinControllerCommand::REPEAT_ALL
                             : cs.repeat == SendspinRepeatMode::ALL ? SendspinControllerCommand::REPEAT_ONE
                                                                    : SendspinControllerCommand::REPEAT_OFF);
                        opt_until = now_ms() + 8000;
                    }
                    st.dirty = true;
                    next_frame = 0;
                    return;
                }
                switch (code) {
                    case KEY_RIGHT:  // grosses Rad gedrueckt
                        if (now_ms() < preset_until) {
                            const std::string nr = std::to_string(st.preset);
                            radio::notify_ha(name, "preset_" + nr);
                            show("Preset " + nr);
                            preset_until = 0;
                        } else {  // Overlay Zufall / Wiederholen
                            radio::notify_ha(name, "wheel_press");
                            opt_until = now_ms() + 8000;
                            opt_sel = 0;
                            st.key_until = 0;
                            st.dirty = true;
                            next_frame = 0;
                        }
                        break;
                    case KEY_PLAY:
                        radio::notify_ha(name, "play");
                        send(SendspinControllerCommand::PLAY);
                        break;
                    case KEY_PLAYPAUSE:  // Pause-Taste
                        radio::notify_ha(name, "playpause");
                        send(st.playing ? SendspinControllerCommand::PAUSE : SendspinControllerCommand::PLAY);
                        break;
                    case KEY_NEXTSONG:
                        radio::notify_ha(name, "next");
                        send(SendspinControllerCommand::NEXT);
                        break;
                    case KEY_PREVIOUSSONG:
                        radio::notify_ha(name, "previous");
                        send(SendspinControllerCommand::PREVIOUS);
                        break;
                    case KEY_MUTE:
                        radio::notify_ha(name, "mute");
                        player.update_muted(!player.get_muted());
                        show(radio::tr(player.get_muted() ? radio::T::MUTED_TOAST : radio::T::SOUND_ON));
                        break;
                    case KEY_POWER:  // Display aus und stumm, nochmal drueken weckt auf
                        radio::notify_ha(name, "power");
                        st.off = !st.off;
                        player.update_muted(st.off);
                        st.dirty = true;
                        break;
                    case KEY_LEFT:
                        radio::notify_ha(name, "back");
                        st.key_until = st.volume_until = 0;
                        st.dirty = true;
                        break;
                    case KEY_BACK:  // bereits oben gemeldet; bisherige Anzeige wie bei unbekannten Tasten
                        show(std::string(radio::tr(radio::T::KEY)) + " " + std::to_string(dev) + "/" + std::to_string(code));
                        break;
                    case KEY_SLEEP: radio::notify_ha(name, "glocke"); show(radio::tr(radio::T::BELL)); break;
                    case KEY_KPPLUS: radio::notify_ha(name, "plus"); break;  // Gruppe rein/raus
                    default:
                        radio::notify_ha(name, "key_" + std::to_string(dev) + "_" + std::to_string(code));
                        show(std::string(radio::tr(radio::T::KEY)) + " " + std::to_string(dev) + "/" + std::to_string(code));
                }
            }
        });
        if (opt_until && now_ms() >= opt_until) {
            opt_until = 0;
            st.dirty = true;
        }
        const int modes = int(control.get_controller_state().shuffle) * 4 + int(control.get_controller_state().repeat);
        if (modes != shown_modes) {
            shown_modes = modes;
            st.dirty = true;
            next_frame = 0;
        }
        sink.set_volume(player.get_volume());
        sink.set_muted(player.get_muted());
        if (player.get_muted() != shown_muted) {
            shown_muted = player.get_muted();
            st.dirty = true;
            next_frame = 0;
        }
        if (player.get_volume() != saved && now_ms() > st.volume_until) {
            saved = player.get_volume();
            if (FILE* f = fopen(vol_file.c_str(), "w")) {
                fprintf(f, "%d\n", saved);
                fclose(f);
            }
        }

        const int64_t t = now_ms();
        if (st.playing) last_active = t;
        const int theme = radio::display_command.clock_theme.exchange(-1);
        if (theme >= 0) {  // wie im Menue gewaehlt und dort persistent gespeichert
            menu.clock_theme = theme;
            st.dirty = true;
            next_frame = 0;
            next_report = 0;
            reported.clear();
        }
        const int color = radio::display_command.clock_rgb.exchange(-1);
        if (color != -1) {
            if (color >= 0) {
                menu.clock_rgb[0] = color >> 16 & 255;
                menu.clock_rgb[1] = color >> 8 & 255;
                menu.clock_rgb[2] = color & 255;
            }
            menu.clock_color_default = color == -2;
            st.dirty = true;
            next_frame = 0;
            next_report = 0;
            reported.clear();
        }
        const int timeout = radio::display_command.timeout.exchange(-1);
        if (timeout >= 0) {  // wie im Menue gewaehlt; die Zeit beginnt neu
            menu.off_minutes = timeout;
            last_active = t;
            st.dirty = true;
            next_report = 0;
            reported.clear();
        }
        const int command = radio::display_command.state.exchange(0);
        if (command) {
            ha_off = command == 2;
            if (!ha_off) {
                ha_level = radio::display_command.level;
                last_active = t;
                if (st.off) {  // per Power-Taste aus und stumm
                    st.off = false;
                    player.update_muted(false);
                }
                st.dirty = true;
            }
            next_light = next_report = 0;
            reported.clear();  // Antwort an Home Assistant in jedem Fall
        }
        dark = ha_off || (menu.off_minutes > 0 && t - last_active >= menu.off_minutes * int64_t(60000));
        if (t >= next_light || (st.playing && light.is_off() && !st.off && !dark)) {
            next_light = t + 200;
            light.step(st.off || dark, ha_level ? ha_level : menu.brightness);
        }
        // Zustand und Adresse an Home Assistant melden: bei Aenderung und alle 5 Minuten
        if (t >= next_report && !radio::ha.host.empty()) {
            next_report = t + 2000;
            const std::string ip = radio::own_ip();
            const bool on = !(st.off || dark);
            const std::string now_state = ip + (on ? " on " : " off ") + std::to_string(ha_level) + " " +
                                          std::to_string(menu.off_minutes) + " " + std::to_string(menu.clock_theme) +
                                          " " + color_state();
            if (!ip.empty() && (now_state != reported || t >= next_repeat || !report_ok->load())) {
                reported = now_state;
                next_repeat = t + 300000;
                const int level = ha_level ? ha_level : menu.brightness ? menu.brightness : light.percent();
                radio::notify_ha(name, "status", ",\"ip\":\"" + ip + "\",\"display\":\"" + (on ? "on" : "off") +
                                                     "\",\"level\":" + std::to_string(level) +
                                                     ",\"timeout\":" + std::to_string(menu.off_minutes) +
                                                     ",\"theme\":" + std::to_string(menu.clock_theme) +
                                                     ",\"color_default\":" + (menu.clock_color_default ? "true" : "false") +
                                                     ",\"color\":[" + std::to_string(menu.clock_rgb[0]) + "," +
                                                     std::to_string(menu.clock_rgb[1]) + "," +
                                                     std::to_string(menu.clock_rgb[2]) + "]" +
                                                     ",\"version\":\"" + fw_version + "\"",
                                  report_ok);
            }
        }
        if (st.cover.take(st.cover_img)) st.dirty = true;
        if (t >= next_battery) {
            next_battery = t + 10000;
            const int old = battery.percent;
            const bool was = battery.charging;
            const int old_bars = link.bars;
            link.read();
            if (old_bars != link.bars) st.dirty = true;
            battery.read();
            if (old != battery.percent || was != battery.charging) st.dirty = true;
        }
        if (menu.tick(t)) {
            st.dirty = true;
            next_frame = 0;
        }
        if (menu.brightness != saved_brightness) {
            saved_brightness = menu.brightness;
            if (FILE* f = fopen(bright_file.c_str(), "w")) {
                fprintf(f, "%d\n", saved_brightness);
                fclose(f);
            }
        }
        if (menu.off_minutes != saved_off) {
            saved_off = menu.off_minutes;
            if (FILE* f = fopen(off_file.c_str(), "w")) {
                fprintf(f, "%d\n", saved_off);
                fclose(f);
            }
        }
        if (menu.clock_theme != saved_theme) {
            saved_theme = menu.clock_theme;
            if (FILE* f = fopen(theme_file.c_str(), "w")) {
                fprintf(f, "%d\n", saved_theme);
                fclose(f);
            }
        }
        if (color_state() != saved_color) {
            saved_color = color_state();
            if (FILE* f = fopen(color_file.c_str(), "w")) {
                fprintf(f, "%s\n", saved_color.c_str());
                fclose(f);
            }
        }
        if (display && menu.active()) {
            if (st.dirty || t >= next_frame) {
                st.dirty = false;
                next_frame = t + 5000;
                menu.draw(screen, battery, link, name, client.is_connected());
                screen.flush();
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            continue;
        }
        if (st.key_until && t > st.key_until) {
            st.key_until = 0;
            st.dirty = true;
        }
        if (display && (st.dirty || t >= next_frame)) {
            next_frame = t + 1000;
            char clock[8] = "", date[16] = "";
            const time_t now = time(nullptr);
            const tm* lt = localtime(&now);
            strftime(clock, sizeof(clock), "%H:%M", lt);
            strftime(date, sizeof(date), "%d.%m.%Y", lt);
            static std::string last_clock;
            const std::string stamp = std::string(clock) + date;  // auch Datumswechsel neu zeichnen
            if (last_clock != stamp) st.dirty = true;
            last_clock = stamp;
            const bool idle = !st.playing && st.track.title.empty();
            if (st.dirty) {  // Text und Cover nur bei Aenderung neu zeichnen (teuer ohne FPU)
                st.dirty = false;
                screen.fill(0, 0, radio::W, radio::H, radio::BG);
                if (idle) {
                    const uint16_t accent = menu.clock_accent();
                    const uint16_t foreground = menu.clock_foreground();
                    if (menu.clock_theme == 1) {  // Kompakt: Uhr mit Datum, dezenter Titel
                        screen.text(clock, 0, 46, radio::W, 1, 66, true, foreground, true);
                        screen.text(date, 0, 124, radio::W, 1, 24, false, accent, true);
                        screen.text(title, 0, 170, radio::W, 1, 20, false, radio::GREY, true);
                    } else if (menu.clock_theme == 2) {  // Fokus: sehr grosse Uhr, Rest dezent
                        screen.text(clock, 0, 40, radio::W, 1, 104, true, foreground, true);
                        screen.text(title, 0, 168, radio::W, 1, 18, false, radio::GREY, true);
                        screen.text(date, 0, 196, radio::W, 1, 18, false,
                                    menu.clock_color_default ? radio::DARK : accent, true);
                    } else if (menu.clock_theme == 3) {  // Fat: groesstmoegliche Uhr ueber den ganzen Screen
                        int size = radio::H;
                        while (size > 1 && screen.text_width(clock, size, true) > radio::W) size--;
                        screen.text_line(clock, radio::W / 2, (radio::H - size) / 2, size, true, foreground, true);
                    } else {  // Klassisch: bisheriges Layout
                        screen.text(clock, 0, 60, radio::W, 1, 88, true, foreground, true);
                        screen.text(title, 0, 170, radio::W, 1, 22, false, radio::GREY, true);
                    }
                    if (menu.clock_theme != 3) {  // Fat laesst bewusst auch die Statusicons weg
                        radio::draw_battery(screen, battery, 284, 10);
                        radio::draw_link(screen, link, 214, 9);
                    }
                } else {
                    screen.text(title, 10, 6, player.get_muted() ? 78 : 145, 1, 18, false, radio::GREY);
                    screen.text(clock, 160, 6, 50, 1, 18, false, radio::GREY);
                    radio::draw_battery(screen, battery, 284, 10);
                    radio::draw_link(screen, link, 214, 9);
                    if (st.cover_img.empty())
                        screen.fill(10, 34, radio::COVER, radio::COVER, radio::DARK);
                    else
                        screen.image(10, 34, st.cover_img);
                    const int x = radio::COVER + 20, w = radio::W - x - 6;
                    int y = screen.text(st.track.title, x, 34, w, 4, 22, true, radio::WHITE);
                    y = screen.text(st.track.artist, x, y + 8, w, 2, 19, false, radio::ACCENT);
                    screen.text(st.track.album, 10, 176, radio::W - 20, 1, 17, false, radio::GREY);
                    const auto& cs = control.get_controller_state();
                    radio::draw_modes(screen, cs.shuffle, cs.repeat != SendspinRepeatMode::OFF,
                                      cs.repeat == SendspinRepeatMode::ONE, 282, 200);
                }
                if (player.get_muted()) {  // bleibt stehen, solange stumm geschaltet ist
                    screen.fill(92, 5, 62, 22, radio::rgb(200, 40, 35));
                    screen.text(radio::tr(radio::T::MUTE_BADGE), 92, 7, 62, 1, 17, true, radio::WHITE, true);
                }
                if (st.key_until) screen.text(st.key_text, 0, 204, radio::W, 1, 20, true, radio::ACCENT, true);
                if (opt_until) {  // Overlay: Zufall und Wiederholen
                    const auto& cs = control.get_controller_state();
                    using radio::T;
                    const std::string rows[2] = {
                        std::string(radio::tr(T::SHUFFLE)) + ": " + radio::tr(cs.shuffle ? T::ON : T::OFF),
                        std::string(radio::tr(T::REPEAT)) + ": " +
                            radio::tr(cs.repeat == SendspinRepeatMode::OFF   ? T::OFF
                                      : cs.repeat == SendspinRepeatMode::ALL ? T::ALL
                                                                             : T::TRACK)};
                    screen.fill(28, 62, 264, 112, radio::ACCENT);
                    screen.fill(30, 64, 260, 108, radio::BG);
                    for (int i = 0; i < 2; i++) {
                        if (i == opt_sel) screen.fill(38, 76 + i * 44, 244, 36, radio::DARK);
                        screen.text(rows[i], 38, 83 + i * 44, 244, 1, 21, i == opt_sel,
                                    i == opt_sel ? radio::WHITE : radio::GREY, true);
                    }
                }
                base = screen.save();
            } else {
                screen.restore(base);
            }
            const uint32_t dur = meta.get_track_duration_ms();
            if (t < st.volume_until) {
                screen.fill(20, 206, 280, 24, radio::DARK);
                screen.fill(24, 210, 272 * player.get_volume() / 100, 16, radio::ACCENT);
                screen.text(std::to_string(player.get_volume()) + "%", 20, 209, 280, 1, 16, true, radio::WHITE,
                            true);
                next_frame = st.volume_until;
            } else if (!idle && dur > 0) {
                const uint32_t pos = std::min(meta.get_track_progress_ms(), dur);
                screen.fill(10, 222, 300, 6, radio::DARK);
                screen.fill(10, 222, int(uint64_t(pos) * 300 / dur), 6, radio::ACCENT);
            }
            screen.flush();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    client.stop();
    return 0;
}
