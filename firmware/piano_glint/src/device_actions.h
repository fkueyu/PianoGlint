// Device actions shared between the sketch's main loop and the web API.
#pragma once

#include <Arduino.h>
#include "ble_midi.h"
#include "device_state_types.h"
#include "piano_keys.h"
#include "playback.h"
#include "smf.h"

bool isPlaying();
const char *prepareFollow(const SmfSong &song, PlaybackWindow window, MidiPart part, MidiHands hands, uint32_t now);
bool applyNextScene(uint32_t now);
PianoKeys snapshotPianoKeys();
void publishPracticeClicks(uint32_t now, bool active);
void prepareFollowCues(uint32_t now);
void showFollowGroup(uint32_t now);
void sessionUpdate(bool ready);
void sessionFinishSong(PlaybackState state, const char *error = "");
void clearSounding();
void requestPracticeRestart(uint32_t now);
