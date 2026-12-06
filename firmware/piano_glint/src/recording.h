// MIDI recording status and the recorder interface.
#pragma once

#include <array>
#include <cstdio>
#include <mutex>
#include <stdint.h>

#include "ble_midi.h"

namespace fs { class File; }
class MidiLibrary;

struct RecordingStatus {
    const char *state;
    bool available;
    uint32_t events;
    uint32_t seconds;
    const char *reason;
    uint32_t take;
};

struct RecordingResult {
    int code;
    const char *error;
    RecordingStatus status;
};

class MidiRecorder {
public:
    // Mount LittleFS before begin. Storage methods are called from the Web worker.
    void begin(bool storageReady, MidiLibrary *library = nullptr);
    RecordingResult stop(uint32_t now);
    RecordingResult openDownload(fs::File &file);

    RecordingResult start(uint32_t now, bool sourceReady);
    RecordingResult discard(uint32_t now, uint32_t take);
    RecordingStatus status(uint32_t now);
    void feed(const MidiMessage &message, uint32_t capturedAt);
    // End any held notes on one channel, e.g. when the App clears its cues.
    void releaseChannel(uint8_t channel, uint32_t now);
    void tick(uint32_t now);
    void disconnect(uint32_t now);

private:
    enum class State { Idle, Recording, Pending };
    static constexpr uint32_t durationLimit = 300000;
    static constexpr size_t capacity = 12 * 1024;

    RecordingStatus statusLocked(uint32_t now) const;
    uint32_t elapsed(uint32_t now) const;
    void clearTake();
    void freeze(uint32_t now, const char *reason);
    uint32_t trackSize() const;
    bool writeMidi(std::FILE *file, uint32_t trackBytes) const;
    bool saveFile(uint32_t trackBytes) const;

    std::mutex mutex_;
    State state_ = State::Idle;
    bool storageReady_ = false;
    bool available_ = false;
    bool saving_ = false;
    MidiLibrary *library_ = nullptr;
    uint32_t take_ = 0;
    uint32_t started_ = 0;
    uint32_t lastEvent_ = 0;
    uint32_t duration_ = 0;
    uint32_t count_ = 0;
    size_t used_ = 0;
    const char *reason_ = "";
    uint16_t sustain_ = 0;
    std::array<uint8_t, 256> held_{};
    std::array<uint8_t, capacity> buffer_{};
};
