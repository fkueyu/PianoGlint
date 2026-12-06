// Internal interface shared by the split web server modules: the document
// paths and persistence helpers used by more than one translation unit.
#pragma once

#include <Arduino.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <esp_http_server.h>
#include <array>
#include <fcntl.h>
#include <unistd.h>
#include <cstring>
#include <memory>
#include "storage_paths.h"
#include "web_config.h"
#include "web_server.h"

using namespace pianoglint;

constexpr size_t maxBody = 4096;
constexpr uint32_t connectTimeout = 20000;
constexpr uint32_t apGracePeriod = 60000;
constexpr uint32_t transitionDelay = 200;
constexpr uint32_t firmwareTicketLifetime = 45000;
constexpr const char *apName = "PianoGlint";
constexpr const char *apPassword = "88888888";
// mDNS publishes one fixed name on the access point and the home network, so
// the management page stays reachable when the router hands out a new address.
constexpr const char *mdnsName = "pianoglint";
constexpr const char *mdnsHost = "pianoglint.local";
constexpr const char *mdnsHostPort = "pianoglint.local:80";

using storage::DocumentPaths;
using storage::sceneFiles;
using storage::settingsFiles;
using storage::wifiFiles;

inline bool elapsed(uint32_t now, uint32_t since, uint32_t duration) {
  return now - since >= duration;
}

// Upload helpers shared by the library and firmware handlers.
inline int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

inline bool uploadName(httpd_req_t *request, char (&name)[97]) {
  char encoded[320]{};
  if (httpd_req_get_hdr_value_str(request, "X-PGL-Name", encoded, sizeof(encoded)) != ESP_OK) return false;
  size_t pos = 0;
  for (size_t i = 0; encoded[i]; ++i) {
    unsigned char c = encoded[i];
    if (c == '%') {
      if (!encoded[i + 1] || !encoded[i + 2]) return false;
      const int high = hexDigit(encoded[i + 1]), low = hexDigit(encoded[i + 2]);
      if (high < 0 || low < 0) return false;
      c = (high << 4) | low;
      i += 2;
    }
    if (c < 32 || c == 127 || c == '/' || c == '\\' || pos + 1 >= sizeof(name)) return false;
    name[pos++] = c;
  }
  name[pos] = 0;
  return pos > 0;
}

struct UploadRequest {
  httpd_req_t *request;
  uint32_t started;
  uint32_t timeout = 20000;
};

inline int readUpload(void *context, uint8_t *bytes, size_t size) {
  const auto &upload = *static_cast<UploadRequest *>(context);
  if (elapsed(millis(), upload.started, upload.timeout)) return -1;
  return httpd_req_recv(upload.request, reinterpret_cast<char *>(bytes), size);
}

// Route handlers implemented in the split modules.
esp_err_t downloadRecording(httpd_req_t *request, const cJSON *entry = nullptr);
esp_err_t previewSong(httpd_req_t *request, const cJSON *entry);
esp_err_t exportLibrary(httpd_req_t *request, const cJSON *body);
esp_err_t restoreLibrary(httpd_req_t *request, const char *host);
esp_err_t uploadSong(httpd_req_t *request, const char *host);
esp_err_t prepareFirmwareUpdate(httpd_req_t *request, const cJSON *body);
esp_err_t firmwareUpdateStatus(httpd_req_t *request, const cJSON *body);
esp_err_t checkFirmwareUpdate(httpd_req_t *request, const cJSON *body);
esp_err_t startFirmwareUpdate(httpd_req_t *request, const cJSON *body);
esp_err_t uploadFirmware(httpd_req_t *request, const char *host);

// HTTP response plumbing shared by the route handlers.
void responseHeaders(httpd_req_t *request);
esp_err_t jsonResponse(httpd_req_t *request, Json response, const char *status = "200 OK");
esp_err_t errorResponse(httpd_req_t *request, const char *status, const char *message);
bool localHost(httpd_req_t *request, char (&host)[24]);
bool allowedMutation(httpd_req_t *request, const char *host);
bool jsonContentType(httpd_req_t *request);

extern bool mounted;
bool busy();
bool performanceBusy();
extern WebHooks hooks;

// Settings and scene documents (web_settings.cpp).
extern const char *settingsSource;
extern Json current;
extern Json saved;
extern Json sceneDocument;
extern Json savedScenes;
extern uint32_t scenesRevision;
extern bool settingsPrimaryValid;

