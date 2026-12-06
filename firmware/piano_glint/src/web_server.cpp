// HTTP request handling and the device REST API.
#include "web_internal.h"
#include "web_server.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <array>
#include <esp_http_server.h>
#include <esp_partition.h>
#include <esp_random.h>
#include <fcntl.h>
#include <lwip/sockets.h>
#include <unistd.h>

#include "web_config.h"
#include "management_ui.h"
#include "control_panel_ui.h"
#include "settings_backup.h"
#include "firmware_update.h"
#include "firmware_update_image.h"
#include "onboard_led.h"

bool mounted = false;
SemaphoreHandle_t wifiMutex = nullptr;
WebHooks hooks{};
char token[33]{};

bool busy() { return hooks.busy && hooks.busy(); }
bool performanceBusy() { return hooks.performanceBusy ? hooks.performanceBusy() : busy(); }

void responseHeaders(httpd_req_t *request) {
  httpd_resp_set_hdr(request, "Cache-Control", "no-store");
  httpd_resp_set_hdr(request, "X-Content-Type-Options", "nosniff");
  httpd_resp_set_hdr(request, "Content-Security-Policy", "frame-ancestors 'none'");
  httpd_resp_set_hdr(request, "Referrer-Policy", "no-referrer");
}

esp_err_t jsonResponse(httpd_req_t *request, Json response, const char *status) {
  auto text = std::unique_ptr<char, decltype(&cJSON_free)>(
      response ? cJSON_PrintUnformatted(response.get()) : nullptr, cJSON_free);
  responseHeaders(request);
  httpd_resp_set_status(request, text ? status : "503 Service Unavailable");
  httpd_resp_set_type(request, "application/json; charset=utf-8");
  return httpd_resp_sendstr(request, text ? text.get() : "{\"error\":\"可用内存不足，请重试\"}");
}

esp_err_t errorResponse(httpd_req_t *request, const char *status, const char *message) {
  auto response = object();
  if (response && !cJSON_AddStringToObject(response.get(), "error", message)) response.reset();
  return jsonResponse(request, std::move(response), status);
}

bool localHost(httpd_req_t *request, char (&host)[24]) {
  // Require the actual local destination address to prevent DNS rebinding.
  if (httpd_req_get_hdr_value_str(request, "Host", host, sizeof(host)) != ESP_OK) return false;
  // The published mDNS name always resolves to this device, so it cannot be
  // rebound to another host.
  if (strcmp(host, mdnsHost) == 0 || strcmp(host, mdnsHostPort) == 0) return true;
  sockaddr_storage local{};
  socklen_t length = sizeof(local);
  if (getsockname(httpd_req_to_sockfd(request), reinterpret_cast<sockaddr *>(&local), &length) != 0) return false;
  in_addr ipv4{};
  if (local.ss_family == AF_INET) {
    ipv4 = reinterpret_cast<const sockaddr_in *>(&local)->sin_addr;
#if CONFIG_LWIP_IPV6
  } else if (local.ss_family == AF_INET6) {
    const auto &mapped = reinterpret_cast<const sockaddr_in6 *>(&local)->sin6_addr;
    if (!IN6_IS_ADDR_V4MAPPED(&mapped)) return false;
    memcpy(&ipv4, &mapped.s6_addr[12], sizeof(ipv4));
#endif
  } else {
    return false;
  }
  char address[INET_ADDRSTRLEN]{};
  if (!inet_ntop(AF_INET, &ipv4, address, sizeof(address))) return false;
  char withPort[24];
  snprintf(withPort, sizeof(withPort), "%s:80", address);
  return strcmp(host, address) == 0 || strcmp(host, withPort) == 0;
}

