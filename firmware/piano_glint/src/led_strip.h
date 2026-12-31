// WS2815 output over RMT/DMA, including OTA progress indication.
#pragma once

#include <Arduino.h>
#include <driver/rmt_tx.h>

#include <atomic>
#include "firmware_update.h"
#include "piano_lights.h"

class LedStrip {
public:
    static constexpr int dataPin = 18;

    bool begin(const LightSettings &settings = LightSettings{});

    bool ready() const;

    void setFirmwareUpdateIndicator(PianoLights &lights, FirmwareUpdateProgress progress);

    // Flash writes disable interrupts and would starve the RMT DMA refill
    // mid-frame, so OTA pauses output around each flash operation and waits
    // for the frame already on the wire to finish first.
    void beginFirmwareFlash();
    void endFirmwareFlash();

    // Draw a device state on the last pixel, on top of the light engine frame.
    // Callers pass a colour already scaled by the configured brightness.
    void setStatusPixel(PianoLights &lights, LightRgb color, bool on);

    void refresh(PianoLights &lights, uint32_t now, bool testPattern = false);

    unsigned frames = 0;
    unsigned errors = 0;

private:
    bool transmit(size_t length);
    void refreshFirmwareUpdate(uint32_t now);

    static bool IRAM_ATTR onTransDone(rmt_channel_handle_t channel,
                                      const rmt_tx_done_event_data_t *event,
                                      void *user);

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

    // The driver refills its DMA buffer from the stable wire bytes. Encoding in
    // chunks avoids reserving 24 RMT words for every pixel of a 512-pixel strip.
    static size_t IRAM_ATTR encode(const void *data, size_t size, size_t position, size_t available,
                                   rmt_symbol_word_t *symbols, bool *done, void *arg);

    rmt_channel_handle_t channel = nullptr;
    rmt_encoder_handle_t encoder = nullptr;
    std::atomic<bool> done{true};
    std::atomic<bool> flashPause{false};
    Waveform waveform;
    size_t lastCount = 0;
    LightColorOrder lastOrder = LightColorOrder::Grb;
    LightColorOrder updateOrder = LightColorOrder::Grb;
    FirmwareUpdateStage updateStage = FirmwareUpdateStage::Idle;
    size_t updateCount = 0;
    uint32_t updateLevel = 0, updateTarget = 0, updateShownLevel = 0, updateFrameAt = 0;
    LightRgb updateShownColor{};
    LightRgb statusColor{};
    bool statusOn = false;
    bool frameKnown = false, updating = false;
    LightRgb desired[PianoLights::maxPixels]{};
    LightRgb last[PianoLights::maxPixels]{};
    uint8_t wire[PianoLights::maxPixels * 3]{};
};
