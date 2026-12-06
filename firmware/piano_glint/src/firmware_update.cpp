// Over-the-air update implementation.
#include "firmware_update.h"

#include <Arduino.h>
#include <esp_app_desc.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <mbedtls/sha256.h>

#include <algorithm>
#include <array>

#include "firmware_update_image.h"

namespace {

class Sha256 {
  public:
    Sha256() { mbedtls_sha256_init(&context_); }
    ~Sha256() {
        if (active_) mbedtls_sha256_free(&context_);
    }
    void start() {
        mbedtls_sha256_starts(&context_, 0);
        active_ = true;
    }
    void update(const uint8_t *bytes, size_t length) { mbedtls_sha256_update(&context_, bytes, length); }
    void finish(uint8_t digest[32]) {
        mbedtls_sha256_finish(&context_, digest);
        mbedtls_sha256_free(&context_);
        active_ = false;
    }

  private:
    mbedtls_sha256_context context_{};
    bool active_ = false;
};

// ESP-IDF puts this section directly after the standard application descriptor.
// Arduino's default project name is shared with all other Arduino sketches.
[[gnu::used, gnu::section(".rodata_custom_desc")]]
constinit const auto productDescriptor = std::to_array(firmwareImageProduct);

static_assert(sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t) == firmwareImageDescriptorOffset);
static_assert(firmwareImageDescriptorOffset + sizeof(esp_app_desc_t) == firmwareImageProductOffset);
static_assert(offsetof(esp_image_header_t, chip_id) == 12 && ESP_CHIP_ID_ESP32S3 == 9);
static_assert(offsetof(esp_image_header_t, hash_appended) == 23);

const esp_partition_t *inactiveApp() {
    const auto *running = esp_ota_get_running_partition();
    const auto *next = esp_ota_get_next_update_partition(running);
    if (!running || !next || next->address == running->address || next->type != ESP_PARTITION_TYPE_APP ||
        next->subtype < ESP_PARTITION_SUBTYPE_APP_OTA_MIN || next->subtype >= ESP_PARTITION_SUBTYPE_APP_OTA_MAX ||
        !esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, nullptr))
        return nullptr;
    return next;
}

}  // namespace

size_t firmwareUpdateCapacity() {
    // The stock Arduino linker script has no KEEP for custom descriptors.
    asm volatile("" : : "r"(productDescriptor.data()));
    const auto *partition = inactiveApp();
    return partition ? partition->size : 0;
}

const char *installS3Firmware(size_t size, int (*read)(void *, uint8_t *, size_t),
                              void *context, bool (*busy)(), FirmwareUpdateIndicator indicator,
                              const char *expectedSha256) {
    const auto *partition = inactiveApp();
    if (!partition) return "设备没有可用的固件更新分区";
    if (size < firmwareImagePrefixSize || size > partition->size) return "固件文件大小无效";

    std::array<uint8_t, 2048> buffer{};
    size_t received = 0;
    while (received < firmwareImagePrefixSize) {
        const int count = read(context, buffer.data() + received, firmwareImagePrefixSize - received);
        if (count <= 0) return "固件上传中断，请重新上传";
        received += count;
    }
    if (!validFirmwareImagePrefix(buffer.data(), received, size))
        return "请选择适用于 PianoGlint ESP32-S3 的应用固件 .bin";
    if (busy()) return "请先停止录音、曲目播放或跟弹";

    Sha256 hash;
    hash.start();
    hash.update(buffer.data(), received);

    esp_ota_handle_t handle;
    if (esp_ota_begin(partition, OTA_WITH_SEQUENTIAL_WRITES, &handle) != ESP_OK)
        return "无法开始写入固件，请重试";
    size_t remaining = size;
    uint32_t lastProgressAt = millis();
    for (;;) {
        if (esp_ota_write(handle, buffer.data(), received) != ESP_OK) {
            esp_ota_abort(handle);
            return "固件写入失败，请重试";
        }
        remaining -= received;
        if (!remaining) break;
        if (indicator && millis() - lastProgressAt >= 100u) {
            // Let the LED frame finish before the next flash write.
            indicator({FirmwareUpdateStage::Writing, size - remaining, size});
            lastProgressAt = millis();
        }
        const int count = read(context, buffer.data(), std::min(remaining, buffer.size()));
        if (count <= 0) {
            esp_ota_abort(handle);
            return "固件上传中断，请重新上传";
        }
        hash.update(buffer.data(), count);
        received = count;
        if ((remaining & 0xffff) < buffer.size()) vTaskDelay(1);
    }
    if (indicator) indicator({FirmwareUpdateStage::Verifying, size, size});
    if (esp_ota_end(handle) != ESP_OK) return "固件完整性校验失败，请重新下载发布包";

    const esp_partition_pos_t position{partition->address, partition->size};
    esp_image_metadata_t image{};
    if (esp_image_get_metadata(&position, &image) != ESP_OK || image.image_len != size)
        return "固件文件长度与应用镜像不符";
    if (expectedSha256) {
        uint8_t digest[32];
        hash.finish(digest);
        char actual[65];
        for (size_t i = 0; i < sizeof(digest); ++i) snprintf(actual + i * 2, 3, "%02x", digest[i]);
        if (strcasecmp(actual, expectedSha256) != 0) return "固件校验失败，请重新下载发布包";
    }
    if (busy()) return "请先停止录音、曲目播放或跟弹";
    if (esp_ota_set_boot_partition(partition) != ESP_OK) return "无法切换启动分区，请重试";
    if (indicator) indicator({FirmwareUpdateStage::Complete, size, size});
    return nullptr;
}

#ifdef CONFIG_APP_ROLLBACK_ENABLE
extern "C" bool verifyRollbackLater() {
    return true;
}
#endif

void finishFirmwareStartup(bool healthy) {
#ifdef CONFIG_APP_ROLLBACK_ENABLE
    const auto *running = esp_ota_get_running_partition();
    esp_ota_img_states_t state;
    if (!running || esp_ota_get_state_partition(running, &state) != ESP_OK || state != ESP_OTA_IMG_PENDING_VERIFY)
        return;
    const auto result = healthy ? esp_ota_mark_app_valid_cancel_rollback()
                                : esp_ota_mark_app_invalid_rollback_and_reboot();
    if (result != ESP_OK) log_e("OTA startup check failed: %s", esp_err_to_name(result));
#endif
}
