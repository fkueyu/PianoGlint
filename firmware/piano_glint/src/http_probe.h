// HTTP probe helpers used by the on-device self tests.
#pragma once

#include <Arduino.h>
#include <NetworkClient.h>
#include <cJSON.h>
#include <esp_random.h>

inline bool probeHttp(const char *path, int expected, String *json = nullptr, const char *token = nullptr,
                      bool post = false, const char *body = "{}", size_t bytes = 2, const char *midiName = nullptr) {
    NetworkClient socket;
    if (!socket.connect(IPAddress(127, 0, 0, 1), 80, 1000)) return false;
    socket.setTimeout(1000);
    socket.printf("%s %s HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: close\r\n", post ? "POST" : "GET", path);
    if (token) socket.printf("X-PGL-Token: %s\r\n", token);
    if (post) {
        if (midiName) socket.printf("X-PGL-Name: %s\r\n", midiName);
        socket.printf("Content-Type: %s\r\nContent-Length: %u\r\n",
                      midiName ? "application/octet-stream" : "application/json", unsigned(bytes));
    }
    socket.print("\r\n");
    if (post && socket.write(reinterpret_cast<const uint8_t *>(body), bytes) != bytes) return false;

    const String status = socket.readStringUntil('\n');
    if (!status.startsWith("HTTP/1.1 ") || status.substring(9, 12).toInt() != expected) return false;
    if (!json) return true;
    size_t length = 0;
    for (unsigned i = 0; i < 16; ++i) {
        String header = socket.readStringUntil('\n');
        header.trim();
        if (header.isEmpty()) break;
        if (header.startsWith("Content-Length:")) length = header.substring(15).toInt();
    }
    if (!length || length > 4096) return false;
    char buffer[128];
    while (length) {
        const size_t size = socket.readBytes(buffer, min(sizeof(buffer), length));
        if (!size || !json->concat(buffer, size)) return false;
        length -= size;
    }
    return true;
}

inline void probeWeb(void *stopTest) {
    String session;
    const bool gotSession = probeHttp("/api/session", 200, &session);
    cJSON *object = gotSession ? cJSON_Parse(session.c_str()) : nullptr;
    const char *token = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, "token"));
    if (stopTest) {
        const bool requested = token && probeHttp("/api/control/stop-sound", 200, nullptr, token, true);
        if (object) cJSON_Delete(object);
        Serial0.printf("WEB_STOP_TEST requested=%u\n", requested);
        vTaskDelete(nullptr);
        return;
    }
    const bool page = probeHttp("/", 200);
    const bool dashboard = probeHttp("/api/dashboard", 200);
    const bool guard = probeHttp("/api/preview", 403, nullptr, nullptr, true);
    const bool settings = token && probeHttp("/api/preview", 200, nullptr, token, true);
    if (object) cJSON_Delete(object);
    Serial0.printf("WEB_SELFTEST page=%u dashboard=%u session_guard=%u settings=%u\n",
                   page, dashboard, guard, settings);
    vTaskDelete(nullptr);
}

inline void probeMusic(void *) {
    String session;
    const bool gotSession = probeHttp("/api/session", 200, &session);
    cJSON *sessionJson = gotSession ? cJSON_Parse(session.c_str()) : nullptr;
    const char *token = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(sessionJson, "token"));
    char name[32];
    snprintf(name, sizeof(name), "pgl-test-%08lx", (unsigned long)esp_random());
    const uint8_t phrase[]{'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0, 96,
        'M', 'T', 'r', 'k', 0, 0, 0, 12, 0, 0x90, 60, 44, 48, 0x80, 60, 0, 0, 0xff, 0x2f, 0};
    const bool uploaded = token && probeHttp("/api/library/upload", 200, nullptr, token, true,
        reinterpret_cast<const char *>(phrase), sizeof(phrase), name);
    String list;
    const bool listed = uploaded && probeHttp("/api/library/list", 200, &list, token, true);
    cJSON *library = listed ? cJSON_Parse(list.c_str()) : nullptr;
    char id[12]{};
    const cJSON *item;
    cJSON_ArrayForEach(item, cJSON_GetObjectItemCaseSensitive(library, "items")) {
        const char *label = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, "name"));
        const char *entry = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(item, "id"));
        if (label && entry && strcmp(label, name) == 0) snprintf(id, sizeof(id), "%s", entry);
    }
    cJSON_Delete(library);
    char body[28];
    const size_t bodySize = snprintf(body, sizeof(body), "{\"id\":\"%s\"}", id);
    const bool downloaded = id[0] && probeHttp("/api/library/download", 200, nullptr, token, true, body, bodySize);
    const bool armed = probeHttp("/api/midi-monitor", 200);
    const bool started = id[0] && probeHttp("/api/library/play", 200, nullptr, token, true, body, bodySize);
    delay(500);
    String live, status;
    const bool monitored = started && armed && probeHttp("/api/midi-monitor", 200, &live) &&
        live.indexOf("\"source\":\"file\"") >= 0 && live.indexOf("\"status\":128") >= 0;
    const bool completed = started && probeHttp("/api/status", 200, &status) &&
        status.indexOf("\"state\":\"completed\"") >= 0;
    if (started && !completed) probeHttp("/api/library/stop", 200, nullptr, token, true);
    const bool removed = id[0] && probeHttp("/api/library/delete", 200, nullptr, token, true, body, bodySize);
    const bool scenesOk = probeHttp("/api/scenes", 200);
    cJSON_Delete(sessionJson);
    Serial0.printf("MUSIC_SELFTEST upload=%u list=%u download=%u playback=%u monitor=%u scenes=%u cleanup=%u\n",
                   uploaded, id[0] != 0, downloaded, completed, monitored, scenesOk, removed);
    vTaskDelete(nullptr);
}
