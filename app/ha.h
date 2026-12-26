// Tastendruecke an Home Assistant melden (Webhook, nur im Heimnetz gueltig).
// Was ein Knopf ausloest, entscheidet die Automation dort.
#pragma once
#include <arpa/inet.h>
#include <atomic>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <unistd.h>
#include <utility>

#include <map>
#include <memory>
#include <string>
#include <thread>

namespace radio {

/// Home Assistant aus /etc/sendspin-ha ("IP PORT WEBHOOK-ID"), optional. Ohne die Datei gibt es
/// keine Tastenmeldungen, und die Uhrzeit kommt von Music Assistant (Port 8095).
struct Ha {
    std::string host, webhook, clock_host;
    int port{8123}, clock_port{8123};
    void load(const std::string& server_url) {
        char h[64] = "", w[128] = "";
        if (FILE* f = fopen("/etc/sendspin-ha", "r")) {
            if (fscanf(f, "%63s %d %127s", h, &port, w) == 3) host = h, webhook = w;
            fclose(f);
        }
        if (!host.empty()) {
            clock_host = host;
            clock_port = port;
            return;
        }
        const size_t a = server_url.find("//");
        if (a == std::string::npos) return;
        clock_host = server_url.substr(a + 2, server_url.find_first_of(":/", a + 2) - a - 2);
        clock_port = 8095;
    }
};
inline Ha ha;

/// Optionale Diagnoseausgaben; ohne /etc/sendspin-log bleibt das Radiolog schlank.
/// Format: "keys=1", "ha=1" und/oder "light=1", je eine Zeile. Wird beim Clientstart gelesen.
/// Fehlende Datei/Einträge bedeuten 0. "keys" steuert rohe KEY-Zeilen, "ha" die Webhook-
/// Diagnosen, "light" Sensorwert und Zielhelligkeit der automatischen Displayhelligkeit.
struct DebugLog {
    bool keys{false}, ha{false}, light{false};
    void load() {
        keys = ha = light = false;
        if (FILE* f = fopen("/etc/sendspin-log", "r")) {
            char line[128];
            while (fgets(line, sizeof(line), f)) {
                char name[64];
                int val;
                if (sscanf(line, "%63[^=]=%d", name, &val) != 2) continue;
                if (strcmp(name, "keys") == 0) keys = val != 0;
                else if (strcmp(name, "ha") == 0) ha = val != 0;
                else if (strcmp(name, "light") == 0) light = val != 0;
            }
            fclose(f);
        }
    }
    static const char* log_arg(const std::string& value) { return value.c_str(); }
    template <typename T>
    static T log_arg(T value) { return value; }
    template <typename... Args>
    void ha_event(const char* fmt, Args&&... args) const {
        if (ha) fprintf(stderr, fmt, log_arg(std::forward<Args>(args))...);
    }
};
inline DebugLog debug_log;

/// Hostnamen aufloesen; inet_pton allein akzeptiert nur numerische IPs.
/// Liefert true bei Erfolg und schreibt die Adresse nach `out` (Port bleibt unveraendert).
inline bool resolve_host(const std::string& host, sockaddr_in* out) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    if (getaddrinfo(host.c_str(), nullptr, &hints, &res) != 0 || !res) {
        if (debug_log.ha) fprintf(stderr, "HA: Host '%s' nicht aufloesbar\n", host.c_str());
        return false;
    }
    const uint16_t port = out->sin_port;  // Port vor dem Ueberschreiben merken
    *out = *reinterpret_cast<sockaddr_in*>(res->ai_addr);
    out->sin_port = port;
    freeaddrinfo(res);
    return true;
}

