// Song library storage and practice presets.
#pragma once

#include "playback.h"

#include <array>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <stddef.h>
#include <stdint.h>

namespace fs { class File; }

struct MidiEntry {
    uint32_t id;
    char name[97];
    size_t bytes;
    bool recording;
    PlaybackOptions practice{};
    uint8_t presetCount = 0;
};

struct PracticePreset {
    static constexpr size_t maxNameBytes = 48;
    char name[maxNameBytes + 1]{};
    PlaybackOptions playback{};
    MidiPart part{};
    MidiHands hands{};
    uint8_t restartPedal = 0;
    CountIn countIn = CountIn::Once;
    bool rhythm = false, backing = false, previewNext = false, metronome = false;

    bool operator==(const PracticePreset &other) const;
};

struct PracticePresets {
    static constexpr size_t capacity = 8;
    static constexpr size_t maxEncodedBytes = 1 + capacity * (17 + PracticePreset::maxNameBytes);
    std::array<PracticePreset, capacity> entries{};
    size_t count = 0;

    bool operator==(const PracticePresets &other) const;
    bool hasFollowControls() const;
};

struct MidiResult {
    int code;
    const char *error;
    uint32_t id;
};

using MidiVisitor = bool (*)(void *context, const MidiEntry &entry);
using MidiRead = int (*)(void *context, uint8_t *output, size_t length);
using MidiValidate = bool (*)(fs::File &file);
using MidiWrite = bool (*)(void *context, std::FILE *file);
using MidiBackupWrite = bool (*)(void *context, const uint8_t *bytes, size_t length);

class MidiLibrary {
public:
    static constexpr size_t maxFiles = 24;
    static constexpr size_t maxFileBytes = 96 * 1024;
    static constexpr size_t maxTotalBytes = 768 * 1024;
    static constexpr size_t maxBackupBytes = maxTotalBytes + 10 +
        maxFiles * (16 + sizeof(MidiEntry::name) - 1 + PracticePresets::maxEncodedBytes);

    void begin(bool mounted);
    // Filesystem operations and callbacks run on a worker. Callbacks must not reenter the library.
    MidiResult list(MidiVisitor visitor, void *context) const;
    MidiResult open(uint32_t id, fs::File &file, MidiEntry *entry = nullptr) const;
    MidiResult openLatestRecording(fs::File &file) const;
    MidiResult rename(uint32_t id, const char *name);
    MidiResult remove(uint32_t id);
    MidiResult setPractice(uint32_t id, const PlaybackOptions &options);
    MidiResult listPracticePresets(uint32_t id, PracticePresets &presets) const;
    MidiResult savePracticePreset(uint32_t id, const PracticePreset &preset, bool replace);
    MidiResult deletePracticePreset(uint32_t id, const char *name);
    MidiResult upload(const char *name, size_t length, MidiRead reader, void *context,
                       MidiValidate validate = nullptr);
    MidiResult archive(size_t length, MidiWrite writer, void *context);
    MidiResult exportBackup(MidiBackupWrite write, void *context) const;
    // On success, id is the number of entries added.
    MidiResult importBackup(size_t length, MidiRead read, void *context, MidiValidate validate = nullptr);

    bool hasRecording() const { return hasRecording_.load(); }
    size_t freeBytes() const;

private:
    enum class WriteStatus { Complete, Interrupted, Failed };
    using Writer = WriteStatus (*)(void *context, std::FILE *file);

    MidiResult save(MidiEntry entry, Writer writer, void *context, MidiValidate validate);
    MidiResult openEntry(const MidiEntry &entry, fs::File &file) const;
    size_t indexOf(uint32_t id) const;
    void insert(const MidiEntry &entry);
    void updateRecordingAvailability();

    mutable std::mutex mutex_;
    std::atomic<bool> hasRecording_{false};
    bool ready_ = false;
    uint32_t sequence_ = 0;
    size_t totalBytes_ = 0;
    size_t count_ = 0;
    std::array<MidiEntry, maxFiles> entries_{};
};
