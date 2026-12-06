// Wi-Fi provisioning: saved credentials, fallback access point, scanning and
// state reporting. Split out of web_server.cpp; the interface is web_internal.h.
#include "web_internal.h"

#include <ESPmDNS.h>

WifiSettings wifi;
bool mdnsReady = false;

const char *credentials(const cJSON *value, Credentials &output) {
  const char *ssid = string(get(value, "ssid"));
  const char *password = string(get(value, "password"));
  if (!ssid || !password) return "请填写 Wi-Fi 名称和密码";
  const size_t ssidLength = strlen(ssid);
  const size_t passwordLength = strlen(password);
  if (!ssidLength || ssidLength > 32 || utf8Length(ssid, ssidLength) < 1) return "Wi-Fi 名称需要 1–32 字节";
  if ((passwordLength && passwordLength < 8) || passwordLength > 63 ||
      utf8Length(password, passwordLength) < 0) return "密码需要 8–63 字节；开放网络请留空";
  memcpy(output.ssid, ssid, ssidLength + 1);
  memcpy(output.password, password, passwordLength + 1);
  return nullptr;
}

bool readWifi(const char *path, Credentials &output) {
  auto doc = readDocument(path);
  if (!validVersion(doc.get())) return false;
  if (flag(doc.get(), "forgotten")) {
    output = Credentials{};
    return true;
  }
  return credentials(doc.get(), output) == nullptr;
}

bool saveWifi(const Credentials &candidate) {
  auto value = object();
  if (!value || !cJSON_AddNumberToObject(value.get(), "version", 1)) return false;
  if (candidate) {
    if (!cJSON_AddStringToObject(value.get(), "ssid", candidate.ssid) ||
        !cJSON_AddStringToObject(value.get(), "password", candidate.password)) return false;
  } else if (!cJSON_AddBoolToObject(value.get(), "forgotten", true)) {
    return false;
  }
  Credentials previous;
  return persist(wifiFiles, value.get(), readWifi(wifiFiles.primary, previous));
}

bool startMdns() {
  if (mdnsReady) return true;
  if (!MDNS.begin(mdnsName)) {
    Serial0.println("MDNS_FAILED");
    return false;
  }
  MDNS.setInstanceName("PianoGlint");
  if (!MDNS.addService("http", "tcp", 80)) Serial0.println("MDNS_SERVICE_FAILED");
  mdnsReady = true;
  Serial0.printf("MDNS_READY %s\n", mdnsHost);
  return true;
}

bool enableAp() {
  if (wifi.ap) return true;
  wifi.ap = WiFi.softAP(apName, apPassword);
  wifi.apRetryAt = millis();
  if (wifi.ap) Serial0.printf("WIFI_AP_READY ip=%s\n", WiFi.softAPIP().toString().c_str());
  return wifi.ap;
}

void queueWifi(const Credentials &candidate, uint32_t now) {
  wifi.pending = candidate;
  memcpy(wifi.target, candidate.ssid, sizeof(wifi.target));
  wifi.state = WifiState::Queued;
  wifi.started = now;
  wifi.closeAp = false;
  wifi.error = nullptr;
  wifi.retryDelay = 0;
}

void wifiFailed(const char *message, uint32_t now) {
  WiFi.disconnect(false, false);
  wifi.pending = Credentials{};
  wifi.state = WifiState::Error;
  wifi.error = message;
  wifi.closeAp = false;
  wifi.retryAt = now;
  wifi.retryDelay = wifi.saved ? std::min<uint32_t>(300000, 30000u << std::min<uint8_t>(wifi.failures, 4)) : 0;
  if (wifi.failures < 4) ++wifi.failures;
  enableAp();
}

void addScanResult(const String &ssid, int32_t rssi, bool secure) {
  if (!ssid.length() || ssid.length() > 32 || utf8Length(ssid.c_str(), ssid.length()) < 1) return;
  size_t index = 0;
  while (index < wifi.resultCount && ssid != wifi.results[index].ssid) ++index;
  if (index < wifi.resultCount) {
    if (wifi.results[index].rssi >= rssi) return;
  } else if (wifi.resultCount < wifi.results.size()) {
    ++wifi.resultCount;
  } else {
    --index;
    if (wifi.results[index].rssi >= rssi) return;
  }
  while (index > 0 && wifi.results[index - 1].rssi < rssi) {
    wifi.results[index] = wifi.results[index - 1];
    --index;
  }
  memcpy(wifi.results[index].ssid, ssid.c_str(), ssid.length() + 1);
  wifi.results[index].rssi = rssi;
  wifi.results[index].secure = secure;
}