bool allowedMutation(httpd_req_t *request, const char *host) {
  char supplied[sizeof(token)]{};
  if (httpd_req_get_hdr_value_str(request, "X-PGL-Token", supplied, sizeof(supplied)) != ESP_OK) return false;
  unsigned difference = 0;
  for (size_t i = 0; i < sizeof(token); ++i) difference |= supplied[i] ^ token[i];
  if (difference) return false;
  char origin[40]{};
  esp_err_t result = httpd_req_get_hdr_value_str(request, "Origin", origin, sizeof(origin));
  if (result == ESP_ERR_NOT_FOUND) return true;
  if (result != ESP_OK) return false;
  char expected[40];
  snprintf(expected, sizeof(expected), "http://%s", host);
  if (strcmp(origin, expected) == 0) return true;
  if (char *port = strrchr(expected + strlen("http://"), ':')) {
    *port = '\0';
    return strcmp(origin, expected) == 0;
  }
  return false;
}

bool jsonContentType(httpd_req_t *request) {
  char type[64];
  if (httpd_req_get_hdr_value_str(request, "Content-Type", type, sizeof(type)) != ESP_OK) return false;
  if (char *parameters = strchr(type, ';')) *parameters = '\0';
  size_t length = strlen(type);
  while (length && (type[length - 1] == ' ' || type[length - 1] == '\t')) type[--length] = '\0';
  return strcasecmp(type, "application/json") == 0;
}

