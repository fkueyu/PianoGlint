// WS2815 output over RMT/DMA (see led_strip.h).
#include "led_strip.h"

namespace {
// The OTA progress bar eases toward each reported position at this frame rate.
// Reports arrive only as fast as the network delivers chunks, so redrawing on
// arrival would make the bar jump and its head pixel flicker.
constexpr uint32_t firmwareUpdateFrameMs = 20;
}

bool LedStrip::begin(const LightSettings &settings) {
    rmt_tx_channel_config_t config{};
    config.gpio_num = static_cast<gpio_num_t>(dataPin);
    config.clk_src = RMT_CLK_SRC_DEFAULT;
    config.resolution_hz = 10000000;
    config.mem_block_symbols = 1024;
    config.trans_queue_depth = 1;
    config.flags.with_dma = true;
    esp_err_t result = rmt_new_tx_channel(&config, &channel);
    rmt_simple_encoder_config_t encoderConfig{};
    encoderConfig.callback = encode;
    encoderConfig.arg = &waveform;
    encoderConfig.min_chunk_size = 1;
    if (result == ESP_OK) result = rmt_new_simple_encoder(&encoderConfig, &encoder);
    if (result == ESP_OK) {
        rmt_tx_event_callbacks_t callbacks{};
        callbacks.on_trans_done = onTransDone;
        result = rmt_tx_register_event_callbacks(channel, &callbacks, this);
    }
    if (result == ESP_OK) result = rmt_enable(channel);
    if (result != ESP_OK) {
        if (encoder) rmt_del_encoder(encoder);
        if (channel) rmt_del_channel(channel);
        encoder = nullptr;
        channel = nullptr;
        Serial0.printf("LED_INIT_ERR %s\n", esp_err_to_name(result));
        return false;
    }
    Serial0.printf("LED_READY pin=%d count=%u brightness=%u\n", dataPin,
                   unsigned(settings.count), unsigned(settings.brightness));
    return true;
    }

bool LedStrip::ready() const { return channel != nullptr; }

void LedStrip::beginFirmwareFlash() {
    flashPause.store(true, std::memory_order_seq_cst);
    // Wait for the frame already in flight; one strip frame is at most ~16 ms.
    for (unsigned waited = 0; !done.load(std::memory_order_seq_cst) && waited < 100; ++waited) delay(1);
}

void LedStrip::endFirmwareFlash() { flashPause.store(false, std::memory_order_seq_cst); }

void LedStrip::setFirmwareUpdateIndicator(PianoLights &lights, FirmwareUpdateProgress progress) {
    if (progress.stage == FirmwareUpdateStage::Idle) {
        updating = false;
        updateStage = FirmwareUpdateStage::Idle;
        lights.invalidateFrame();
        return;
    }
    if (!updating) {
        updating = true;
        frameKnown = false;
        updateCount = lights.settings().count;
        updateOrder = lights.settings().pixel_order;
        updateLevel = 0;
        updateTarget = 0;
        updateShownLevel = 0;
        updateShownColor = LightRgb{};
        updateFrameAt = 0;
    }
    updateStage = progress.stage;
    const uint32_t level = firmwareUpdateLevel(progress, updateCount);
    if (progress.stage == FirmwareUpdateStage::Writing) {
        // Keep the highest reported position; refresh() eases the bar toward it.
        if (level > updateTarget) updateTarget = level;
    } else {
        updateLevel = level;
        updateTarget = level;
    }
}

void LedStrip::refreshFirmwareUpdate(uint32_t now) {
    if (!done.load(std::memory_order_acquire)) return;
    if (updateFrameAt && now - updateFrameAt < firmwareUpdateFrameMs) return;
    updateLevel = firmwareUpdateLevelAdvance(updateLevel, updateTarget);
    const LightRgb color = updateStage == FirmwareUpdateStage::Complete ? LightRgb{0, 16, 6}
                         : updateStage == FirmwareUpdateStage::Verifying ? LightRgb{0, 6, 18}
                         : LightRgb{14, 5, 0};
    if (updateLevel == updateShownLevel && color == updateShownColor) return;
    const size_t lit = std::min<size_t>(updateLevel >> 8, updateCount);
    const unsigned front = updateLevel & 0xFF;
    // Address physical pixels in strip order and clear any previously used tail.
    const size_t count = std::max(lastCount, updateCount);
    for (size_t i = 0; i < lit; ++i) writePixel(color, updateOrder, wire + i * 3);
    std::fill_n(wire + lit * 3, (count - lit) * 3, 0);
    if (front && lit < count) {
        const auto scale = [front](uint8_t channel) {
            return static_cast<uint8_t>((channel * front + 127) / 255);
        };
        writePixel({scale(color.r), scale(color.g), scale(color.b)}, updateOrder, wire + lit * 3);
    }
    updateFrameAt = now;
    if (!transmit(count * 3)) return;
    lastCount = count;
    updateShownLevel = updateLevel;
    updateShownColor = color;
}

