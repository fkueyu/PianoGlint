// Song library storage implementation.
#include "midi_library_internal.h"

#include "scenes.h"

using namespace midi_library_detail;


void MidiLibrary::begin(bool mounted) {
    const std::lock_guard<std::mutex> lock(mutex_);
    ready_ = false;
    hasRecording_ = false;
    count_ = totalBytes_ = sequence_ = 0;
    char path[nativePathSize];
    if (!mounted || !nativePath(path, directory)) return;
    if (mkdir(path, 0700) != 0 && errno != EEXIST) return;
    if (!readSequence(sequence_) || !recoverBackup(sequence_)) return;
    DIR *dir = opendir(path);
    if (!dir) return;
    bool valid = true;
    while (valid) {
        errno = 0;
        const dirent *file = readdir(dir);
        if (!file) {
            valid = errno == 0;
            break;
        }
        MidiEntry entry{};
        if (!decodeEntry(file->d_name, entry)) continue;
        char relative[pathSize];
        pathFor(entry, relative);
        if (count_ == maxFiles || indexOf(entry.id) != count_ || !fileSize(relative, entry.bytes) ||
            entry.bytes > maxFileBytes || entry.bytes > maxTotalBytes - totalBytes_) {
            valid = false;
            break;
        }
        sequence_ = std::max(sequence_, entry.id);
        PracticeData practice;
        if (readPractice(entry.id, practice)) {
            entry.practice = practice.playback;
            entry.presetCount = practice.presets.count;
        }
        insert(entry);
    }
    closedir(dir);
    if (!valid) {
        hasRecording_ = false;
        return;
    }

    MidiEntry old{0, "旧版录音", 0, true};
    if (count_ < maxFiles && indexOf(0) == count_ && fileSize(recordingPath, old.bytes) && old.bytes &&
        old.bytes <= maxFileBytes && old.bytes <= maxTotalBytes - totalBytes_) {
        char relative[pathSize];
        pathFor(old, relative);
        if (LittleFS.rename(recordingPath, relative)) insert(old);
    }
    if (nativePath(path, uploadPath)) std::remove(path);
    if (nativePath(path, sequenceNextPath)) std::remove(path);
    if (nativePath(path, practiceNextPath)) std::remove(path);
    ready_ = true;
}

size_t MidiLibrary::indexOf(uint32_t id) const {
    for (size_t i = 0; i < count_; ++i) {
        if (entries_[i].id == id) return i;
    }
    return count_;
}

void MidiLibrary::insert(const MidiEntry &entry) {
    const auto end = entries_.begin() + count_;
    const auto position = std::lower_bound(entries_.begin(), end, entry.id,
        [](const MidiEntry &existing, uint32_t id) { return existing.id > id; });
    std::move_backward(position, end, end + 1);
    *position = entry;
    ++count_;
    totalBytes_ += entry.bytes;
    if (entry.recording) hasRecording_ = true;
}

void MidiLibrary::updateRecordingAvailability() {
    hasRecording_ = std::any_of(entries_.begin(), entries_.begin() + count_,
        [](const MidiEntry &entry) { return entry.recording; });
}

size_t MidiLibrary::freeBytes() const {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return 0;
    const size_t total = LittleFS.totalBytes();
    const size_t used = LittleFS.usedBytes();
    return used < total ? std::min(maxTotalBytes - totalBytes_, total - used) : 0;
}

MidiResult MidiLibrary::list(MidiVisitor visitor, void *context) const {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return unavailable;
    if (!visitor) return storageError;
    for (size_t i = 0; i < count_; ++i) {
        if (!visitor(context, entries_[i])) return storageError;
    }
    return ok();
}

MidiResult MidiLibrary::openEntry(const MidiEntry &entry, fs::File &file) const {
    char path[pathSize];
    pathFor(entry, path);
    file = LittleFS.open(path);
    if (!file || file.isDirectory()) {
        file.close();
        return storageError;
    }
    return ok(entry.id);
}

MidiResult MidiLibrary::open(uint32_t id, fs::File &file, MidiEntry *entry) const {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return unavailable;
    const size_t index = indexOf(id);
    if (index == count_) return notFound;
    const auto result = openEntry(entries_[index], file);
    if (entry && !result.error) *entry = entries_[index];
    return result;
}

