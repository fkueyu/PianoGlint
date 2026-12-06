// MIDI recording implementation.
#include "recording.h"
#include "midi_library.h"
#include "storage_paths.h"

#include <LittleFS.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <unistd.h>

namespace {
constexpr const char *recordingPath = storage::recording;
constexpr char storageError[] = "录音文件操作失败，请重试";
constexpr uint8_t tempo[]{0, 0xff, 0x51, 3, 7, 0xa1, 0x20};  // 120 BPM, 1 ms per tick.

size_t writeDelta(uint8_t *data, uint32_t delta) {
    size_t bytes = 0;
    if (delta >= 16384) data[bytes++] = 0x80 | (delta >> 14);
    if (delta >= 128) data[bytes++] = 0x80 | ((delta >> 7) & 0x7f);
    data[bytes++] = delta & 0x7f;
    return bytes;
}

bool writeBytes(std::FILE *file, const uint8_t *data, size_t bytes) {
    return std::fwrite(data, 1, bytes, file) == bytes;
}
}  // namespace

void MidiRecorder::begin(bool storageReady, MidiLibrary *library) {
    bool available = storageReady && LittleFS.exists(recordingPath);
    const std::lock_guard<std::mutex> lock(mutex_);
    storageReady_ = storageReady;
    available_ = available;
    library_ = library;
}

RecordingStatus MidiRecorder::status(uint32_t now) {
    const std::lock_guard<std::mutex> lock(mutex_);
    return statusLocked(now);
}

RecordingStatus MidiRecorder::statusLocked(uint32_t now) const {
    return {state_ == State::Recording ? "recording" : state_ == State::Pending ? "pending" : "idle",
            available_ || (library_ && library_->hasRecording()), count_,
            (state_ == State::Recording ? elapsed(now) : duration_) / 1000, reason_, take_};
}

RecordingResult MidiRecorder::start(uint32_t now, bool sourceReady) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!sourceReady) return {400, "钢琴或 App MIDI 就绪后才能开始录音", statusLocked(now)};
    if (state_ == State::Pending) return {400, "请先保存或放弃本次录音", statusLocked(now)};
    if (state_ == State::Idle) {
        clearTake();
        take_ = take_ < INT32_MAX ? take_ + 1 : 1;
        started_ = now;
        reason_ = "";
        state_ = State::Recording;
    }
    return {200, nullptr, statusLocked(now)};
}

RecordingResult MidiRecorder::discard(uint32_t now, uint32_t take) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (state_ == State::Idle) return {200, nullptr, statusLocked(now)};
    if (take != take_) return {409, "当前录音已切换，请重新确认", statusLocked(now)};
    if (saving_) return {409, "正在保存录音，请稍后重试", statusLocked(now)};
    clearTake();
    reason_ = "discarded";
    state_ = State::Idle;
    return {200, nullptr, statusLocked(now)};
}

void MidiRecorder::clearTake() {
    held_.fill(0);
    sustain_ = 0;
    lastEvent_ = duration_ = count_ = 0;
    used_ = 0;
}

uint32_t MidiRecorder::elapsed(uint32_t now) const {
    const uint32_t distance = now - started_;
    return distance <= INT32_MAX ? distance : 0;
}

void MidiRecorder::freeze(uint32_t now, const char *reason) {
    if (state_ != State::Recording) return;
    state_ = State::Pending;
    duration_ = std::min(durationLimit, std::max(lastEvent_, elapsed(now)));
    reason_ = reason;
}

void MidiRecorder::tick(uint32_t now) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (state_ == State::Recording && elapsed(now) >= durationLimit) freeze(now, "timeout");
}

void MidiRecorder::disconnect(uint32_t now) {
    const std::lock_guard<std::mutex> lock(mutex_);
    freeze(now, "disconnected");
}

void MidiRecorder::feed(const MidiMessage &message, uint32_t capturedAt) {
    const uint8_t kind = message.status & 0xf0;
    const uint8_t channel = message.status & 0x0f;
    const bool pedal = kind == 0xb0 && message.first == 64;
    if ((!pedal && kind != 0x90 && kind != 0x80) || message.first >= 128 || message.second >= 128) return;

    const std::lock_guard<std::mutex> lock(mutex_);
    if (state_ != State::Recording || capturedAt - started_ > INT32_MAX) return;
    const uint32_t passed = std::max(lastEvent_, elapsed(capturedAt));
    if (passed >= durationLimit) {
        freeze(capturedAt, "timeout");
        return;
    }
    uint8_t delta[3];
    const size_t width = writeDelta(delta, passed - lastEvent_);
    if (used_ + width + 3 > buffer_.size()) {
        freeze(capturedAt, "capacity");
        return;
    }
    std::copy_n(delta, width, buffer_.data() + used_);
    used_ += width;
    buffer_[used_++] = message.status;
    buffer_[used_++] = message.first;
    buffer_[used_++] = message.second;
    ++count_;
    lastEvent_ = passed;

    if (pedal) {
        const uint16_t mask = 1U << channel;
        if (message.second >= 64) sustain_ |= mask;
        else sustain_ &= ~mask;
    } else {
        uint8_t &keys = held_[channel * 16 + message.first / 8];
        const uint8_t mask = 1U << (message.first % 8);
        if (kind == 0x90 && message.second) keys |= mask;
        else keys &= ~mask;
    }
}

