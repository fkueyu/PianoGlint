// Library and practice domain: MIDI song loading, practice presets, follow
// controls and the /api/library payloads. The HTTP handlers reach these through
// WebHooks; web_api.cpp keeps the command queue and the device status.
#pragma once

#include <FS.h>
#include <cJSON.h>

#include "midi_library.h"
#include "playback.h"
#include "web_api.h"
#include "web_server.h"

bool addFollowControls(cJSON *out, MidiHands hands, uint8_t pedal);
void playbackStatus(cJSON *out);

bool parseSongId(const cJSON *body, uint32_t &id);
const char *webOpenSong(const cJSON *body, fs::File &file);
const char *webUploadSong(const char *name, size_t size, MidiRead read, void *context);
const char *webPreviewSong(const cJSON *body, WebWrite write, void *context);
const char *webLibraryPresets(uint32_t id, const cJSON *body, cJSON *out);
const char *webLibrary(const char *path, const cJSON *body, cJSON *out);
const char *webOpenRecording(fs::File &file);
MidiResult webExportLibrary(WebWrite write, void *context);
MidiResult webRestoreLibrary(size_t size, MidiRead read, void *context);
