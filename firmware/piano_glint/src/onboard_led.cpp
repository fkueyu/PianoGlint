// Onboard RGB LED: RMT driver, saved status palette and rendering.
#include "onboard_led.h"

#include <Arduino.h>
#include <atomic>
#include <Preferences.h>
#include <driver/rmt_tx.h>

#include "device_state.h"

namespace {

constexpr const char *configKey = "led_cfg";
constexpr uint8_t configVersion = 1;
constexpr uint8_t defaultLevel = 20;
constexpr uint32_t testStepMs = 1200;
constexpr uint32_t testMs = testStepMs * 3;
constexpr uint32_t savePulseMs = 600;
constexpr uint32_t breatheMs = 2400;
constexpr uint32_t blinkMs = 300;

const char *const stateIds[LedStateCount] = {
    "boot", "hotspot", "connecting", "connected", "failing", "piano", "app", "recording", "playing", "save", "update",
};

const char *const modeNames[] = {"off", "steady", "breathe", "blink"};

// Highest priority first. States configured as off are skipped, so the LED
// shows the most important state that actually has a colour and mode.
constexpr OnboardState priority[] = {
    LedUpdate, LedSave, LedRecording, LedPlaying, LedBoot, LedFailing,
    LedHotspot, LedConnecting, LedPiano, LedApp, LedConnected,
};

constexpr OnboardStateConfig defaults[LedStateCount] = {
    {{255, 255, 255}, OnboardMode::Off},      // boot
    {{0, 64, 255}, OnboardMode::Breathe},     // hotspot
    {{255, 160, 0}, OnboardMode::Blink},      // connecting
    {{0, 0, 0}, OnboardMode::Off},            // connected
    {{255, 0, 0}, OnboardMode::Blink},        // failing
    {{0, 0, 0}, OnboardMode::Off},            // piano
    {{160, 96, 255}, OnboardMode::Steady},    // app
    {{255, 128, 0}, OnboardMode::Breathe},    // recording
    {{0, 192, 255}, OnboardMode::Breathe},    // playing
    {{255, 255, 255}, OnboardMode::Blink},    // save
    {{0, 96, 255}, OnboardMode::Breathe},     // update
};

struct StoredState {
    uint8_t red, green, blue, mode;
};

struct StoredConfig {
    uint8_t version;
    uint8_t pin;
    uint8_t level;
    StoredState states[LedStateCount];
};

// Same WS2812 timing as the strip, encoded one bit per RMT symbol.
struct Waveform {
    rmt_symbol_word_t bit[2]{};
    rmt_symbol_word_t reset{};

