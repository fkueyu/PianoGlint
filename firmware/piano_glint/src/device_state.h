// Shared device state: the objects and flags that the sketch, the web API and
// the action helpers operate on. Defined once in device_state.cpp.
//
// Declarations are grouped by domain (transport, queues, input, lighting,
// playback, rhythm, storage). Add new state to the matching section instead of
// appending at the end, and prefer owning it in the module that uses it alone.
#pragma once

#include <Arduino.h>
#include <BLEDevice.h>
#include <EspUsbHost.h>
#include <Preferences.h>
#include <atomic>
#include <memory>
#include "ble_midi.h"
#include "device_state_types.h"
#include "led_strip.h"
#include "light_config.h"
#include "midi_flow.h"
#include "midi_library.h"
#include "midi_monitor.h"
#include "piano_keys.h"
#include "piano_lights.h"
#include "playback.h"
#include "practice_metronome.h"
#include "recording.h"
#include "rhythm_practice.h"
#include "scenes.h"
#include "synthesia_router.h"
#include "web_config.h"


struct RhythmReview {
    uint32_t id = 0, start = 0, end = 0;
    RhythmIssueLog issues;
    RhythmTimingLog timing;
};

enum class UsbRouting : uint8_t { Enabled, Paused, Disabled };

// MIDI send bookkeeping shared by the sketch's send path and the session.

// --- USB / BLE transport ---
extern EspUsbHost usb;
extern BLECharacteristic *midi;
extern std::atomic<bool> appConnected;
extern std::atomic<uint16_t> appMtu;
extern std::atomic<unsigned> attachedUsb;
extern char usbPianoName[128];
extern portMUX_TYPE usbPianoNameLock;
extern std::atomic<bool> usbEndpointReady;
extern bool firmwareUpdating;
extern bool usbHostStarted;
extern bool usbReady;
extern std::atomic<UsbRouting> usbRouting;
extern BleMidiDecoder decoder;
extern std::atomic<bool> playing;
extern std::atomic<uint32_t> lastMidiActivity;
extern std::atomic<bool> needsIdentityReply;
extern std::atomic<uint16_t> subscriber;

// --- Queues and flow statistics ---
extern std::atomic<bool> resetSession;
extern MidiQueueStats usbQueueStats, bleQueueStats;
extern QueueHandle_t toPiano;
extern QueueHandle_t toClient;
extern QueueHandle_t toLights;
extern QueueHandle_t incomingControls;
extern QueueHandle_t controlResults;
extern std::atomic<uint16_t> missingUsbReleases, missingBleReleases;
extern std::atomic<bool> lostLightEvent;
extern std::atomic<unsigned> usbSent, usbFailures, bleSent, bleFailures;
extern std::atomic<unsigned> usbRecoveryCount, silenceCount, stopCount;
extern std::atomic<unsigned> wrongNotes, ledFailures;
extern std::atomic<unsigned> lightDrops;
extern std::atomic<unsigned> pianoEvents;
extern std::atomic<unsigned> cueEvents;
extern std::atomic<const char *> lastError;

// --- MIDI input ---
extern PianoKeys pianoKeys;
extern portMUX_TYPE pianoKeysLock;
// Guide/sound split for Synthesia sessions on the BLE-MIDI App link. The App
// connection callbacks and the USB piano callback share one router, so every
// access runs under synthesiaLock.
extern SynthesiaRouter synthesiaRouter;
extern portMUX_TYPE synthesiaLock;
extern std::atomic<bool> synthesiaSession;
extern PracticeMetronome practiceMetronome;
extern bool playbackBeatVisual;
extern PracticeClicks practiceClicks;
extern portMUX_TYPE practiceClicksLock;
extern bool practiceClicksActive;
extern uint32_t clicksPublishedAt;

// --- Lighting ---
extern PianoLights pianoLights;
extern LedStrip ledStrip;
extern std::atomic<bool> ledReady;
extern std::atomic<bool> layoutPreviewActive;
extern std::atomic<bool> palettePreviewActive;
extern LightAppearance configuredAppearance;
extern SceneBank scenes;
extern PedalSceneTrigger sceneTrigger;
extern PedalSceneTrigger restartTrigger;
extern std::atomic<int> activeScene;

// --- Playback session ---
extern std::atomic<PlaybackState> playbackState;
extern std::atomic<uint32_t> playbackId, playbackPosition, playbackDuration;
extern std::atomic<uint16_t> playbackSpeed;
extern std::atomic<bool> playbackRepeats, playbackFollow, playbackPreviewNext;
extern std::atomic<bool> playbackRhythm, playbackBacking;
extern std::atomic<MidiHands> playbackHands;
extern std::atomic<uint8_t> playbackRestartPedal;
extern std::atomic<int> playbackTrack, playbackChannel;
extern std::atomic<uint32_t> playbackStart, playbackEnd, playbackCountdown;
extern std::atomic<bool> appTookOver;
extern bool stopSoundRequested;
extern bool endLocalSong;
extern bool repeatAfterSilence;
extern bool restartLocalSong;
extern SongPtr localSong;
extern MidiPart localPart;
extern uint32_t loopPulsedAt;
extern PlaybackTimeline playbackTimeline;
extern FollowTimeline followTimeline;
extern BackingPedal backingPedal;
extern uint32_t followStartedAt;
extern bool waitCueShown;
extern uint8_t playbackPreviewBrightness;

// --- Rhythm practice ---
extern RhythmPractice rhythmPractice;
extern std::atomic<unsigned> rhythmEarly, rhythmOnTime, rhythmLate, rhythmMissed;
extern RhythmReview latestReview;
extern portMUX_TYPE rhythmReviewLock;
extern std::atomic<uint32_t> playbackReviewId;
extern std::atomic<const char *> playbackError;
extern bool rhythmRoundEnded;

// --- Send bookkeeping ---
extern uint16_t usedChannels;
extern uint16_t silencePending;
extern uint16_t bleSilencePending;
extern uint16_t bleUsedChannels;
extern uint32_t lastSilenceAttempt;

// --- Storage and services ---
extern Preferences devicePreferences;
extern bool preferencesReady;
extern MidiLibrary songLibrary;
extern MidiRecorder recorder;
extern MidiMonitor monitor;
