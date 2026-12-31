// Firmware update endpoints: single-use ticket, prepare, status and upload.
// Split out of web_server.cpp; the interface is web_internal.h.
#include "web_internal.h"

#include "firmware_update_image.h"
#include "firmware_version.h"
#include "online_update.h"

// The HTTP worker owns the single-use update ticket.
struct FirmwareTicket {
  char value[33]{};
  uint32_t created = 0;
  size_t size = 0;
} firmwareTicket;

bool activeFirmwareTicket() {
  return firmwareTicket.value[0] && !elapsed(millis(), firmwareTicket.created, firmwareTicketLifetime);
}

bool matchesFirmwareTicket(const char *value) {
  return value && activeFirmwareTicket() && strcmp(value, firmwareTicket.value) == 0;
}

esp_err_t prepareFirmwareUpdate(httpd_req_t *request, const cJSON *body) {
  const size_t capacity = mounted ? firmwareUpdateCapacity() : 0;
  if (!capacity) return errorResponse(request, "503 Service Unavailable", "设备当前无法进行固件更新");
  if (size(body) != 1 || !integer(get(body, "size"), firmwareImagePrefixSize, capacity))
    return errorResponse(request, "400 Bad Request", "固件文件大小无效");
  if (performanceBusy()) return errorResponse(request, "409 Conflict", "请先停止录音、曲目播放或跟弹");
  FirmwareTicket next;
  uint8_t entropy[(sizeof(next.value) - 1) / 2];
  esp_fill_random(entropy, sizeof(entropy));
  for (size_t i = 0; i < sizeof(entropy); ++i) snprintf(next.value + i * 2, 3, "%02x", entropy[i]);
  next.created = millis();
  next.size = number(body, "size");
  auto response = object();
  if (!response || !cJSON_AddStringToObject(response.get(), "ticket", next.value) ||
      !cJSON_AddNumberToObject(response.get(), "expires_ms", firmwareTicketLifetime))
    return errorResponse(request, "503 Service Unavailable", memoryError);
  const esp_err_t result = jsonResponse(request, std::move(response));
  if (result == ESP_OK) firmwareTicket = next;
  return result;
}

esp_err_t firmwareUpdateStatus(httpd_req_t *request, const cJSON *body) {
  if (size(body) != 1 || !matchesFirmwareTicket(string(get(body, "ticket"))))
    return errorResponse(request, "403 Forbidden", "更新确认已失效，请重新准备");
  auto response = object();
  if (response) cJSON_AddBoolToObject(response.get(), "ready", true);
  return jsonResponse(request, std::move(response));
}


esp_err_t checkFirmwareUpdate(httpd_req_t *request, const cJSON *body) {
  if (size(body)) return errorResponse(request, "400 Bad Request", "请求参数无效");
  OnlineFirmwareInfo info;
  if (const char *error = fetchOnlineFirmware(info))
    return errorResponse(request, "502 Bad Gateway", error);
  auto response = object();
  if (!response || !cJSON_AddStringToObject(response.get(), "current", pianoGlintVersion) ||
      !cJSON_AddStringToObject(response.get(), "latest", info.version) ||
      !cJSON_AddBoolToObject(response.get(), "up_to_date", strcmp(info.version, pianoGlintVersion) <= 0) ||
      !cJSON_AddNumberToObject(response.get(), "size", info.size) ||
      !cJSON_AddStringToObject(response.get(), "sha256", info.sha256))
    return errorResponse(request, "503 Service Unavailable", memoryError);
  return jsonResponse(request, std::move(response));
}

esp_err_t startFirmwareUpdate(httpd_req_t *request, const cJSON *body) {
  if (size(body)) return errorResponse(request, "400 Bad Request", "请求参数无效");
  if (performanceBusy()) return errorResponse(request, "409 Conflict", "请先停止录音、曲目播放或跟弹");
  if (hooks.firmwareUpdateIndicator) {
    if (const char *error = hooks.firmwareUpdateIndicator({FirmwareUpdateStage::Starting, 0, 0}))
      return errorResponse(request, "503 Service Unavailable", error);
  }
  const char *error = installOnlineFirmware(performanceBusy, hooks.firmwareUpdateIndicator,
                                            hooks.firmwarePauseFrames, hooks.firmwareResumeFrames);
  if (error) {
    if (hooks.firmwareUpdateIndicator) hooks.firmwareUpdateIndicator({FirmwareUpdateStage::Idle});
    return errorResponse(request, "400 Bad Request", error);
  }
  responseHeaders(request);
  httpd_resp_set_type(request, "application/json; charset=utf-8");
  httpd_resp_sendstr(request, R"({"restarting":true})");
  delay(750);
  ESP.restart();
  return ESP_OK;
}

esp_err_t uploadFirmware(httpd_req_t *request, const char *host) {
  const auto reject = [request](const char *status, const char *message) {
    errorResponse(request, status, message);
    return ESP_FAIL;
  };
  if (!allowedMutation(request, host)) return reject("403 Forbidden", "请刷新设备页面后重试");
  char supplied[sizeof(firmwareTicket.value)]{};
  if (httpd_req_get_hdr_value_str(request, "X-PGL-OTA-Ticket", supplied, sizeof(supplied)) != ESP_OK ||
      !matchesFirmwareTicket(supplied))
    return reject("403 Forbidden", "更新确认已失效，请重新确认更新");
  const size_t expected = firmwareTicket.size;
  firmwareTicket = {};

  char type[40]{};
  if (request->content_len != expected ||
      httpd_req_get_hdr_value_str(request, "Content-Type", type, sizeof(type)) != ESP_OK ||
      strcasecmp(type, "application/octet-stream") != 0)
    return reject("400 Bad Request", "固件文件上传格式无效，请重新准备更新");
  if (performanceBusy()) return reject("409 Conflict", "请先停止录音、曲目播放或跟弹");

  if (hooks.firmwareUpdateIndicator) {
    if (const char *error = hooks.firmwareUpdateIndicator({FirmwareUpdateStage::Starting, 0, expected}))
      return reject("503 Service Unavailable", error);
  }
  UploadRequest context{request, millis(), 90000};
  if (const char *error = installS3Firmware(expected, readUpload, &context, performanceBusy,
                                            hooks.firmwareUpdateIndicator, nullptr,
                                            hooks.firmwarePauseFrames, hooks.firmwareResumeFrames)) {
    if (hooks.firmwareUpdateIndicator) hooks.firmwareUpdateIndicator({FirmwareUpdateStage::Idle});
    return reject("400 Bad Request", error);
  }
  responseHeaders(request);
  httpd_resp_set_type(request, "application/json; charset=utf-8");
  httpd_resp_sendstr(request, R"({"restarting":true})");
  delay(750);
  ESP.restart();
  return ESP_OK;
}