struct SavedSettings {
  Json config = own(nullptr);
  Json groups = own(nullptr);
};
SavedSettings readSettings(const char *path);
bool persistSettings(const cJSON *config, const cJSON *groups);
bool scenesDirty();
Json configStatus();
Json sceneStatus();
const char *storeScenes(const cJSON *body);
const char *activate(Json candidate, Json candidateScenes = own(nullptr));
const char *applySceneConfig(const cJSON *sceneConfig, const cJSON *settings);
Json readScenes(const char *path);
SceneBank sceneBank(const cJSON *sceneConfig, const cJSON *settings, cJSON *names = nullptr);
LightAppearance parseAppearance(const cJSON *config);
extern SemaphoreHandle_t wifiMutex;

struct WifiLock {
  WifiLock() { xSemaphoreTake(wifiMutex, portMAX_DELAY); }
  ~WifiLock() { xSemaphoreGive(wifiMutex); }
};

inline Json readDocument(const char *path, size_t limit = maxBody) {
  if (!mounted || !LittleFS.exists(path)) return own(nullptr);
  File file = LittleFS.open(path, FILE_READ);
  const size_t length = file.size();
  if (!file || !length || length > limit) return own(nullptr);
  auto buffer = std::unique_ptr<char[]>(new (std::nothrow) char[length]);
  if (!buffer || file.read(reinterpret_cast<uint8_t *>(buffer.get()), length) != length) return own(nullptr);
  return parse(buffer.get(), length);
}

inline bool validVersion(const cJSON *value) {
  return cJSON_IsObject(value) && integer(get(value, "version"), 1, 1);
}


inline bool writePending(const char *path, const cJSON *value, size_t limit) {
  auto encoded = std::unique_ptr<char, decltype(&cJSON_free)>(cJSON_PrintUnformatted(value), cJSON_free);
  if (!encoded) return false;
  const size_t length = strlen(encoded.get());
  if (length > limit) return false;
  char fullPath[64];
  snprintf(fullPath, sizeof(fullPath), "/littlefs%s", path);
  const int fd = open(fullPath, O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) return false;
  const bool written = write(fd, encoded.get(), length) == static_cast<ssize_t>(length) && fsync(fd) == 0;
  const bool closed = close(fd) == 0;
  return written && closed;
}

inline bool persist(const DocumentPaths &paths, const cJSON *value, bool primaryValid, size_t limit = maxBody) {
  if (!mounted || !value || !writePending(paths.pending, value, limit)) return false;
  // Both renames are atomic on LittleFS. Keep a known-good backup if a
  // previous write was interrupted or the primary is unreadable.
  if (primaryValid && !LittleFS.rename(paths.primary, paths.backup)) return false;
  return LittleFS.rename(paths.pending, paths.primary);
}

// Wi-Fi state, credentials and scan results.
struct Credentials {
  char ssid[33]{};
  char password[64]{};

  explicit operator bool() const { return ssid[0] != '\0'; }
  bool operator==(const Credentials &other) const {
    return strcmp(ssid, other.ssid) == 0 && strcmp(password, other.password) == 0;
  }
};

enum class WifiState { Idle, Queued, Connecting, Saving, Connected, Error };

constexpr const char *wifiStates[]{"idle", "queued", "connecting", "saving", "connected", "error"};

enum class ScanState { Idle, Queued, Running, Ready, Failed };

struct ScanResult {
  char ssid[33]{};
  int32_t rssi = 0;
  bool secure = false;
};

struct WifiSettings {
  Credentials saved;
  Credentials pending;
  WifiState state = WifiState::Idle;
  ScanState scan = ScanState::Idle;
  std::array<ScanResult, 16> results{};
  size_t resultCount = 0;
  uint32_t started = 0;
  uint32_t apOpenedAt = 0;
  uint32_t retryDelay = 0;
  uint32_t retryAt = 0;
  uint32_t forgetAt = 0;
  uint32_t offAt = 0;
  uint32_t apRetryAt = 0;
  uint8_t failures = 0;
  bool ap = false;
  bool closeAp = false;
  bool applyingForget = false;
  bool shuttingDown = false;
  char target[33]{};
  const char *error = nullptr;
};

extern WifiSettings wifi;

bool readWifi(const char *path, Credentials &output);
bool startMdns();
bool enableAp();
void queueWifi(const Credentials &candidate, uint32_t now);
bool wifiConnecting();
bool pollWifi();
void wifiStatus(cJSON *out);
const char *wifiAction(const char *action, const cJSON *body, cJSON *out);
