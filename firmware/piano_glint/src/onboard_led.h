// Addressable RGB LED on the controller board.
//
// The ESP32-S3 devkit carries one WS2812-class LED next to the USB ports. Its
// data pin differs by board revision (48 on the initial revision and most
// clones, 38 on ESP32-S3-DevKitC-1 v1.1), so the pin is a device preference.
// Each device state gets a colour and a display mode; the highest-priority
// active state drives the LED and a state configured as "off" stays dark.
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "light_config.h"

enum class OnboardMode : uint8_t { Off, Steady, Breathe, Blink };

enum OnboardState : uint8_t {
    LedBoot,
    LedHotspot,
    LedConnecting,
    LedConnected,
    LedFailing,
    LedPiano,
    LedApp,
    LedRecording,
    LedPlaying,
    LedSave,
    LedUpdate,
    LedStateCount,
};

constexpr uint16_t ledActiveBoot = 1u << LedBoot;
constexpr uint16_t ledActiveHotspot = 1u << LedHotspot;
constexpr uint16_t ledActiveConnecting = 1u << LedConnecting;
constexpr uint16_t ledActiveConnected = 1u << LedConnected;
constexpr uint16_t ledActiveFailing = 1u << LedFailing;
constexpr uint16_t ledActivePiano = 1u << LedPiano;
constexpr uint16_t ledActiveApp = 1u << LedApp;
constexpr uint16_t ledActiveRecording = 1u << LedRecording;
constexpr uint16_t ledActivePlaying = 1u << LedPlaying;
constexpr uint16_t ledActiveUpdate = 1u << LedUpdate;

struct OnboardStateConfig {
    LightRgb color{};
    OnboardMode mode = OnboardMode::Off;
};

// Loads the saved configuration and starts the driver when a pin is set.
void onboardLedBegin();

// True when the pin may drive the LED (0 = off, known devkit pins, or a free
// S3 GPIO; the strip, USB, UART, flash/PSRAM and strapping pins are rejected).
bool onboardLedPinAllowed(int pin);

// Applies and persists a configuration; count must be LedStateCount.
bool onboardLedConfigure(int pin, int level, const OnboardStateConfig *states, size_t count);

// Lights red, green and blue for 1.2 s each so the pin and colour order can be
// checked from the device page.
void onboardLedTest(uint32_t now);

// Brief white confirmation, used after a successful settings save.
void onboardLedPulse();

// Drives the LED for this loop from the active-state bitmask.
void onboardLedUpdate(uint32_t now, uint16_t active);

uint8_t onboardLedPin();

uint8_t onboardLedLevel();

// The state whose colour is on the LED (-1 when the LED is dark) and the
// highest-priority state that is true at all, even when its mode is off. The
// device page shows the first when lit and the second as the reason of a dark
// LED.
int onboardLedActiveState();

int onboardLedTopState();

size_t onboardLedStateCount();

const char *onboardLedStateId(size_t index);

const OnboardStateConfig &onboardLedState(size_t index);

const char *onboardLedModeName(OnboardMode mode);

bool onboardLedModeFromName(const char *name, OnboardMode &mode);
