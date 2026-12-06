// Whole-library backup: archive export and restore with rollback.
#include "midi_library_internal.h"

using namespace midi_library_detail;


MidiResult MidiLibrary::archive(size_t length, MidiWrite writer, void *context) {
    if (!writer) return storageError;
    struct Recording { MidiWrite write; void *context; } recording{writer, context};
    return save({0, {}, length, true}, [](void *source, std::FILE *file) {
        auto &input = *static_cast<Recording *>(source);
        return input.write(input.context, file) ? WriteStatus::Complete : WriteStatus::Failed;
    }, &recording, nullptr);
}

MidiResult MidiLibrary::exportBackup(MidiBackupWrite write, void *context) const {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return unavailable;
    if (!write) return storageError;

    uint8_t header[backupHeaderSize];
    const bool namedPresets = std::any_of(entries_.begin(), entries_.begin() + count_,
        [](const MidiEntry &entry) { return entry.presetCount != 0; });
    bool withControls = false;
    for (size_t i = 0; namedPresets && i < count_ && !withControls; ++i) {
        if (!entries_[i].presetCount) continue;
        PracticeData data;
        if (!readPractice(entries_[i].id, data)) return storageError;
        withControls = data.presets.hasFollowControls();
    }
    std::memcpy(header, backupMagic, sizeof(backupMagic) - 1);
    header[backupCountOffset - 1] = withControls ? '3' : namedPresets ? '2' : '1';
    write16(header + backupCountOffset, count_);
    if (!write(context, header, sizeof(header))) return storageError;
    // The library lists newest first. Backups carry oldest first to preserve relative order on import.
    for (size_t i = count_; i > 0; --i) {
        const auto &entry = entries_[i - 1];
        const auto *name = reinterpret_cast<const uint8_t *>(entry.name);
        const size_t nameLength = std::strlen(entry.name);
        uint8_t record[backupEntrySize]{uint8_t(nameLength), uint8_t((entry.recording ? recordingFlag : 0) |
            (entry.practice.loop ? loopFlag : 0))};
        write16(record + 2, entry.practice.speedPercent);
        write32(record + 4, entry.practice.startMs);
        write32(record + 8, entry.practice.endMs);
        write32(record + 12, entry.bytes);
        if (!write(context, record, sizeof(record)) || !write(context, name, nameLength)) return storageError;
        if (namedPresets) {
            PracticeData data;
            if (!readPractice(entry.id, data) || !writePresets([&](const uint8_t *bytes, size_t length) {
                    return write(context, bytes, length);
                }, data.presets, withControls)) return storageError;
        }
        if (!writeMidiBackup(entry, write, context)) return storageError;
    }
    return ok();
}

