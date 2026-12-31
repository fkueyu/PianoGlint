// Fetch the published firmware manifest and install the app image over HTTP.
#pragma once

#include <cstddef>

#include "firmware_update.h"

struct OnlineFirmwareInfo {
    char version[32]{};
    char file[96]{};
    char sha256[65]{};
    size_t size = 0;
};

// Returns nullptr on success, or a user-facing error message.
const char *fetchOnlineFirmware(OnlineFirmwareInfo &info);
const char *installOnlineFirmware(bool (*busy)(), FirmwareUpdateIndicator indicator,
                                  FirmwareUpdateFrameHook pauseFrames = nullptr,
                                  FirmwareUpdateFrameHook resumeFrames = nullptr);