void LedStrip::setStatusPixel(PianoLights &lights, LightRgb color, bool on) {
    if (on == statusOn && color == statusColor) return;
    statusOn = on;
    statusColor = color;
    // A static frame would otherwise never be re-rendered, so the indicator
    // would stay invisible.
    lights.invalidateFrame();
}

void LedStrip::refresh(PianoLights &lights, uint32_t now, bool testPattern) {
    if (!ready()) return;
    if (updating) {
        refreshFirmwareUpdate(now);
        return;
    }
    // Wait for the strip before rendering: the standby animations render
    // faster than the strip can be written, and every rendered frame also
    // advances their rounding phase. Skipping the render keeps the phase
    // in step with the frames that actually reach the LEDs.
    if (!done.load(std::memory_order_acquire)) return;
    if (!lights.renderFrame(desired, now, testPattern)) return;
    const size_t count = lights.settings().count;
    const auto order = lights.settings().pixel_order;
    if (statusOn && count) desired[count - 1] = statusColor;
    if (frameKnown && count == lastCount && order == lastOrder && std::equal(desired, desired + count, last))
        return;

    // Transmit a black tail once when shortening the strip to clear old pixels.
    size_t index = 0;
    const size_t wireCount = std::max(count, lastCount);
    for (size_t i = 0; i < wireCount; ++i) {
        const LightRgb pixel = i < count ? desired[i] : LightRgb{};
        writePixel(pixel, order, wire + index);
        index += 3;
    }
    if (transmit(index)) {
        std::copy_n(desired, count, last);
        lastCount = count;
        lastOrder = order;
        frameKnown = true;
    } else {
        lights.invalidateFrame();
    }
    }

bool LedStrip::transmit(size_t length) {
    // Dekker handshake with beginFirmwareFlash(): whichever side runs second
    // sees the other's store, so a frame never starts inside a flash write.
    if (flashPause.load(std::memory_order_seq_cst)) return false;
    done.store(false, std::memory_order_seq_cst);
    if (flashPause.load(std::memory_order_seq_cst)) {
        done.store(true, std::memory_order_seq_cst);
        return false;
    }
    rmt_transmit_config_t config{};
    config.flags.queue_nonblocking = true;
    const esp_err_t result = rmt_transmit(channel, encoder, wire, length, &config);
    if (result == ESP_OK) {
        ++frames;
        return true;
    }
    done.store(true, std::memory_order_release);
    if (!errors) Serial0.printf("LED_WRITE_ERR %s\n", esp_err_to_name(result));
    ++errors;
    return false;
    }

bool IRAM_ATTR LedStrip::onTransDone(rmt_channel_handle_t, const rmt_tx_done_event_data_t *, void *user) {
    static_cast<LedStrip *>(user)->done.store(true, std::memory_order_release);
    return false;
    }

size_t IRAM_ATTR LedStrip::encode(const void *data, size_t size, size_t position, size_t available,
                              rmt_symbol_word_t *symbols, bool *done, void *arg) {
    const auto &waveform = *static_cast<const Waveform *>(arg);
    const auto *bytes = static_cast<const uint8_t *>(data);
    const size_t bits = size * 8;
    size_t written;
    while (written < available && position < bits) {
        const bool one = (bytes[position / 8] & (0x80 >> (position % 8))) != 0;
        symbols[written++] = waveform.bit[one];
        ++position;
    }
    if (position == bits && written < available) {
        symbols[written++] = waveform.reset;
        *done = true;
    }
    return written;
    }