void pollScan() {
  if (wifi.scan != ScanState::Queued && wifi.scan != ScanState::Running) return;
  const int16_t count = wifi.scan == ScanState::Queued
                        ? WiFi.scanNetworks(true, false, false, 200)
                        : WiFi.scanComplete();
  if (count == WIFI_SCAN_RUNNING) {
    wifi.scan = ScanState::Running;
    return;
  }
  wifi.resultCount = 0;
  for (int16_t i = 0; i < count && i <= UINT8_MAX; ++i) {
    addScanResult(WiFi.SSID(i), WiFi.RSSI(i), WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
  }
  WiFi.scanDelete();
  wifi.scan = count < 0 ? ScanState::Failed : ScanState::Ready;
}

bool wifiConnecting() {
  return wifi.state == WifiState::Queued || wifi.state == WifiState::Connecting || wifi.state == WifiState::Saving;
}

bool pollWifi() {
  WifiLock lock;
  const uint32_t now = millis();
  if (wifi.shuttingDown) return !elapsed(now, wifi.offAt, transitionDelay);
  if (wifi.applyingForget && elapsed(now, wifi.forgetAt, transitionDelay)) {
    wifi.applyingForget = false;
    WiFi.disconnect(false, false);
  }
  if (wifi.state != WifiState::Connected && !wifi.ap && elapsed(now, wifi.apRetryAt, 2000)) enableAp();
  pollScan();
  if (wifi.scan == ScanState::Queued || wifi.scan == ScanState::Running) return true;
  switch (wifi.state) {
    case WifiState::Queued:
      if (!busy() && !wifi.applyingForget && elapsed(now, wifi.started, transitionDelay)) {
        WiFi.disconnect(false, false);
        WiFi.begin(wifi.pending.ssid, wifi.pending.password);
        wifi.started = now;
        wifi.state = WifiState::Connecting;
      }
      break;
    case WifiState::Connecting:
    case WifiState::Saving:
      if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == wifi.pending.ssid) {
        if (!(wifi.pending == wifi.saved)) {
          if (busy()) {
            wifi.state = WifiState::Saving;
            break;
          }
          if (!saveWifi(wifi.pending)) {
            wifiFailed("Wi-Fi 已连通但保存失败，旧配置保留", now);
            break;
          }
          wifi.saved = wifi.pending;
        }
        wifi.pending = Credentials{};
        wifi.state = WifiState::Connected;
        wifi.closeAp = wifi.ap;
        wifi.apOpenedAt = now;
        wifi.failures = 0;
        Serial0.printf("WIFI_STA_READY ip=%s\n", WiFi.localIP().toString().c_str());
      } else if (elapsed(now, wifi.started, connectTimeout)) {
        wifiFailed("连接超时，请检查名称、密码与 2.4 GHz 网络", now);
      }
      break;
    case WifiState::Connected:
      if (WiFi.status() != WL_CONNECTED) {
        wifiFailed("路由器连接已断开，可重新连接或更换 Wi-Fi", now);
      } else if (wifi.closeAp && elapsed(now, wifi.apOpenedAt, apGracePeriod)) {
        if (WiFi.softAPdisconnect(true)) {
          wifi.ap = false;
          wifi.closeAp = false;
        }
      }
      break;
    case WifiState::Error:
      if (wifi.retryDelay && elapsed(now, wifi.retryAt, wifi.retryDelay) && !busy()) queueWifi(wifi.saved, now);
      break;
    case WifiState::Idle:
      break;
  }
  return true;
}

void addRemaining(cJSON *out, const char *key, uint32_t now, uint32_t start, uint32_t duration) {
  if (!duration) {
    cJSON_AddNullToObject(out, key);
  } else {
    const uint32_t passed = now - start;
    cJSON_AddNumberToObject(out, key, passed >= duration ? 0 : (duration - passed + 999) / 1000);
  }
}

void wifiStatus(cJSON *out) {
  const uint32_t now = millis();
  const bool linked = WiFi.status() == WL_CONNECTED && !wifi.applyingForget;
  cJSON_AddStringToObject(out, "state", wifiStates[static_cast<int>(wifi.state)]);
  cJSON_AddStringToObject(out, "ssid", wifi.target);
  cJSON_AddStringToObject(out, "saved_ssid", wifi.saved.ssid);
  cJSON_AddBoolToObject(out, "saved", static_cast<bool>(wifi.saved));
  if (wifi.error) cJSON_AddStringToObject(out, "error", wifi.error);
  else cJSON_AddNullToObject(out, "error");
  cJSON_AddStringToObject(out, "ip", linked ? WiFi.localIP().toString().c_str() : "");
  cJSON_AddStringToObject(out, "mdns", mdnsReady ? mdnsHost : "");
  cJSON_AddBoolToObject(out, "ap_active", wifi.ap);
  cJSON_AddStringToObject(out, "ap_ip", wifi.ap ? WiFi.softAPIP().toString().c_str() : "");
  addRemaining(out, "retry_in", now, wifi.retryAt, wifi.retryDelay);
  addRemaining(out, "ap_closes_in", now, wifi.apOpenedAt, wifi.closeAp ? apGracePeriod : 0);
}

