// Online firmware update: read manifest.json from the official site over
// HTTP, then stream the app image into the inactive OTA slot. The manifest
// SHA-256 is checked before the boot partition is switched.
//
// The firmware directory is intentionally served over HTTP (nginx exception)
// so the update path does not need a TLS session alongside BLE, USB host and
// the web server. The SHA-256 protects against corrupt downloads; it is not a
// substitute for a signed manifest, which is a future hardening step.
#include "online_update.h"

#include <Arduino.h>
#include <WiFi.h>
#include <cJSON.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <strings.h>

#include "firmware_update_image.h"
#include "firmware_version.h"

namespace {

constexpr const char *firmwareHost = "ainx.ink";
constexpr const char *manifestPath = "/pianoglint/firmware/manifest.json";
constexpr const char *firmwarePathPrefix = "/pianoglint/firmware/";
constexpr size_t maxManifestBytes = 4096;

bool isHex64(const char *text) {
    if (!text || strlen(text) != 64) return false;
    for (size_t i = 0; i < 64; ++i) {
        const char c = text[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
    }
    return true;
}

bool validFile(const char *file) {
    if (!file) return false;
    const size_t length = strlen(file);
    if (length < 5 || length >= sizeof(OnlineFirmwareInfo::file)) return false;
    if (strstr(file, "..") || strchr(file, '/') || strchr(file, '\\')) return false;
    return strcmp(file + length - 4, ".bin") == 0;
}

const char *parseManifest(const char *text, OnlineFirmwareInfo &info) {
    cJSON *root = cJSON_Parse(text);
    if (!root) return "官网固件信息格式错误";
    const cJSON *schema = cJSON_GetObjectItemCaseSensitive(root, "schema");
    const cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "version");
    const cJSON *app = cJSON_GetObjectItemCaseSensitive(root, "app");
    const cJSON *file = cJSON_GetObjectItemCaseSensitive(app, "file");
    const cJSON *size = cJSON_GetObjectItemCaseSensitive(app, "size");
    const cJSON *sha256 = cJSON_GetObjectItemCaseSensitive(app, "sha256");
    const char *error = nullptr;
    if (!cJSON_IsNumber(schema) || schema->valueint != 1 ||
        !cJSON_IsString(version) || strlen(version->valuestring) >= sizeof(info.version) ||
        !cJSON_IsObject(app) || !cJSON_IsString(file) || !validFile(file->valuestring) ||
        !cJSON_IsNumber(size) || size->valuedouble < firmwareImagePrefixSize ||
        size->valuedouble > static_cast<double>(firmwareUpdateCapacity()) ||
        !cJSON_IsString(sha256) || !isHex64(sha256->valuestring)) {
        error = "官网固件信息不完整或版本不受支持";
    } else {
        snprintf(info.version, sizeof(info.version), "%s", version->valuestring);
        snprintf(info.file, sizeof(info.file), "%s", file->valuestring);
        snprintf(info.sha256, sizeof(info.sha256), "%s", sha256->valuestring);
        info.size = static_cast<size_t>(size->valuedouble);
    }
    cJSON_Delete(root);
    return error;
}

struct HttpBody {
    WiFiClient client;
    size_t remaining = 0;

    ~HttpBody() { client.stop(); }

