// Web API: the device page, JSON status, control commands and the HTTP hooks
// handed to the server.
#pragma once

#include <Arduino.h>
#include "ble_midi.h"
#include "firmware_update.h"
#include "light_config.h"
#include "piano_lights.h"
#include "playback.h"
#include "scenes.h"
#include "web_config.h"

enum class WebCommandKind : uint8_t {
    Configure, TestNote, LayoutPreview, Blackout, StopSound, Pause, Resume, Disable,
    ConfigureScenes, NextScene, StartPlayback, StopPlayback, RestartPractice, PreviewStandby, PalettePreview,
    FirmwareIndicator
};
struct WebCommand {
    WebCommandKind kind;
    LightSettings settings{};
    uint8_t note = 0;
    bool structural = false;
    SceneBank sceneBank{};
    SmfSong *song = nullptr;
    uint32_t songId = 0;
    PlaybackWindow playbackWindow{};
    bool follow = false;
    bool previewNext = false;
    uint8_t previewBrightness = PianoLights::defaultUpcomingBrightness;
    bool rhythm = false;
    bool backing = false;
    bool metronome = false;
    bool beatVisual = true;
    CountIn countIn = CountIn::Legacy;
    MidiPart part{};
    MidiHands hands{};
    uint8_t restartPedal = 0;
    LightTest lightTest = LightTest::Note;
    bool previewEnabled = false;
    bool replaceSceneBank = false;
    FirmwareUpdateProgress firmwareProgress{FirmwareUpdateStage::Idle};
};
const char *requestControl(const WebCommand &command);
void startWebManagement();
void applyWebCommands(uint32_t now);
void updateUsbPianoName();
