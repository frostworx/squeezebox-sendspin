// Tastendruecke an Home Assistant melden (Webhook, nur im Heimnetz gueltig).
// Was ein Knopf ausloest, entscheidet die Automation dort.
#pragma once
#include "config.h"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <unistd.h>

#include <string>
#include <thread>

namespace radio {

inline void notify_ha(const std::string& name, const std::string& button) {
    std::thread([name, button] {
        const int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) return;
        const timeval tv{3, 0};
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(HA_PORT);
        inet_pton(AF_INET, HA_HOST, &a.sin_addr);
        if (connect(s, reinterpret_cast<sockaddr*>(&a), sizeof(a)) == 0) {
            const std::string body = "{\"radio\":\"" + name + "\",\"button\":\"" + button + "\"}";
            const std::string req = "POST /api/webhook/" HA_WEBHOOK_ID " HTTP/1.1\r\nHost: homeassistant\r\n"
                                    "Content-Type: application/json\r\nConnection: close\r\nContent-Length: " +
                                    std::to_string(body.size()) + "\r\n\r\n" + body;
            if (send(s, req.data(), req.size(), MSG_NOSIGNAL) > 0) {
                char answer[64];
                (void)!recv(s, answer, sizeof(answer), 0);
            }
        }
        close(s);
    }).detach();
}

// Das Radio hat keinen NTP-Client: Uhrzeit aus dem Date-Header von Home Assistant.
inline void sync_clock() {
    std::thread([] {
        const int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0) return;
        const timeval tv{3, 0};
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_port = htons(HA_PORT);
        inet_pton(AF_INET, HA_HOST, &a.sin_addr);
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