namespace {

using namespace pianoglint;

httpd_handle_t server = nullptr;



bool emptyPartition() {
  const esp_partition_t *partition = esp_partition_find_first(
      ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "spiffs");
  if (!partition) return false;
  std::array<uint8_t, 1024> buffer{};
  for (size_t offset = 0; offset < partition->size; offset += buffer.size()) {
    const size_t length = std::min<size_t>(buffer.size(), partition->size - offset);
    if (esp_partition_read(partition, offset, buffer.data(), length) != ESP_OK) return false;
    for (size_t i = 0; i < length; ++i) {
      if (buffer[i] != 0xff) return false;
    }
    if ((offset & 0x3fff) == 0) vTaskDelay(1);
  }
  return true;
}

void deviceStatus(cJSON *out) {
  if (hooks.deviceStatus) hooks.deviceStatus(out);
  cJSON_AddBoolToObject(out, "storage_ready", mounted);
  cJSON_AddStringToObject(out, "settings_source", settingsSource);
  cJSON_AddNumberToObject(out, "firmware_max_bytes", mounted ? firmwareUpdateCapacity() : 0);
}

bool managementPrefersEnglish(httpd_req_t *request) {
  char cookie[256];
  if (httpd_req_get_hdr_value_str(request, "Cookie", cookie, sizeof(cookie)) == ESP_OK) {
    const char *key = "pianoglint.lang=";
    if (const char *value = strstr(cookie, key)) {
      value += strlen(key);
      if (strncmp(value, "en", 2) == 0) return true;
      if (strncmp(value, "zh", 2) == 0) return false;
    }
  }
  char languages[128];
  if (httpd_req_get_hdr_value_str(request, "Accept-Language", languages, sizeof(languages)) == ESP_OK) {
    const char *zh = strstr(languages, "zh");
    const char *en = strstr(languages, "en");
    if (en && (!zh || en < zh)) return true;
  }
  return false;
}

esp_err_t getRequest(httpd_req_t *request, const char *path) {
  const bool controlPanel = strcmp(path, "/calibration") == 0 || strcmp(path, "/lighting") == 0;
  if (controlPanel || strcmp(path, "/") == 0) {
    responseHeaders(request);
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Content-Encoding", "gzip");
    const bool englishManagement = !controlPanel && managementPrefersEnglish(request);
    const auto page = controlPanel ? controlPanelPage
                                   : englishManagement ? managementPageEn : managementPage;
    const size_t pageSize = controlPanel ? controlPanelPageSize
                                         : englishManagement ? managementPageEnSize : managementPageSize;
    return httpd_resp_send(request, reinterpret_cast<const char *>(page), pageSize);
  }
  if (strcmp(path, "/api/config") == 0) return jsonResponse(request, configStatus());
  if (strcmp(path, "/api/backup") == 0) return jsonResponse(request, makeSettingsBackup(current.get(), sceneDocument.get()));
  if (strcmp(path, "/api/scenes") == 0) return jsonResponse(request, sceneStatus());

  auto response = object();
  if (!response) return jsonResponse(request, std::move(response));
  if (strcmp(path, "/api/session") == 0) {
    cJSON_AddStringToObject(response.get(), "token", token);
  } else if (strcmp(path, "/api/status") == 0) {
    deviceStatus(response.get());
  } else if (strcmp(path, "/api/dashboard") == 0) {
    cJSON *device = cJSON_AddObjectToObject(response.get(), "device");
    cJSON *network = cJSON_AddObjectToObject(response.get(), "wifi");
    cJSON *piano = cJSON_AddObjectToObject(response.get(), "piano");
    if (!device || !network || !piano) return errorResponse(request, "503 Service Unavailable", memoryError);
    deviceStatus(device);
    {
      WifiLock lock;
      wifiStatus(network);
    }
    if (hooks.pianoStatus) hooks.pianoStatus(piano);
  } else if (strcmp(path, "/api/wifi/status") == 0) {
    WifiLock lock;
    wifiStatus(response.get());
  } else if (hooks.control && (strcmp(path, "/api/midi-monitor") == 0 || strcmp(path, "/api/piano/key") == 0 ||
                               strcmp(path, "/api/device/led") == 0)) {
    if (const char *error = hooks.control(path, nullptr, response.get()))
      return errorResponse(request, "503 Service Unavailable", error);
  } else if (strcmp(path, "/api/piano/status") == 0) {
    if (hooks.pianoStatus) hooks.pianoStatus(response.get());
  } else {
    return errorResponse(request, "404 Not Found", "页面不存在");
  }
  return jsonResponse(request, std::move(response));
}

const char *updateConfig(const char *path, const cJSON *body) {
  if (strcmp(path, "/api/save") == 0) {
    if (size(body)) return "保存使用当前预览配置，请发送空对象";
    if (busy()) return "请先停止练琴并退出模式，再保存配置";
    if (!mounted) return "设备存储不可用，灯光预览无法保存";
    // Persist first: holding the snapshots across the backup document's own
    // clone exhausts the internal heap, which resets the device mid-save.
    if (!persistSettings(current.get(), sceneDocument.get())) return "写入配置失败，请重试";
    auto copy = clone(current.get());
    if (!copy) return memoryError;
    auto groupCopy = clone(sceneDocument.get());
    if (!groupCopy) return memoryError;
    saved = std::move(copy);
    savedScenes = std::move(groupCopy);
    settingsSource = "saved";
    onboardLedPulse();
    return nullptr;
  }
  if (strcmp(path, "/api/revert") == 0) {
    if (size(body)) return "请求参数无效";
    auto restoredScenes = clone(savedScenes.get());
    if (!restoredScenes) return memoryError;
    return activate(clone(saved.get()), std::move(restoredScenes));
  }
  if (strcmp(path, "/api/reset") == 0) {
    if (size(body)) return "请求参数无效";
    return activate(defaults());
  }
  if (strcmp(path, "/api/import") == 0) {
    Json candidate = own(nullptr), groups = own(nullptr);
    if (const char *error = decodeSettingsBackup(body, candidate, groups)) return error;
    return activate(std::move(candidate), std::move(groups));
  }

  auto candidate = clone(current.get());
  if (!candidate) return memoryError;
  if (strcmp(path, "/api/presets/store") == 0) {
    if (const char *error = storePreset(candidate.get(), body)) return error;
    if (const char *error = applySceneConfig(sceneDocument.get(), candidate.get())) return error;
    current = std::move(candidate);
    return nullptr;
  }
  if (strcmp(path, "/api/presets/delete") == 0) {
    if (const char *error = removePreset(candidate.get(), body)) return error;
    if (const char *error = applySceneConfig(sceneDocument.get(), candidate.get())) return error;
    current = std::move(candidate);
    return nullptr;
  }
  if (const char *error = merge(candidate.get(), body)) return error;
  if (const char *error = validate(candidate.get())) return error;
  return activate(std::move(candidate));
}

bool pathMatches(const char *path, std::initializer_list<const char *> options) {
  for (const char *option : options) {
    if (strcmp(path, option) == 0) return true;
  }
  return false;
}

esp_err_t postRequest(httpd_req_t *request, const char *path, const char *host) {
  if (strcmp(path, "/api/library/upload") == 0) return uploadSong(request, host);
  if (strcmp(path, "/api/library/restore") == 0) return restoreLibrary(request, host);
  if (strcmp(path, "/api/firmware/upload") == 0) return uploadFirmware(request, host);
  const size_t length = request->content_len;
  const bool importing = strcmp(path, "/api/import") == 0;
  if (length > (importing ? maxSettingsBackupBytes : maxBody)) {
    errorResponse(request, "413 Content Too Large", importing ? "备份文件最大 8 KB" : "请求内容最大 4 KB");
    return ESP_FAIL;  // close the session without accepting its oversized body
  }
  if (!allowedMutation(request, host)) {
    errorResponse(request, "403 Forbidden", "请刷新设备页面后重试");
    return ESP_FAIL;
  }
  if (!jsonContentType(request)) {
    errorResponse(request, "400 Bad Request", "请求需要 JSON 格式");
    return ESP_FAIL;
  }
  if (!length) return errorResponse(request, "400 Bad Request", "请求需要 JSON 对象");
  auto bytes = std::unique_ptr<char[]>(new (std::nothrow) char[length]);
  if (!bytes) return errorResponse(request, "503 Service Unavailable", memoryError);
  size_t received = 0;
  const uint32_t started = millis();
  while (received != length) {
    const int result = httpd_req_recv(request, bytes.get() + received, length - received);
    if (result <= 0 || elapsed(millis(), started, 5000)) {
      errorResponse(request, "408 Request Timeout", "接收请求超时，请重试");
      return ESP_FAIL;
    }
    received += result;
  }
  auto body = parse(bytes.get(), length);
  if (!cJSON_IsObject(body.get())) return errorResponse(request, "400 Bad Request", "请求需要有效的 JSON 对象");

  if (strcmp(path, "/api/firmware/prepare") == 0) return prepareFirmwareUpdate(request, body.get());
  if (strcmp(path, "/api/firmware/status") == 0) return firmwareUpdateStatus(request, body.get());
  if (strcmp(path, "/api/firmware/check") == 0) return checkFirmwareUpdate(request, body.get());
  if (strcmp(path, "/api/firmware/online") == 0) return startFirmwareUpdate(request, body.get());

  if (pathMatches(path, {"/api/preview", "/api/save", "/api/revert", "/api/reset", "/api/import",
                         "/api/presets/store", "/api/presets/delete"})) {
    if (const char *error = updateConfig(path, body.get())) return errorResponse(request, "400 Bad Request", error);
    return jsonResponse(request, configStatus());
  }
  if (strcmp(path, "/api/record/download") == 0) {
    if (size(body.get())) return errorResponse(request, "400 Bad Request", "请求参数无效");
    return downloadRecording(request);
  }

  if (strcmp(path, "/api/library/download") == 0) return downloadRecording(request, body.get());
  if (strcmp(path, "/api/library/backup") == 0) return exportLibrary(request, body.get());
  if (strcmp(path, "/api/library/preview") == 0) return previewSong(request, body.get());
  if (strcmp(path, "/api/scenes") == 0) {
    if (const char *error = storeScenes(body.get())) return errorResponse(request, "400 Bad Request", error);
    return jsonResponse(request, sceneStatus());
  }
  if (strcmp(path, "/api/scenes/next") == 0) {
    if (size(body.get()) || !hooks.control) return errorResponse(request, "400 Bad Request", "请求参数无效");
    if (const char *error = hooks.control(path, body.get(), nullptr))
      return errorResponse(request, "400 Bad Request", error);
    return jsonResponse(request, sceneStatus());
  }

  auto response = object();
  if (!response) return jsonResponse(request, std::move(response));
  const char *error = nullptr;
  if (pathMatches(path, {"/api/wifi/scan", "/api/wifi/connect", "/api/wifi/retry", "/api/wifi/forget", "/api/wifi/off"})) {
    error = wifiAction(path + strlen("/api/wifi/"), body.get(), response.get());
  } else if (pathMatches(path, {"/api/library/list", "/api/library/rename", "/api/library/delete",
                                "/api/library/play", "/api/library/follow", "/api/library/stop", "/api/library/restart",
                                "/api/library/practice", "/api/library/review", "/api/library/presets"}) && hooks.control) {
    error = hooks.control(path, body.get(), response.get());
  } else if (pathMatches(path, {"/api/test", "/api/device/led", "/api/control/clear", "/api/control/stop-sound",
                                "/api/piano/retry", "/api/piano/pause", "/api/piano/forget",
                                "/api/record/start", "/api/record/stop", "/api/record/discard"})) {
    if (!hooks.control) return errorResponse(request, "404 Not Found", "接口不存在");
    if (strcmp(path, "/api/test") == 0) {
      const auto layout = get(body.get(), "layout");
      const auto standby = get(body.get(), "standby");
      const auto palette = get(body.get(), "palette");
      const auto channels = get(body.get(), "channels");
      const auto keyboard = get(body.get(), "keyboard");
      const auto flag = layout ? layout : standby ? standby : palette ? palette : channels ? channels : keyboard;
      const bool previewOnly = layout || standby || (palette && size(body.get()) == 1);
      const bool valid = previewOnly ? size(body.get()) == 1 && cJSON_IsBool(flag) :
          size(body.get()) == (palette || channels || keyboard ? 2 : 1) &&
          (!(palette || channels || keyboard) || cJSON_IsBool(flag)) &&
          integer(get(body.get(), "note"), 21, 108);
      if (!valid) {
        return errorResponse(request, "400 Bad Request", "请选择有效的测试琴键");
      }
    } else if (strcmp(path, "/api/record/discard") == 0) {
      if (size(body.get()) != 1 || !integer(get(body.get(), "take"), 1, INT32_MAX))
        return errorResponse(request, "400 Bad Request", "请求参数无效");
    } else if (strcmp(path, "/api/device/led") == 0) {
      // The control handler validates the pin/level or the test flag.
    } else if (size(body.get())) {
      return errorResponse(request, "400 Bad Request", "请求参数无效");
    }
    error = hooks.control(path, body.get(), response.get());
  } else {
    return errorResponse(request, "404 Not Found", "接口不存在");
  }
  return error ? errorResponse(request, "400 Bad Request", error) : jsonResponse(request, std::move(response));
}

esp_err_t handleRequest(httpd_req_t *request) {
  char host[24];
  if (!localHost(request, host)) {
    errorResponse(request, "403 Forbidden", "请使用设备的 IP 地址访问");
    return ESP_FAIL;
  }
  char path[96];
  const size_t length = strcspn(request->uri, "?");
  if (!length || length >= sizeof(path)) return errorResponse(request, "404 Not Found", "页面不存在");
  memcpy(path, request->uri, length);
  path[length] = '\0';
  if (request->method == HTTP_GET) return getRequest(request, path);
  return postRequest(request, path, host);
}

bool startHttp() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.stack_size = 8192;
  config.task_priority = 2;
  config.core_id = 0;
  config.max_open_sockets = 4;
  config.max_req_hdr_len = 2048;
  config.max_uri_len = 96;
  config.recv_wait_timeout = 8;
  config.send_wait_timeout = 8;
  config.lru_purge_enable = true;
  config.uri_match_fn = httpd_uri_match_wildcard;
  if (httpd_start(&server, &config) != ESP_OK) {
    Serial0.println("WEB_START_FAILED");
    return false;
  }
  for (const auto method : {HTTP_GET, HTTP_POST}) {
    httpd_uri_t route{};
    route.uri = "/*";
    route.method = method;
    route.handler = handleRequest;
    if (httpd_register_uri_handler(server, &route) != ESP_OK) {
      httpd_stop(server);
      server = nullptr;
      Serial0.println("WEB_ROUTE_FAILED");
      return false;
    }
  }
  {
    WifiLock lock;
    Serial0.printf("WEB_READY ap=%s storage=%d\n", wifi.ap ? WiFi.softAPIP().toString().c_str() : "-",
                   static_cast<int>(mounted));
  }
  return true;
}

