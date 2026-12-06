// Over-the-air update stages, progress reporting and the status indicator hook.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

enum class FirmwareUpdateStage : uint8_t { Idle, Starting, Writing, Verifying, Complete };

struct FirmwareUpdateProgress {
    FirmwareUpdateStage stage;
    size_t written = 0;
    size_t total = 0;
};

using FirmwareUpdateIndicator = const char *(*)(FirmwareUpdateProgress);

constexpr size_t firmwareUpdateLitPixels(FirmwareUpdateProgress progress, size_t count) {
    if (progress.stage == FirmwareUpdateStage::Idle || !count) return 0;
    if (progress.stage == FirmwareUpdateStage::Complete || count == 1) return count;
    if (progress.stage == FirmwareUpdateStage::Verifying) return count - 1;
    if (!progress.total) return 1;
    const auto written = std::min(progress.written, progress.total);
    const auto pixels = static_cast<size_t>(static_cast<uint64_t>(written) * count / progress.total);
    return std::clamp(pixels, size_t{1}, count - 1);
}

constexpr unsigned firmwareUpdateFrontLevel(FirmwareUpdateProgress progress, size_t count) {
    if (progress.stage != FirmwareUpdateStage::Writing || count < 3 || !progress.total ||
        progress.written >= progress.total) return 0;
    const uint64_t scaled = static_cast<uint64_t>(progress.written) * count;
    const auto fullPixels = scaled / progress.total;
    if (fullPixels < 1 || fullPixels >= count - 1) return 0;
    return static_cast<unsigned>((scaled % progress.total) * 255 / progress.total);
}

size_t firmwareUpdateCapacity();
// expectedSha256 is optional. When set, the image is hashed while it is read
// and the boot partition is switched only if the digest matches.
const char *installS3Firmware(size_t size, int (*read)(void *, uint8_t *, size_t),
                              void *context, bool (*busy)(), FirmwareUpdateIndicator indicator,
                              const char *expectedSha256 = nullptr);
void finishFirmwareStartup(bool healthy);
