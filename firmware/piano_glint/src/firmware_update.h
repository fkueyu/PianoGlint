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
// Flash writes stall the CPU and interrupts within a few milliseconds, long
// enough to starve the asynchronous strip transmission (its DMA buffers hold
// roughly a millisecond of signal). The OTA loop pauses frame output around
// every flash operation and resumes it afterwards.
using FirmwareUpdateFrameHook = void (*)();

// Strip position for a progress report, in 1/256 pixel units: pixels lit plus
// the brightness fraction of the next one. Writing maps the bytes written onto
// [1, count - 1] and leaves the last pixel for the final confirmation; the
// blue verifying bar holds the same length and Complete fills the strip.
constexpr uint32_t firmwareUpdateLevel(FirmwareUpdateProgress progress, size_t count) {
    if (progress.stage == FirmwareUpdateStage::Idle || !count) return 0;
    if (progress.stage == FirmwareUpdateStage::Complete || count == 1) return static_cast<uint32_t>(count * 256);
    const uint32_t verifying = static_cast<uint32_t>((count - 1) * 256);
    if (progress.stage == FirmwareUpdateStage::Verifying) return verifying;
    if (!progress.total) return 256;
    if (progress.written >= progress.total) return verifying;
    const uint64_t scaled = static_cast<uint64_t>(progress.written) * count * 256 / progress.total;
    return static_cast<uint32_t>(std::clamp<uint64_t>(scaled, 256, verifying));
}

// One display frame of easing toward the reported position. OTA reports arrive
// in network-sized chunks, so drawing each report directly makes the bar jump
// and its head pixel flicker; moving a third of the remaining gap every frame
// keeps the bar gliding and the head pixel's brightness continuous.
constexpr uint32_t firmwareUpdateLevelAdvance(uint32_t shown, uint32_t target) {
    if (shown >= target) return target;
    const uint32_t gap = target - shown;
    const uint32_t step = (gap + 2) / 3;
    return step >= gap ? target : shown + step;
}

size_t firmwareUpdateCapacity();
// expectedSha256 is optional. When set, the image is hashed while it is read
// and the boot partition is switched only if the digest matches.
const char *installS3Firmware(size_t size, int (*read)(void *, uint8_t *, size_t),
                              void *context, bool (*busy)(), FirmwareUpdateIndicator indicator,
                              const char *expectedSha256 = nullptr,
                              FirmwareUpdateFrameHook pauseFrames = nullptr,
                              FirmwareUpdateFrameHook resumeFrames = nullptr);
void finishFirmwareStartup(bool healthy);