DeviceWifiState deviceWifiState() {
  if (!wifiMutex) return DeviceWifiState::Connecting;
  WifiLock lock;
  if (wifi.state == WifiState::Connected) return DeviceWifiState::Connected;
  if (wifi.saved && !wifi.shuttingDown && wifi.failures > 0) return DeviceWifiState::Failing;
  if (wifi.state == WifiState::Queued || wifi.state == WifiState::Connecting ||
      wifi.state == WifiState::Saving) return DeviceWifiState::Connecting;
  if (wifi.ap) return DeviceWifiState::Hotspot;
  return DeviceWifiState::Connecting;
}

bool networkUnreachable() {
  // The sketch keeps running when the web task failed to start.
  if (!wifiMutex) return false;
  WifiLock lock;
  // Only a saved network the device keeps failing to reach is worth a signal;
  // a first connection attempt and a deliberate shutdown stay quiet.
  return wifi.saved && !wifi.shuttingDown && wifi.failures > 0 &&
         wifi.state != WifiState::Connected;
}

const char *wifiAction(const char *action, const cJSON *body, cJSON *out) {
  WifiLock lock;
  if (wifi.shuttingDown) return "配置服务正在关闭，请重启设备后访问";
  if (strcmp(action, "scan") == 0) {
    if (size(body)) return "请求参数无效";
    if (wifi.scan == ScanState::Ready) {
      auto rows = own(cJSON_CreateArray());
      if (!rows) return memoryError;
      for (size_t i = 0; i < wifi.resultCount; ++i) {
        auto row = object();
        const ScanResult &network = wifi.results[i];
        if (!row || !cJSON_AddStringToObject(row.get(), "ssid", network.ssid) ||
            !cJSON_AddNumberToObject(row.get(), "rssi", network.rssi) ||
            !cJSON_AddBoolToObject(row.get(), "secure", network.secure) ||
            !append(rows.get(), std::move(row))) return memoryError;
      }
      if (!set(out, "networks", std::move(rows))) return memoryError;
      wifi.scan = ScanState::Idle;
      return nullptr;
    }
    if (wifi.scan == ScanState::Failed) {
      wifi.scan = ScanState::Idle;
      return "扫描失败，请保持热点连接后重试，或手动填写网络名称";
    }
    if (wifi.scan == ScanState::Idle) {
      if (busy()) return "请先停止练琴并退出模式，再配置 Wi-Fi";
      if (wifiConnecting()) return "正在连接 Wi-Fi，请稍后扫描";
      wifi.scan = ScanState::Queued;
    }
    cJSON_AddBoolToObject(out, "pending", true);
    if (!cJSON_AddArrayToObject(out, "networks")) return memoryError;
    return nullptr;
  }
  if (strcmp(action, "off") == 0) {
    if (size(body)) return "请求参数无效";
    wifi.shuttingDown = true;
    wifi.offAt = millis();
    return nullptr;
  }
  if (busy()) return "请先停止练琴并退出模式，再配置 Wi-Fi";
  if (!mounted) return "设备存储不可用，无法保存或清除 Wi-Fi";
  if (wifi.scan == ScanState::Queued || wifi.scan == ScanState::Running) return "正在扫描 Wi-Fi，请稍后重试";
  if (strcmp(action, "connect") == 0) {
    Credentials candidate;
    if (size(body) != 2) return "请填写 Wi-Fi 名称和密码";
    if (const char *error = credentials(body, candidate)) return error;
    if (wifi.state != WifiState::Connected || !(candidate == wifi.saved)) {
      if (!enableAp()) return "无法启动配置热点，请重试";
      wifi.failures = 0;
      queueWifi(candidate, millis());
    }
  } else if (size(body)) {
    return "请求参数无效";
  } else if (strcmp(action, "retry") == 0) {
    if (!wifi.saved) return "还没有保存的 Wi-Fi";
    if (!enableAp()) return "无法启动配置热点，请重试";
    wifi.failures = 0;
    queueWifi(wifi.saved, millis());
  } else if (strcmp(action, "forget") == 0) {
    if (!enableAp()) return "无法启动配置热点，请重试";
    if (!saveWifi(Credentials{})) return "清除 Wi-Fi 配置失败，请重试";
    // Commit the empty record before removing any old credentials. A power
    // loss can retain the backup, but its contents cannot supersede the tombstone.
    for (const char *path : {wifiFiles.backup, wifiFiles.pending}) {
      if (LittleFS.exists(path)) LittleFS.remove(path);
    }
    wifi.saved = Credentials{};
    wifi.pending = Credentials{};
    wifi.state = WifiState::Idle;
    wifi.target[0] = '\0';
    wifi.retryDelay = 0;
    wifi.closeAp = false;
    wifi.error = nullptr;
    wifi.applyingForget = true;
    wifi.forgetAt = millis();
  }
  wifiStatus(out);
  return nullptr;
}
