// Practice preset storage on top of the song library helpers.
#include "midi_library_internal.h"

using namespace midi_library_detail;


MidiResult MidiLibrary::setPractice(uint32_t id, const PlaybackOptions &options) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return unavailable;
    const size_t index = indexOf(id);
    if (index == count_) return notFound;
    if (!validPlaybackOptions(options)) return badPractice;
    if (entries_[index].practice == options) return ok(id);
    PracticeData data;
    if (!readPractice(id, data) || !writePractice(id, options, data.presets)) return storageError;
    entries_[index].practice = options;
    return ok(id);
}

bool PracticePreset::operator==(const PracticePreset &other) const {
    return std::strcmp(name, other.name) == 0 && playback == other.playback &&
        part.track == other.part.track && part.channel == other.part.channel && countIn == other.countIn &&
        rhythm == other.rhythm && backing == other.backing && previewNext == other.previewNext &&
        metronome == other.metronome && hands.left == other.hands.left && hands.right == other.hands.right &&
        restartPedal == other.restartPedal;
}

bool PracticePresets::operator==(const PracticePresets &other) const {
    return count == other.count && std::equal(entries.begin(), entries.begin() + count, other.entries.begin());
}

bool PracticePresets::hasFollowControls() const {
    return std::any_of(entries.begin(), entries.begin() + count,
        [](const PracticePreset &preset) { return preset.hands.enabled() || preset.restartPedal; });
}

MidiResult MidiLibrary::listPracticePresets(uint32_t id, PracticePresets &presets) const {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return unavailable;
    if (indexOf(id) == count_) return notFound;
    PracticeData data;
    if (!readPractice(id, data)) return storageError;
    presets = data.presets;
    return ok(id);
}

MidiResult MidiLibrary::savePracticePreset(uint32_t id, const PracticePreset &preset, bool replace) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return unavailable;
    const size_t entry = indexOf(id);
    if (entry == count_) return notFound;
    if (!validPreset(preset, strnlen(preset.name, sizeof(preset.name)))) return badPreset;
    PracticeData data;
    if (!readPractice(id, data)) return storageError;
    auto &list = data.presets;
    const size_t index = presetIndex(list, preset.name);
    if (index < list.count) {
        if (list.entries[index] == preset) return ok(id);
        if (!replace) return presetExists;
    } else {
        if (list.count == list.capacity) return presetsFull;
        ++list.count;
    }
    list.entries[index] = preset;
    if (!writePractice(id, data.playback, list)) return storageError;
    entries_[entry].presetCount = list.count;
    return ok(id);
}

MidiResult MidiLibrary::deletePracticePreset(uint32_t id, const char *name) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return unavailable;
    const size_t entry = indexOf(id);
    if (entry == count_) return notFound;
    const size_t length = name ? strnlen(name, PracticePreset::maxNameBytes + 1) : 0;
    if (!length || length > PracticePreset::maxNameBytes || !validName(name, length)) return badPreset;
    PracticeData data;
    if (!readPractice(id, data)) return storageError;
    auto &list = data.presets;
    const size_t index = presetIndex(list, name);
    if (index == list.count) return ok(id);
    std::move(list.entries.begin() + index + 1, list.entries.begin() + list.count, list.entries.begin() + index);
    --list.count;
    if (!writePractice(id, data.playback, list)) return storageError;
    entries_[entry].presetCount = list.count;
    return ok(id);
}