/// Eigene Adresse auf dem Weg zu Home Assistant (Kabel oder WLAN), leer ohne Netz.
inline std::string own_ip() {
    const int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return "";
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(ha.port);
    if (!resolve_host(ha.host, &a)) {
        close(s);
        return "";
    }
    socklen_t len = sizeof(a);
    char out[INET_ADDRSTRLEN] = "";
    if (connect(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0 &&
        getsockname(s, reinterpret_cast<sockaddr*>(&a), &len) == 0)
        inet_ntop(AF_INET, &a.sin_addr, out, sizeof(out));
    close(s);
    return out;
}

/// Welche Tasten an Home Assistant gemeldet werden (aus /etc/sendspin-buttons).
/// Format: eine Zeile pro Taste "name=0|1". Der technische "status"-Report wird immer
/// gesendet. Bei alten Installationen ohne Datei oder ohne Eintrag bleiben "preset_*",
/// "plus" und "glocke" aus Kompatibilitaetsgruenden aktiv; die uebrigen Tasten sind aus.
/// Die HA-GUI schreibt seit ihrer Erweiterung alle Tasten explizit in die Datei.
struct ButtonFilter {
    std::map<std::string, bool> enabled;
    void load() {
        enabled.clear();
        if (FILE* f = fopen("/etc/sendspin-buttons", "r")) {
            char line[128];
            while (fgets(line, sizeof(line), f)) {
                char name[64];
                int val;
                if (sscanf(line, "%63[^=]=%d", name, &val) == 2) enabled[name] = val != 0;
            }
            fclose(f);
        }
    }
    bool send(const std::string& button) const {
        if (button == "status") return true;  // technischer Zustand, keine Taste
        auto it = enabled.find(button);
        if (it != enabled.end()) return it->second;
        // Bestandsschutz fuer eine alte/fehlende Konfiguration: bisher immer gesendete
        // Funktionen nicht durch ein Firmware-Update abschalten. Ein explizites =0 gilt.
        return button == "plus" || button == "glocke" || button.compare(0, 7, "preset_") == 0;
    }
};
inline ButtonFilter button_filter;

/// `ok_out`, wenn gesetzt, bekommt nach Abschluss (im Hintergrundthread, also nicht sofort) true
/// oder false - fuer Aufrufer, die eine fehlgeschlagene Zustellung bemerken und zeitnah erneut
/// senden wollen, statt sich auf "detach-and-forget" zu verlassen (siehe Status-Report in main.cpp:
/// ohne das wuerde ein Fehlschlag kurz nach dem Boot, etwa weil Home Assistant noch nicht
/// erreichbar ist, erst nach der naechsten 5-Minuten-Wiederholung korrigiert).
inline void notify_ha(const std::string& name, const std::string& button, const std::string& extra = "",
                       std::shared_ptr<std::atomic<bool>> ok_out = nullptr) {
    if (ha.host.empty()) {
        debug_log.ha_event("HA %s: nicht gesendet, /etc/sendspin-ha fehlt oder ist ungueltig\n", button);
        if (ok_out) *ok_out = false;
        return;
    }
    if (!button_filter.send(button)) return;  // Taste nicht fuer HA freigegeben
    debug_log.ha_event("HA %s: sende an %s:%d\n", button, ha.host, ha.port);
    std::thread([name, button, extra, ok_out] {
        bool ok = false;
        const int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) {
            debug_log.ha_event("HA %s: socket fehlgeschlagen\n", button);
        } else {
            const timeval tv{3, 0};
            setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
            sockaddr_in a{};
            a.sin_family = AF_INET;
            a.sin_port = htons(ha.port);
            if (!resolve_host(ha.host, &a)) {
                debug_log.ha_event("HA %s: Zieladresse ungueltig\n", button);
            } else if (connect(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0) {
                debug_log.ha_event("HA %s: connect zu %s:%d fehlgeschlagen\n", button, ha.host, ha.port);
            } else {
                const std::string body = "{\"radio\":\"" + name + "\",\"button\":\"" + button + "\"" + extra + "}";
                const std::string req = std::string("POST /api/webhook/") + ha.webhook + " HTTP/1.1\r\nHost: homeassistant\r\n"
                                        "Content-Type: application/json\r\nConnection: close\r\nContent-Length: " +
                                        std::to_string(body.size()) + "\r\n\r\n" + body;
                if (send(s, req.data(), req.size(), MSG_NOSIGNAL) != ssize_t(req.size())) {
                    debug_log.ha_event("HA %s: HTTP-Request nicht vollstaendig gesendet\n", button);
                } else {
                    char answer[128] = "";
                    const ssize_t n = recv(s, answer, sizeof(answer) - 1, 0);
                    if (n <= 0) {
                        debug_log.ha_event("HA %s: keine HTTP-Antwort\n", button);
                    } else {
                        int status = 0;
                        sscanf(answer, "HTTP/%*s %d", &status);
                        // HA antwortet auch bei unbekannten Webhooks mit 200. Erst das Event
                        // bzw. die HA-Logs zeigen, ob die Integration die Meldung verarbeitet hat.
                        ok = status >= 200 && status < 300;
                        debug_log.ha_event("HA %s: HTTP-Antwort %d\n", button, status);
                    }
                }
            }
            close(s);
        }
        if (ok_out) *ok_out = ok;
    }).detach();
}

/// Schaltbefehle fuer das Display aus Home Assistant:
/// GET http://RADIO:8929/display?key=WEBHOOK-ID&state=on|off[&level=1..100], &timeout=0|1|5|15|60,
/// &theme=0|1|2|3 (Uhr-Design: klassisch, kompakt, Fokus, Fat), &rgb=RRR,GGG,BBB (freie Uhrfarbe)
/// oder &color_default=1 (Standard: weisse Uhr mit tuerkisen Akzenten).
struct DisplayCommand {
    std::atomic<int> state{0};  // 0 = nichts, 1 = an, 2 = aus
    std::atomic<int> level{0};  // Prozent, 0 = wie im Menue eingestellt
    std::atomic<int> timeout{-1};  // "Display aus" in Minuten, -1 = kein Befehl
    std::atomic<int> clock_theme{-1};  // 0..3, -1 = kein Befehl
    std::atomic<int> clock_rgb{-1};  // 0xRRGGBB = Farbe, -2 = Standard, -1 = kein Befehl
};
inline DisplayCommand display_command;

inline void serve_display() {
    if (ha.webhook.empty()) return;
    std::thread([] {
        const int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) return;
        const int yes = 1;
        setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(8929);
        if (bind(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) != 0 || listen(s, 4) != 0) {
            perror("display port");
            close(s);
            return;
        }
        const std::string wanted = "GET /display?key=" + ha.webhook + "&";
        for (;;) {
            const int c = accept(s, nullptr, nullptr);
            if (c < 0) {
                sleep(1);
                continue;
            }
            const timeval tv{2, 0};
            setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
            char buf[512] = "";
            const bool got = recv(c, buf, sizeof(buf) - 1, 0) > 0;
            const std::string line(buf, strcspn(buf, "\r\n"));
            const char* answer = "HTTP/1.1 403 Forbidden\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            const std::string query = got && line.compare(0, wanted.size(), wanted) == 0
                                          ? line.substr(wanted.size(), line.find(' ', wanted.size()) - wanted.size())
                                          : "";
            if (query.compare(0, 8, "timeout=") == 0) {
                const int m = atoi(query.c_str() + 8);
                if (m == 0 || m == 1 || m == 5 || m == 15 || m == 60) display_command.timeout = m;
                answer = "HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            } else if (query.compare(0, 6, "theme=") == 0) {
                const int theme = atoi(query.c_str() + 6);
                if (theme >= 0 && theme <= 3) display_command.clock_theme = theme;
                answer = "HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            } else if (query.compare(0, 4, "rgb=") == 0) {
                int r, g, b;
                char tail;
                if (sscanf(query.c_str() + 4, "%d,%d,%d%c", &r, &g, &b, &tail) == 3 && r >= 0 && r <= 255 &&
                    g >= 0 && g <= 255 && b >= 0 && b <= 255)
                    display_command.clock_rgb = (r << 16) | (g << 8) | b;
                answer = "HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            } else if (query.compare(0, 14, "color_default=") == 0) {
                if (atoi(query.c_str() + 14) == 1) display_command.clock_rgb = -2;
                answer = "HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            } else if (query.compare(0, 6, "state=") == 0) {
                const bool on = query.compare(6, 2, "on") == 0;
                const size_t l = line.find("&level=");
                const int level = on && l != std::string::npos ? atoi(line.c_str() + l + 7) : 0;
                display_command.level = level < 0 ? 0 : level > 100 ? 100 : level;
                display_command.state = on ? 1 : 2;
                answer = "HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
            }
            send(c, answer, strlen(answer), MSG_NOSIGNAL);
            close(c);
        }
    }).detach();
}

// Das Radio hat keinen NTP-Client: Uhrzeit aus dem Date-Header von Home Assistant bzw. Music Assistant.
inline void sync_clock() {
    if (ha.clock_host.empty()) return;
    std::thread([] {
        const int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) return;
        const timeval tv{3, 0};
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(ha.clock_port);
        if (!resolve_host(ha.clock_host, &a)) {
            close(s);
            return;
        }
        const char req[] = "GET /manifest.json HTTP/1.0\r\nHost: homeassistant\r\n\r\n";
        char buf[1024] = "";
        if (connect(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0 &&
            send(s, req, sizeof(req) - 1, MSG_NOSIGNAL) > 0 && recv(s, buf, sizeof(buf) - 1, 0) > 0) {
            tm t{};
            const char* d = strstr(buf, "\r\nDate: ");
            if (d && strptime(d + 8, "%a, %d %b %Y %H:%M:%S", &t)) {
                const timeval now{timegm(&t), 0};
                if (std::abs(long(now.tv_sec - time(nullptr))) > 2) settimeofday(&now, nullptr);
            }
        }
        close(s);
    }).detach();
}

}  // namespace radio