void MidiRecorder::releaseChannel(uint8_t channel, uint32_t now) {
    if (channel >= 16) return;
    uint8_t notes[16]{};
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (state_ != State::Recording) return;
        for (uint8_t index = 0; index < 16; ++index) notes[index] = held_[channel * 16 + index];
    }
    for (uint8_t index = 0; index < 16; ++index) {
        uint8_t keys = notes[index];
        while (keys) {
            const unsigned bit = __builtin_ctz(keys);
            keys &= keys - 1;
            feed({uint8_t(0x80 | channel), uint8_t(index * 8 + bit), 0}, now);
        }
    }
}

RecordingResult MidiRecorder::stop(uint32_t now) {
    std::unique_lock<std::mutex> lock(mutex_);
    freeze(now, "stopped");
    if (state_ == State::Idle) return {200, nullptr, statusLocked(now)};
    if (!count_) {
        state_ = State::Idle;
        reason_ = "empty";
        return {200, nullptr, statusLocked(now)};
    }
    if (!storageReady_ || saving_) return {500, storageError, statusLocked(now)};
    saving_ = true;
    MidiLibrary *library = library_;
    lock.unlock();
    // Pending events are immutable until the save finishes. Never hold the MIDI-side lock on flash I/O.
    const uint32_t trackBytes = trackSize();
    MidiResult saved{200, nullptr, 0};
    if (library) {
        struct Archive { const MidiRecorder *recorder; uint32_t trackBytes; } archive{this, trackBytes};
        saved = library->archive(22 + trackBytes, [](void *context, std::FILE *file) {
            const auto &item = *static_cast<Archive *>(context);
            return item.recorder->writeMidi(file, item.trackBytes);
        }, &archive);
    } else if (!saveFile(trackBytes)) {
        saved = {500, storageError, 0};
    }
    lock.lock();
    saving_ = false;
    if (saved.error) return {saved.code, saved.error, statusLocked(now)};
    if (!library) available_ = true;
    state_ = State::Idle;
    return {200, nullptr, statusLocked(now)};
}

uint32_t MidiRecorder::trackSize() const {
    uint32_t cleanup = __builtin_popcount(sustain_);
    for (uint8_t keys : held_) cleanup += __builtin_popcount(keys);
    uint8_t delta[3];
    const size_t width = writeDelta(delta, duration_ - lastEvent_);
    return sizeof(tempo) + used_ + width + cleanup * 4 + 3;
}

bool MidiRecorder::writeMidi(std::FILE *file, uint32_t trackBytes) const {
    const uint8_t header[]{'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 1, 244, 'M', 'T', 'r', 'k',
                           uint8_t(trackBytes >> 24), uint8_t(trackBytes >> 16),
                           uint8_t(trackBytes >> 8), uint8_t(trackBytes)};
    uint8_t delta[3];
    const size_t width = writeDelta(delta, duration_ - lastEvent_);
    bool ok = writeBytes(file, header, sizeof(header)) && writeBytes(file, tempo, sizeof(tempo)) &&
              writeBytes(file, buffer_.data(), used_) && writeBytes(file, delta, width);
    for (unsigned index = 0; ok && index < held_.size(); ++index) {
        uint8_t keys = held_[index];
        while (ok && keys) {
            const unsigned bit = __builtin_ctz(keys);
            keys &= keys - 1;
            const uint8_t noteOff[]{uint8_t(0x80 | (index / 16)), uint8_t((index % 16) * 8 + bit), 0, 0};
            ok = writeBytes(file, noteOff, sizeof(noteOff));
        }
    }
    for (unsigned channel = 0; ok && channel < 16; ++channel) {
        if (!(sustain_ & (1U << channel))) continue;
        const uint8_t pedalOff[]{uint8_t(0xb0 | channel), 64, 0, 0};
        ok = writeBytes(file, pedalOff, sizeof(pedalOff));
    }
    const uint8_t endTrack[]{0xff, 0x2f, 0};
    return ok && writeBytes(file, endTrack, sizeof(endTrack));
}

bool MidiRecorder::saveFile(uint32_t trackBytes) const {
    const char *mount = LittleFS.mountpoint();
    if (!mount) return false;
    char next[64];
    const int length = std::snprintf(next, sizeof(next), "%s%s.next", mount, recordingPath);
    if (length < 0 || static_cast<size_t>(length) >= sizeof(next)) return false;
    std::FILE *file = std::fopen(next, "wb");
    if (!file) return false;
    const bool ok = writeMidi(file, trackBytes) && std::fflush(file) == 0 && fsync(fileno(file)) == 0;
    const bool closed = std::fclose(file) == 0;
    const char *nextRelative = next + std::strlen(mount);
    // LittleFS atomically replaces the destination. Preserve the previous file on every failure.
    if (ok && closed && LittleFS.rename(nextRelative, recordingPath)) return true;
    std::remove(next);
    return false;
}

RecordingResult MidiRecorder::openDownload(fs::File &file) {
    RecordingStatus snapshot;
    MidiLibrary *library;
    bool legacyAvailable;
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        snapshot = statusLocked(started_);
        if (state_ != State::Idle || !snapshot.available) {
            return {400, "停止并保存录音后才能下载", snapshot};
        }
        library = library_;
        legacyAvailable = available_;
    }
    if (library && library->hasRecording()) {
        const auto result = library->openLatestRecording(file);
        if (result.code != 404) return {result.code, result.error, snapshot};
    }
    if (!legacyAvailable) return {400, "停止并保存录音后才能下载", snapshot};
    file = LittleFS.open(recordingPath);
    if (!file || file.isDirectory()) {
        file.close();
        return {500, storageError, snapshot};
    }
    return {200, nullptr, snapshot};
}