MidiResult MidiLibrary::openLatestRecording(fs::File &file) const {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return unavailable;
    for (size_t i = 0; i < count_; ++i) {
        if (entries_[i].recording) return openEntry(entries_[i], file);
    }
    return notFound;
}

MidiResult MidiLibrary::rename(uint32_t id, const char *name) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return unavailable;
    const size_t index = indexOf(id);
    if (index == count_) return notFound;
    MidiEntry updated = entries_[index];
    if (!title(name, updated.name)) return badName;
    if (std::strcmp(entries_[index].name, updated.name) == 0) return ok(id);
    char current[pathSize], next[pathSize];
    pathFor(entries_[index], current);
    pathFor(updated, next);
    if (!LittleFS.rename(current, next)) return storageError;
    entries_[index] = updated;
    return ok(id);
}

MidiResult MidiLibrary::remove(uint32_t id) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return unavailable;
    const size_t index = indexOf(id);
    if (index == count_) return notFound;
    char path[pathSize], native[nativePathSize];
    pathFor(entries_[index], path);
    if (!nativePath(native, path) || std::remove(native) != 0) return storageError;
    practicePathFor(id, path);
    if (nativePath(native, path)) std::remove(native);
    totalBytes_ -= entries_[index].bytes;
    std::move(entries_.begin() + index + 1, entries_.begin() + count_, entries_.begin() + index);
    --count_;
    updateRecordingAvailability();
    return ok(id);
}


MidiResult MidiLibrary::save(MidiEntry entry, Writer writer, void *context, MidiValidate validate) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return unavailable;
    if (entry.bytes < 26) return badMidi;
    if (entry.bytes > maxFileBytes) return tooLarge;
    if (count_ == maxFiles || entry.bytes > maxTotalBytes - totalBytes_ || sequence_ == UINT32_MAX) return libraryFull;
    entry.id = sequence_ + 1;
    if (entry.recording) std::snprintf(entry.name, sizeof(entry.name), "录音 %lu", static_cast<unsigned long>(entry.id));

    char staged[nativePathSize];
    if (!nativePath(staged, uploadPath)) return storageError;
    std::FILE *file = std::fopen(staged, "wb");
    if (!file) return storageError;
    const auto written = writer(context, file);
    if (!finish(file, written == WriteStatus::Complete && std::ftell(file) == static_cast<long>(entry.bytes))) {
        std::remove(staged);
        if (written == WriteStatus::Interrupted) return {400, "上传未完成，请重试", 0};
        return storageError;
    }

    if (!entry.recording) {
        bool valid;
        if (validate) {
            fs::File midi = LittleFS.open(uploadPath);
            valid = midi && validate(midi);
            midi.close();
        } else {
            valid = midiChunks(staged, entry.bytes);
        }
        if (!valid) {
            std::remove(staged);
            return badMidi;
        }
    }

    // Reserve the ID durably first. A failed publish can leave a gap, but a deleted ID is never reused.
    if (!writeSequence(entry.id)) {
        std::remove(staged);
        return storageError;
    }
    sequence_ = entry.id;
    char destination[pathSize];
    pathFor(entry, destination);
    if (!LittleFS.rename(uploadPath, destination)) {
        std::remove(staged);
        return storageError;
    }
    insert(entry);
    return ok(entry.id);
}

MidiResult MidiLibrary::upload(const char *name, size_t length, MidiRead reader, void *context,
                                  MidiValidate validate) {
    MidiEntry entry{0, {}, length, false};
    if (!title(name, entry.name)) return badName;
    if (!reader) return storageError;
    struct Upload { MidiRead read; void *context; size_t remaining; } upload{reader, context, length};
    return save(entry, [](void *source, std::FILE *file) {
        auto &input = *static_cast<Upload *>(source);
        uint8_t chunk[512];
        while (input.remaining) {
            const size_t requested = std::min(sizeof(chunk), input.remaining);
            const int received = input.read(input.context, chunk, requested);
            if (received <= 0 || static_cast<size_t>(received) > requested) return WriteStatus::Interrupted;
            if (std::fwrite(chunk, 1, received, file) != static_cast<size_t>(received)) return WriteStatus::Failed;
            input.remaining -= received;
        }
        return WriteStatus::Complete;
    }, &upload, validate);
}