void manage(void *) {
  mounted = LittleFS.begin();
  if (!mounted && emptyPartition()) mounted = LittleFS.begin(true);
  if (hooks.storageReady) hooks.storageReady(mounted);

  auto stored = readSettings(settingsFiles.primary);
  settingsPrimaryValid = bool(stored.config);
  if (stored.config) {
    settingsSource = "saved";
  } else {
    stored = readSettings(settingsFiles.backup);
    if (stored.config) settingsSource = "backup";
  }
  current = std::move(stored.config);
  if (!current) current = defaults();
  sceneDocument = std::move(stored.groups);
  if (!sceneDocument) sceneDocument = readScenes(sceneFiles.primary);
  if (!sceneDocument) sceneDocument = readScenes(sceneFiles.backup);
  if (!sceneDocument) sceneDocument = normalizeSceneDocument(parse(R"({"pedal":0,"names":[]})"));
  if (current && hooks.applyConfig) {
    const auto bank = sceneBank(selectedSceneGroup(sceneDocument.get()), current.get());
    if (const char *error = hooks.applyConfig(current.get(), true, &bank)) log_w("S3 light config: %s", error);
  }
  saved = clone(current.get());
  savedScenes = clone(sceneDocument.get());
  const bool settingsReady = current && saved && sceneDocument && savedScenes;
  if (!settingsReady) log_e("S3 Web settings unavailable; initial allocation failed");

  WiFi.persistent(false);
  WiFi.mode(WIFI_AP_STA);
  WiFi.setAutoReconnect(false);
  enableAp();
  startMdns();
  if (!readWifi(wifiFiles.primary, wifi.saved)) readWifi(wifiFiles.backup, wifi.saved);
  if (wifi.saved) queueWifi(wifi.saved, millis());
  uint8_t entropy[(sizeof(token) - 1) / 2];
  esp_fill_random(entropy, sizeof(entropy));
  for (size_t i = 0; i < sizeof(entropy); ++i) snprintf(token + i * 2, 3, "%02x", entropy[i]);

  bool running = startHttp();
  uint32_t lastAttempt = millis();
  const uint32_t startup = lastAttempt;
  bool checkedFirmware = false;
  while (pollWifi()) {
    if (!running && elapsed(millis(), lastAttempt, 5000)) {
      running = startHttp();
      lastAttempt = millis();
    }
    if (!checkedFirmware) {
      bool networkReady;
      {
        WifiLock lock;
        networkReady = wifi.ap || wifi.state == WifiState::Connected;
      }
      const bool healthy = running && mounted && settingsReady && networkReady;
      if (healthy || elapsed(millis(), startup, 25000)) {
        checkedFirmware = true;
        finishFirmwareStartup(healthy);
      }
    }
    delay(25);
  }
  if (server) httpd_stop(server);
  WiFi.mode(WIFI_OFF);
  current.reset();
  saved.reset();
  sceneDocument.reset();
  savedScenes.reset();
  Serial0.println("WEB_STOPPED");
  vTaskDelete(nullptr);
}


}  // namespace

bool startS3Web(const WebHooks &callbacks) {
  if (wifiMutex) return false;
  hooks = callbacks;
  wifiMutex = xSemaphoreCreateMutex();
  if (!wifiMutex) return false;
  if (xTaskCreatePinnedToCore(manage, "pgl-manage", 8192, nullptr, 1, nullptr, 0) == pdPASS) return true;
  vSemaphoreDelete(wifiMutex);
  wifiMutex = nullptr;
  return false;
}