MidiResult MidiLibrary::importBackup(size_t length, MidiRead read, void *context, MidiValidate validate) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!ready_) return unavailable;
    if (!read) return storageError;
    if (length > maxBackupBytes) return backupTooLarge;

    BackupInput input{read, context, length};
    uint8_t header[backupHeaderSize];
    if (!input.readExact(header, sizeof(header)) || std::memcmp(header, backupMagic, sizeof(backupMagic) - 1) != 0 ||
        header[backupCountOffset - 1] < '1' || header[backupCountOffset - 1] > '3') return badBackup;
    const bool withControls = header[backupCountOffset - 1] == '3';
    const bool namedPresets = header[backupCountOffset - 1] != '1';
    const size_t sourceCount = read16(header + backupCountOffset);
    if (sourceCount > maxFiles) return badBackup;
    if (!sourceCount) return input.remaining ? badBackup : ok();

    const std::unique_ptr<MidiEntry[]> staged(new (std::nothrow) MidiEntry[sourceCount]);
    const std::unique_ptr<PracticePresets[]> stagedPresets(
        namedPresets ? new (std::nothrow) PracticePresets[sourceCount] : nullptr);
    char path[nativePathSize];
    if (!staged || (namedPresets && !stagedPresets) || !nativePath(path, backupDirectory) ||
        !clearBackupStage() || mkdir(path, 0700) != 0)
        return storageError;
    const struct CleanupStage {
        ~CleanupStage() { clearBackupStage(); }
    } cleanup;

    std::array<bool, maxFiles> matched{};
    size_t sourceBytes = 0, stagedBytes = 0, stagedCount = 0;
    for (size_t i = 0; i < sourceCount; ++i) {
        uint8_t record[backupEntrySize];
        if (!input.readExact(record, sizeof(record)) || (record[1] & ~(recordingFlag | loopFlag))) return badBackup;
        MidiEntry entry{};
        const size_t nameLength = record[0];
        entry.recording = (record[1] & recordingFlag) != 0;
        entry.practice = {read16(record + 2), (record[1] & loopFlag) != 0, read32(record + 4), read32(record + 8)};
        entry.bytes = read32(record + 12);
        auto *name = reinterpret_cast<uint8_t *>(entry.name);
        if (nameLength >= sizeof(entry.name) || !input.readExact(name, nameLength) ||
            !validName(entry.name, nameLength) || !validPlaybackOptions(entry.practice) || entry.bytes < 26)
            return badBackup;
        if (entry.bytes > maxFileBytes || entry.bytes > maxTotalBytes - sourceBytes) return backupTooLarge;
        sourceBytes += entry.bytes;
        PracticePresets presets;
        if (namedPresets && !readPresets([&](uint8_t *bytes, size_t length) {
                return input.readExact(bytes, length);
            }, presets, withControls)) return badBackup;
        entry.presetCount = presets.count;

        char slot[pathSize];
        backupSlotPath(stagedCount, slot);
        const auto result = stageMidi(slot, entry.bytes, input, validate);
        if (result.error) return result;
        bool duplicate = false;
        // Match each existing entry at most once so repeated songs in the backup keep their multiplicity.
        for (size_t j = 0; j < count_; ++j) {
            const auto &existing = entries_[j];
            if (matched[j] || existing.bytes != entry.bytes || existing.recording != entry.recording ||
                !(existing.practice == entry.practice) || existing.presetCount != entry.presetCount ||
                std::strcmp(existing.name, entry.name) != 0) continue;
            if (entry.presetCount) {
                PracticeData data;
                if (!readPractice(existing.id, data)) return storageError;
                if (!(data.presets == presets)) continue;
            }
            const auto comparison = compareMidi(existing, slot);
            if (comparison == MidiComparison::Failed) return storageError;
            if (comparison != MidiComparison::Same) continue;
            matched[j] = duplicate = true;
            break;
        }
        if (duplicate) {
            if (!removeIfPresent(slot)) return storageError;
            continue;
        }
        if (stagedCount == maxFiles - count_ || entry.bytes > maxTotalBytes - totalBytes_ - stagedBytes ||
            stagedCount == UINT32_MAX - sequence_) return libraryFull;
        entry.id = sequence_ + stagedCount + 1;
        if (namedPresets) stagedPresets[stagedCount] = presets;
        staged[stagedCount++] = entry;
        stagedBytes += entry.bytes;
    }
    if (input.remaining) return badBackup;
    if (!stagedCount) return ok();

    // Reserve IDs before publishing. A surviving journal means the entire reserved range must be rolled back.
    if (!writeSequence(staged[stagedCount - 1].id)) return storageError;
    sequence_ = staged[stagedCount - 1].id;
    if (!writeBackupJournal(staged[0].id, sequence_)) return storageError;
    bool published = true;
    for (size_t i = 0; i < stagedCount && published; ++i) {
        char slot[pathSize], destination[pathSize];
        const auto &entry = staged[i];
        backupSlotPath(i, slot);
        pathFor(entry, destination);
        published = LittleFS.rename(slot, destination);
        if (published && entry.presetCount) published = writePractice(entry.id, entry.practice, stagedPresets[i]);
        else if (published && !(entry.practice == PlaybackOptions{})) published = writePractice(entry.id, entry.practice);
    }
    if (!published || !removeIfPresent(backupJournalPath)) {
        if (!rollbackBackup(staged[0].id, sequence_)) {
            ready_ = false;
            hasRecording_ = false;
        }
        return storageError;
    }
    for (size_t i = 0; i < stagedCount; ++i) insert(staged[i]);
    return ok(stagedCount);
}