    Waveform() {
        bit[0].level0 = 1;
        bit[0].duration0 = 3;
        bit[0].duration1 = 9;
        bit[1].level0 = 1;
        bit[1].duration0 = 9;
        bit[1].duration1 = 3;
        reset.duration0 = 1500;
        reset.duration1 = 1500;
    }
};

Waveform waveform;
// The web task configures the LED and the main loop drives it, so every entry
// point serialises on one mutex.
SemaphoreHandle_t lock = nullptr;
rmt_channel_handle_t channel = nullptr;
rmt_encoder_handle_t encoder = nullptr;
// WS2812 wire order on these boards is GRB.
uint8_t wire[3]{};
uint8_t last[3]{255, 255, 255};
uint8_t pin = 0;
uint8_t level = defaultLevel;
OnboardStateConfig states[LedStateCount];
uint32_t testStarted = 0;
uint32_t pulseStarted = 0;
std::atomic<uint8_t> activeState{0xFF};
std::atomic<uint8_t> topState{0xFF};

struct Guard {
    Guard() {
        if (lock) xSemaphoreTake(lock, portMAX_DELAY);
    }
    ~Guard() {
        if (lock) xSemaphoreGive(lock);
    }
};

size_t encode(const void *data, size_t size, size_t position, size_t available,
              rmt_symbol_word_t *symbols, bool *done, void *arg) {
    const auto &shape = *static_cast<const Waveform *>(arg);
    const auto *bytes = static_cast<const uint8_t *>(data);
    const size_t bits = size * 8;
    size_t written = 0;
    while (written < available && position < bits) {
        const bool one = (bytes[position / 8] & (0x80 >> (position % 8))) != 0;
        symbols[written++] = shape.bit[one];
        ++position;
    }
    if (position == bits && written < available) {
        symbols[written++] = shape.reset;
        *done = true;
    }
    return written;
}

void transmit(uint8_t red, uint8_t green, uint8_t blue) {
    if (!channel) return;
    if (red == last[0] && green == last[1] && blue == last[2]) return;
    wire[0] = green;
    wire[1] = red;
    wire[2] = blue;
    if (rmt_tx_wait_all_done(channel, 20) != ESP_OK) return;
    rmt_transmit_config_t config{};
    config.flags.queue_nonblocking = true;
    if (rmt_transmit(channel, encoder, wire, sizeof(wire), &config) != ESP_OK) return;
    last[0] = red;
    last[1] = green;
    last[2] = blue;
}

void stop() {
    if (channel) {
        transmit(0, 0, 0);
        rmt_tx_wait_all_done(channel, 20);
        rmt_disable(channel);
        rmt_del_encoder(encoder);
        rmt_del_channel(channel);
    }
    channel = nullptr;
    encoder = nullptr;
    last[0] = last[1] = last[2] = 255;
    if (pin) pinMode(pin, INPUT);
}

bool start(uint8_t target) {
    rmt_tx_channel_config_t config{};
    config.gpio_num = static_cast<gpio_num_t>(target);
    config.clk_src = RMT_CLK_SRC_DEFAULT;
    config.resolution_hz = 10000000;
    // Non-DMA: 48 symbols is the whole channel memory on the S3 and one frame
    // only needs 24 bits plus the reset pulse.
    config.mem_block_symbols = 48;
    config.trans_queue_depth = 1;
    config.flags.with_dma = false;
    if (rmt_new_tx_channel(&config, &channel) != ESP_OK) {
        channel = nullptr;
        return false;
    }
    rmt_simple_encoder_config_t encoderConfig{};
    encoderConfig.callback = encode;
    encoderConfig.arg = &waveform;
    encoderConfig.min_chunk_size = 1;
    if (rmt_new_simple_encoder(&encoderConfig, &encoder) != ESP_OK) {
        rmt_del_channel(channel);
        channel = nullptr;
        return false;
    }
    if (rmt_enable(channel) != ESP_OK) {
        rmt_del_encoder(encoder);
        encoder = nullptr;
        rmt_del_channel(channel);
        channel = nullptr;
        return false;
    }
    return true;
}

bool pinAllowed(int targetPin) {
    if (targetPin == 0) return true;
    // Keep the strip, USB, UART, flash/PSRAM and strapping pins out of the free
    // choice; 38/48 are the two known devkit pins.
    if (targetPin < 1 || targetPin > 48) return false;
    if (targetPin == 3 || targetPin == 18 || targetPin == 19 || targetPin == 20 ||
        targetPin == 43 || targetPin == 44 || targetPin == 45 || targetPin == 46 ||
        (targetPin >= 26 && targetPin <= 37))
        return false;
    return true;
}

bool validConfiguration(int targetPin, int targetLevel, const OnboardStateConfig *next, size_t count) {
    if (count != LedStateCount || !next) return false;
    if (!pinAllowed(targetPin)) return false;
    if (targetLevel < 5 || targetLevel > 100) return false;
    for (size_t i = 0; i < count; ++i) {
        if (static_cast<uint8_t>(next[i].mode) > static_cast<uint8_t>(OnboardMode::Blink)) return false;
    }
    return true;
}

void persist() {
    if (!preferencesReady) return;
    StoredConfig stored{};
    stored.version = configVersion;
    stored.pin = pin;
    stored.level = level;
    for (size_t i = 0; i < LedStateCount; ++i) {
        stored.states[i] = {states[i].color.r, states[i].color.g, states[i].color.b,
                            static_cast<uint8_t>(states[i].mode)};
    }
    devicePreferences.putBytes(configKey, &stored, sizeof(stored));
}

void load() {
    for (size_t i = 0; i < LedStateCount; ++i) states[i] = defaults[i];
    if (!preferencesReady) return;
    StoredConfig stored{};
    if (devicePreferences.getBytesLength(configKey) != sizeof(stored)) {
        // The first release stored only the pin and level; keep that choice.
        const uint8_t legacyPin = devicePreferences.getUChar("led_pin", 0);
        const uint8_t legacyLevel = devicePreferences.getUChar("led_level", defaultLevel);
        if (legacyPin == 38 || legacyPin == 48) {
            pin = legacyPin;
            level = legacyLevel >= 5 && legacyLevel <= 100 ? legacyLevel : defaultLevel;
        }
        return;
    }
    if (devicePreferences.getBytes(configKey, &stored, sizeof(stored)) != sizeof(stored)) return;
    if (stored.version != configVersion) return;
    if (!validConfiguration(stored.pin, stored.level, states, LedStateCount)) return;
    for (size_t i = 0; i < LedStateCount; ++i) {
        const auto &row = stored.states[i];
        if (row.mode > static_cast<uint8_t>(OnboardMode::Blink)) continue;
        states[i] = {{row.red, row.green, row.blue}, static_cast<OnboardMode>(row.mode)};
    }
    pin = stored.pin;
    level = stored.level;
}

uint8_t scaled() {
    return static_cast<uint8_t>((level * 255u + 50) / 100);
}

void transmitColor(const LightRgb &color, uint32_t gain) {
    const uint32_t full = scaled();
    const auto channelValue = [&](uint8_t value) {
        return static_cast<uint8_t>((value * full * gain + 127u * 1200u) / (255u * 1200u));
    };
    transmit(channelValue(color.r), channelValue(color.g), channelValue(color.b));
}

uint32_t breatheGain(uint32_t now) {
    const uint32_t phase = now % breatheMs;
    const uint32_t half = phase < breatheMs / 2 ? phase : breatheMs - phase;
    return 300 + 900 * half / (breatheMs / 2);
}

bool blinkOn(uint32_t now) {
    return (now / blinkMs) % 2 == 0;
}

void render(uint32_t now, const OnboardStateConfig &config) {
    switch (config.mode) {
    case OnboardMode::Steady:
        transmitColor(config.color, 1200);
        break;
    case OnboardMode::Breathe:
        transmitColor(config.color, breatheGain(now));
        break;
    case OnboardMode::Blink:
        transmitColor(config.color, blinkOn(now) ? 1200 : 0);
        break;
    default:
        transmit(0, 0, 0);
        break;
    }
}

}  // namespace

