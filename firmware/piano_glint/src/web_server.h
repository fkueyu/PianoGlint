// HTTP server entry point and the callbacks it needs from the sketch.
#pragma once

#include <FS.h>
#include <cJSON.h>

#include "firmware_update.h"
#include "light_config.h"
#include "midi_library.h"
#include "scenes.h"

using WebWrite = bool (*)(void *, const uint8_t *, size_t);

struct WebHooks {
  // Called from the management tasks. Hardware state shared with MIDI tasks
  // must be passed through a synchronized snapshot or command.
  const char *(*applyConfig)(const cJSON *config, bool structural, const SceneBank *scenes);
  void (*deviceStatus)(cJSON *out);
  void (*pianoStatus)(cJSON *out);
  bool (*busy)();
  const char *(*control)(const char *path, const cJSON *body, cJSON *out);
  const char *(*openRecording)(fs::File &file);
  void (*storageReady)(bool mounted) = nullptr;
  const char *(*applySceneBank)(const SceneBank &bank);
  int (*activeScene)();
  const char *(*openSong)(const cJSON *body, fs::File &file);
  const char *(*uploadSong)(const char *name, size_t size, int (*read)(void *, uint8_t *, size_t), void *context);
  const char *(*previewSong)(const cJSON *body, WebWrite write, void *context);
  bool (*performanceBusy)() = nullptr;
  MidiResult (*exportLibrary)(WebWrite write, void *context) = nullptr;
  MidiResult (*restoreLibrary)(size_t size, MidiRead read, void *context) = nullptr;
  FirmwareUpdateIndicator firmwareUpdateIndicator = nullptr;
  FirmwareUpdateFrameHook firmwarePauseFrames = nullptr;
  FirmwareUpdateFrameHook firmwareResumeFrames = nullptr;
};

bool startS3Web(const WebHooks &hooks);

// True while a saved Wi-Fi network keeps failing to connect; the sketch mirrors
// it on the strip so the device reports why the management page is missing.
bool networkUnreachable();

// Wi-Fi state for the onboard status LED.
enum class DeviceWifiState : uint8_t { Connected, Connecting, Hotspot, Failing };
DeviceWifiState deviceWifiState();

// The management server calls applyConfig with validated settings.
void parseLightSettings(const cJSON *config, LightSettings &result);
