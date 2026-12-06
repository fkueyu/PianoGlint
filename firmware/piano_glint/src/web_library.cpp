// Song library and recording endpoints: downloads, previews, backups and
// uploads. Split out of web_server.cpp; the interface is web_internal.h.
#include "web_internal.h"

esp_err_t sendMidiDownload(httpd_req_t *request, File &file) {
  if (!file) return errorResponse(request, "500 Internal Server Error", "录音文件不可用");
  responseHeaders(request);
  httpd_resp_set_type(request, "audio/midi");
  httpd_resp_set_hdr(request, "Content-Disposition", "attachment; filename=\"pianoglint-recording.mid\"");
  uint8_t chunk[1024];
  size_t remaining = file.size();
  while (remaining) {
    const size_t want = std::min(sizeof(chunk), remaining);
    const size_t length = file.read(chunk, want);
    if (length != want ||
        httpd_resp_send_chunk(request, reinterpret_cast<const char *>(chunk), length) != ESP_OK) return ESP_FAIL;
    remaining -= length;
  }
  return httpd_resp_send_chunk(request, nullptr, 0);
}

esp_err_t downloadRecording(httpd_req_t *request, const cJSON *entry) {
  File file;
  const char *error = entry ? (hooks.openSong ? hooks.openSong(entry, file) : "曲库不可用") :
      (hooks.openRecording ? hooks.openRecording(file) : "录音功能不可用");
  if (error) return errorResponse(request, "400 Bad Request", error);
  return sendMidiDownload(request, file);
}

esp_err_t previewSong(httpd_req_t *request, const cJSON *entry) {
  if (!hooks.previewSong) return errorResponse(request, "404 Not Found", "曲目预览不可用");
  struct PreviewResponse {
    httpd_req_t *request;
    bool started = false;
  } response{request};
  const char *error = hooks.previewSong(entry, [](void *context, const uint8_t *bytes, size_t length) {
    auto &preview = *static_cast<PreviewResponse *>(context);
    if (!preview.started) {
      responseHeaders(preview.request);
      httpd_resp_set_type(preview.request, "application/octet-stream");
      preview.started = true;
    }
    return httpd_resp_send_chunk(preview.request, reinterpret_cast<const char *>(bytes), length) == ESP_OK;
  }, &response);
  if (error) return response.started ? ESP_FAIL : errorResponse(request, "400 Bad Request", error);
  return httpd_resp_send_chunk(request, nullptr, 0);
}

const char *libraryBackupStatus(const MidiResult &result) {
  switch (result.code) {
    case 409: return "409 Conflict";
    case 413: return "413 Content Too Large";
    case 500: return "500 Internal Server Error";
    case 503: return "503 Service Unavailable";
    default: return "400 Bad Request";
  }
}

esp_err_t exportLibrary(httpd_req_t *request, const cJSON *body) {
  if (size(body)) return errorResponse(request, "400 Bad Request", "请求参数无效");
  if (!hooks.exportLibrary) return errorResponse(request, "503 Service Unavailable", "曲库备份不可用");
  struct BackupResponse {
    httpd_req_t *request;
    uint32_t startedAt;
    bool started = false;
  } response{request, millis()};
  const auto result = hooks.exportLibrary([](void *context, const uint8_t *bytes, size_t length) {
    auto &backup = *static_cast<BackupResponse *>(context);
    if (elapsed(millis(), backup.startedAt, 60000)) return false;
    if (!backup.started) {
      responseHeaders(backup.request);
      httpd_resp_set_type(backup.request, "application/octet-stream");
      httpd_resp_set_hdr(backup.request, "Content-Disposition", "attachment; filename=\"pianoglint-library.pgl\"");
      backup.started = true;
    }
    return httpd_resp_send_chunk(backup.request, reinterpret_cast<const char *>(bytes), length) == ESP_OK;
  }, &response);
  if (result.error) return response.started ? ESP_FAIL :
      errorResponse(request, libraryBackupStatus(result), result.error);
  return httpd_resp_send_chunk(request, nullptr, 0);
}

esp_err_t restoreLibrary(httpd_req_t *request, const char *host) {
  const auto reject = [request](const char *status, const char *error) {
    errorResponse(request, status, error);
    return ESP_FAIL;
  };
  if (!allowedMutation(request, host)) return reject("403 Forbidden", "请刷新设备页面后重试");
  if (request->content_len > MidiLibrary::maxBackupBytes)
    return reject("413 Content Too Large", "曲库备份超过设备上限");
  char type[40]{};
  if (!request->content_len ||
      httpd_req_get_hdr_value_str(request, "Content-Type", type, sizeof(type)) != ESP_OK ||
      strcasecmp(type, "application/octet-stream") != 0)
    return reject("400 Bad Request", "请选择有效的曲库备份文件");
  if (!hooks.restoreLibrary) return reject("503 Service Unavailable", "曲库恢复不可用");
  if (performanceBusy()) return reject("409 Conflict", "请先停止录音、曲目播放或跟弹");
  auto response = object();
  auto *imported = response ? cJSON_AddNumberToObject(response.get(), "imported", 0) : nullptr;
  if (!imported) return reject("503 Service Unavailable", memoryError);
  UploadRequest input{request, millis(), 60000};
  const auto result = hooks.restoreLibrary(request->content_len, readUpload, &input);
  if (result.error) return reject(libraryBackupStatus(result), result.error);
  cJSON_SetNumberValue(imported, result.id);
  return jsonResponse(request, std::move(response));
}

esp_err_t uploadSong(httpd_req_t *request, const char *host) {
  const auto reject = [request](const char *status, const char *error) {
    errorResponse(request, status, error);
    return ESP_FAIL;
  };
  if (!allowedMutation(request, host)) return reject("403 Forbidden", "请刷新设备页面后重试");
  if (request->content_len > 96u * 1024) return reject("413 Content Too Large", "MIDI 文件最大 96 KiB");
  if (!request->content_len || !hooks.uploadSong) return reject("400 Bad Request", "请选择 MIDI 文件");
  char name[97]{}, type[40]{};
  if (httpd_req_get_hdr_value_str(request, "Content-Type", type, sizeof(type)) != ESP_OK ||
      strcasecmp(type, "application/octet-stream") != 0 || !uploadName(request, name))
    return reject("400 Bad Request", "MIDI 文件上传格式无效");
  if (busy()) return reject("409 Conflict", "请先停止练琴，再上传 MIDI");
  UploadRequest context{request, millis()};
  if (const char *error = hooks.uploadSong(name, request->content_len, readUpload, &context))
    return reject("400 Bad Request", error);
  auto response = object();
  if (response) cJSON_AddBoolToObject(response.get(), "uploaded", true);
  return jsonResponse(request, std::move(response));
}