    const char *begin(const char *path) {
        if (WiFi.status() != WL_CONNECTED) return "设备尚未连接 Wi-Fi，无法连接官网";
        client.setTimeout(10000);
        if (!client.connect(firmwareHost, 80)) return "无法连接官网更新服务（HTTP）";

        char request[256];
        const int requestLength = snprintf(request, sizeof(request),
                                           "GET %s HTTP/1.1\r\n"
                                           "Host: %s\r\n"
                                           "Connection: close\r\n"
                                           "Accept: application/json,application/octet-stream\r\n"
                                           "\r\n",
                                           path, firmwareHost);
        if (requestLength <= 0 || static_cast<size_t>(requestLength) >= sizeof(request)) {
            return "官网请求路径过长";
        }
        client.print(request);

        char line[160];
        if (!readLine(line, sizeof(line))) return "官网响应为空";
        int status = 0;
        if (sscanf(line, "HTTP/%*d.%*d %d", &status) != 1) return "官网响应格式错误";
        if (status != 200) return "官网更新服务返回异常";

        size_t contentLength = 0;
        bool chunked = false;
        for (int i = 0; i < 32; ++i) {
            if (!readLine(line, sizeof(line))) return "官网响应头不完整";
            if (!line[0]) break;
            if (strncasecmp(line, "Content-Length:", 15) == 0) {
                contentLength = static_cast<size_t>(strtoul(line + 15, nullptr, 10));
            } else if (strncasecmp(line, "Transfer-Encoding:", 18) == 0 &&
                       strcasestr(line + 18, "chunked")) {
                chunked = true;
            }
        }
        if (chunked) return "官网响应使用了不支持的传输编码";
        if (!contentLength) return "官网响应缺少固件大小";
        remaining = contentLength;
        Serial.printf("ONLINE begin status=%d len=%u\n", status, static_cast<unsigned>(contentLength));
        return nullptr;
    }

    bool read(uint8_t *bytes, size_t size) {
        size_t got = 0;
        while (got < size && remaining) {
            const size_t wanted = std::min(size - got, remaining);
            const int count = client.readBytes(bytes + got, wanted);
            if (count <= 0) return false;
            got += static_cast<size_t>(count);
            remaining -= static_cast<size_t>(count);
        }
        return got == size;
    }

  private:
    bool readLine(char *line, size_t capacity) {
        const size_t count = client.readBytesUntil('\n', line, capacity - 1);
        if (!count) return false;
        line[count] = '\0';
        if (line[count - 1] == '\r') line[count - 1] = '\0';
        return true;
    }
};

const char *getText(const char *path, String &payload) {
    HttpBody body;
    const char *error = body.begin(path);
    if (error) return error;
    const size_t length = body.remaining;
    if (length > maxManifestBytes) return "官网固件信息过大";

    char *text = static_cast<char *>(malloc(length + 1));
    if (!text) return "内存不足，无法读取官网固件信息";
    if (!body.read(reinterpret_cast<uint8_t *>(text), length)) {
        free(text);
        return "读取官网固件信息失败";
    }
    text[length] = '\0';
    payload = text;
    free(text);
    if (!payload.length()) return "官网固件信息为空";
    return nullptr;
}

struct DownloadContext {
    HttpBody *body;
};

int readDownload(void *context, uint8_t *bytes, size_t size) {
    auto &download = *static_cast<DownloadContext *>(context);
    return download.body->read(bytes, size) ? static_cast<int>(size) : -1;
}

}  // namespace

const char *fetchOnlineFirmware(OnlineFirmwareInfo &info) {
    String payload;
    const char *error = getText(manifestPath, payload);
    if (!error) error = parseManifest(payload.c_str(), info);
    return error;
}

const char *installOnlineFirmware(bool (*busy)(), FirmwareUpdateIndicator indicator,
                                  FirmwareUpdateFrameHook pauseFrames,
                                  FirmwareUpdateFrameHook resumeFrames) {
    if (WiFi.status() != WL_CONNECTED) return "设备尚未连接 Wi-Fi，无法在线更新";
    OnlineFirmwareInfo info;
    if (const char *error = fetchOnlineFirmware(info)) return error;
    if (strcmp(info.version, pianoGlintVersion) <= 0) return "当前已经是最新版本";

    char path[160];
    const int pathLength = snprintf(path, sizeof(path), "%s%s", firmwarePathPrefix, info.file);
    if (pathLength <= 0 || static_cast<size_t>(pathLength) >= sizeof(path)) return "官网固件路径过长";

    HttpBody body;
    const char *error = body.begin(path);
    if (error) return error;
    if (body.remaining != info.size) return "官网固件大小与清单不一致";

    DownloadContext download{&body};
    return installS3Firmware(info.size, readDownload, &download, busy, indicator, info.sha256, pauseFrames,
                            resumeFrames);
}