void onboardLedBegin() {
    if (!lock) lock = xSemaphoreCreateMutex();
    Guard guard;
    load();
    if (pin && !start(pin)) pin = 0;
}

bool onboardLedPinAllowed(int targetPin) { return pinAllowed(targetPin); }

bool onboardLedConfigure(int targetPin, int targetLevel, const OnboardStateConfig *next, size_t count) {
    Guard guard;
    if (!preferencesReady) return false;
    if (!validConfiguration(targetPin, targetLevel, next, count)) return false;
    if (pin != targetPin) {
        stop();
        if (targetPin) {
            if (!start(static_cast<uint8_t>(targetPin))) {
                pin = 0;
                return false;
            }
        }
        pin = static_cast<uint8_t>(targetPin);
    }
    level = static_cast<uint8_t>(targetLevel);
    for (size_t i = 0; i < count; ++i) states[i] = next[i];
    persist();
    return true;
}

void onboardLedTest(uint32_t now) {
    Guard guard;
    testStarted = now ? now : 1;
}

void onboardLedPulse() {
    Guard guard;
    pulseStarted = millis() ? millis() : 1;
}

void onboardLedUpdate(uint32_t now, uint16_t active) {
    Guard guard;
    if (pulseStarted && now - pulseStarted < savePulseMs) active |= 1u << LedSave;
    // A state configured as off is not a signal: skip it and let the next
    // active state show, so enabling one calm state does not mask another. The
    // first active state is still reported so a dark LED can explain itself.
    int chosen = -1;
    int leader = -1;
    for (const auto state : priority) {
        if (!(active & (1u << state))) continue;
        if (leader < 0) leader = static_cast<int>(state);
        if (states[state].mode == OnboardMode::Off) continue;
        chosen = static_cast<int>(state);
        break;
    }
    activeState = chosen < 0 ? 0xFF : static_cast<uint8_t>(chosen);
    topState = leader < 0 ? 0xFF : static_cast<uint8_t>(leader);
    if (!channel) return;
    if (testStarted && now - testStarted < testMs) {
        const uint32_t step = (now - testStarted) / testStepMs;
        if (step == 0) transmit(scaled(), 0, 0);
        else if (step == 1) transmit(0, scaled(), 0);
        else transmit(0, 0, scaled());
        return;
    }
    if (chosen < 0) {
        transmit(0, 0, 0);
        return;
    }
    render(now, states[chosen]);
}

uint8_t onboardLedPin() { return pin; }

uint8_t onboardLedLevel() { return level; }

int onboardLedActiveState() { return activeState == 0xFF ? -1 : static_cast<int>(activeState.load()); }

int onboardLedTopState() { return topState == 0xFF ? -1 : static_cast<int>(topState.load()); }

size_t onboardLedStateCount() { return LedStateCount; }

const char *onboardLedStateId(size_t index) {
    return index < LedStateCount ? stateIds[index] : "";
}

const OnboardStateConfig &onboardLedState(size_t index) {
    return index < LedStateCount ? states[index] : defaults[0];
}

const char *onboardLedModeName(OnboardMode mode) {
    const auto index = static_cast<size_t>(mode);
    return index < sizeof(modeNames) / sizeof(modeNames[0]) ? modeNames[index] : "off";
}

bool onboardLedModeFromName(const char *name, OnboardMode &mode) {
    if (!name) return false;
    for (size_t i = 0; i < sizeof(modeNames) / sizeof(modeNames[0]); ++i) {
        if (strcmp(name, modeNames[i]) == 0) {
            mode = static_cast<OnboardMode>(i);
            return true;
        }
    }
    return false;
}
