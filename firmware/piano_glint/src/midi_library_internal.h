// Helpers shared by the song library, practice presets and backup translation
// units. Internal to midi_library*.cpp.
#pragma once

#include "midi_library.h"
#include "scenes.h"
#include "storage_paths.h"

#include <LittleFS.h>
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <memory>
#include <new>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

namespace midi_library_detail {
inline constexpr const char *directory = storage::midiDirectory;
inline constexpr const char *recordingPath = storage::recording;
inline constexpr const char *uploadPath = storage::midiUpload;
inline constexpr const char *sequencePath = storage::midiSequence;
inline constexpr const char *sequenceNextPath = storage::midiSequenceNext;
inline constexpr const char *practiceNextPath = storage::midiPracticeNext;
inline constexpr const char *backupDirectory = storage::midiBackupDirectory;
inline constexpr const char *backupJournalPath = storage::midiBackupJournal;
inline constexpr const char *backupJournalNextPath = storage::midiBackupJournalNext;
inline constexpr char backupMagic[] = "PGLMIDI";  // Followed by the format version.
constexpr size_t backupCountOffset = 8;
constexpr size_t backupHeaderSize = 10;
constexpr size_t backupEntrySize = 16;
constexpr uint8_t recordingFlag = 1;
constexpr uint8_t loopFlag = 2;
constexpr size_t practiceSize = 14;
constexpr uint8_t presetLoop = 1, presetRhythm = 2, presetBacking = 4, presetPreview = 8, presetMetronome = 16;
constexpr size_t presetRecordSize = 14;
constexpr size_t presetControlsSize = 3;
constexpr size_t pathSize = 128;
constexpr size_t nativePathSize = 160;

constexpr MidiResult unavailable{503, "曲库存储不可用", 0};
constexpr MidiResult storageError{500, "曲库文件操作失败，请重试", 0};
constexpr MidiResult notFound{404, "找不到这首曲目", 0};
constexpr MidiResult badName{400, "曲目名称无效，请使用最多 96 个 UTF-8 字节的名称", 0};
constexpr MidiResult badMidi{400, "MIDI 文件格式无效或当前固件不支持", 0};
constexpr MidiResult libraryFull{409, "曲库已满，请删除曲目后重试", 0};
constexpr MidiResult tooLarge{413, "单个 MIDI 文件最大 96 KiB", 0};
constexpr MidiResult badPractice{400, "播放速度或 A–B 循环时间无效", 0};
constexpr MidiResult badPreset{400, "练习预设无效，名称最多 48 个 UTF-8 字节", 0};
constexpr MidiResult presetExists{409, "已有同名练习预设，请确认后再覆盖", 0};
constexpr MidiResult presetsFull{409, "每首曲目最多保存 8 个练习预设", 0};
constexpr MidiResult badBackup{400, "曲库备份格式无效或文件不完整", 0};
constexpr MidiResult backupTooLarge{413, "曲库备份超过容量上限", 0};

inline MidiResult ok(uint32_t id = 0) { return {200, nullptr, id}; }

inline bool nativePath(char (&output)[nativePathSize], const char *relative) {
    const char *mount = LittleFS.mountpoint();
    if (!mount) return false;
    const int length = std::snprintf(output, sizeof(output), "%s%s", mount, relative);
    return length >= 0 && static_cast<size_t>(length) < sizeof(output);
}

inline void pathFor(const MidiEntry &entry, char (&output)[pathSize]) {
    std::snprintf(output, sizeof(output), "%s/%08lx-%c-%s.mid", directory,
                  static_cast<unsigned long>(entry.id), entry.recording ? 'r' : 'u', entry.name);
}

inline void practicePathFor(uint32_t id, char (&output)[pathSize]) {
    std::snprintf(output, sizeof(output), "%s/.%08lx.practice", directory, static_cast<unsigned long>(id));
}

inline bool validName(const char *name, size_t length) {
    if (!length || length >= sizeof(MidiEntry::name) || name[0] == ' ' ||
        name[length - 1] == ' ' || name[length - 1] == '.') return false;

    for (size_t index = 0; index < length;) {
        const uint8_t begin = name[index++];
        if (begin < 0x80) {
            if (begin < 0x20 || begin == 0x7f || std::strchr("<>:\"/\\|?*", begin)) return false;
            continue;
        }
        if (begin < 0xc2 || begin > 0xf4) return false;
        const size_t more = begin < 0xe0 ? 1 : begin < 0xf0 ? 2 : 3;
        if (more > length - index) return false;
        const uint8_t next = name[index];
        if ((begin == 0xc2 && next < 0xa0) || (begin == 0xe0 && next < 0xa0) ||
            (begin == 0xed && next >= 0xa0) || (begin == 0xf0 && next < 0x90) ||
            (begin == 0xf4 && next >= 0x90)) return false;
        for (size_t i = 0; i < more; ++i) {
            if ((static_cast<uint8_t>(name[index++]) & 0xc0) != 0x80) return false;
        }
    }
    return true;
}

inline bool title(const char *name, char (&output)[97]) {
    if (!name) return false;
    size_t length = strnlen(name, sizeof(output) + 5);
    if (length == sizeof(output) + 5) return false;
    if (length >= 5 && strcasecmp(name + length - 5, ".midi") == 0) length -= 5;
    else if (length >= 4 && strcasecmp(name + length - 4, ".mid") == 0) length -= 4;
    if (!validName(name, length)) return false;
    std::memcpy(output, name, length);
    output[length] = '\0';
    return true;
}

inline bool decodeEntry(const char *fileName, MidiEntry &entry) {
    const size_t length = std::strlen(fileName);
    if (length < 16 || std::strcmp(fileName + length - 4, ".mid") != 0 ||
        fileName[8] != '-' || fileName[10] != '-' || (fileName[9] != 'r' && fileName[9] != 'u') ||
        !validName(fileName + 11, length - 15)) return false;
    entry.id = 0;
    for (unsigned i = 0; i < 8; ++i) {
        const char digit = fileName[i];
        if (digit >= '0' && digit <= '9') entry.id = (entry.id << 4) | (digit - '0');
        else if (digit >= 'a' && digit <= 'f') entry.id = (entry.id << 4) | (digit - 'a' + 10);
        else return false;
    }
    entry.recording = fileName[9] == 'r';
    if (entry.id == 0 && !entry.recording) return false;
    std::memcpy(entry.name, fileName + 11, length - 15);
    entry.name[length - 15] = '\0';
    return true;
}

inline bool fileSize(const char *relative, size_t &size) {
    char path[nativePathSize];
    struct stat info{};
    if (!nativePath(path, relative) || stat(path, &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0) return false;
    size = info.st_size;
    return true;
}

inline uint16_t read16(const uint8_t *bytes) {
    return (uint16_t(bytes[0]) << 8) | bytes[1];
}

inline void write16(uint8_t *bytes, uint16_t value) {
    bytes[0] = uint8_t(value >> 8);
    bytes[1] = uint8_t(value);
}

inline uint32_t read32(const uint8_t *bytes) {
    return (uint32_t(bytes[0]) << 24) | (uint32_t(bytes[1]) << 16) | (uint32_t(bytes[2]) << 8) | bytes[3];
}

inline void write32(uint8_t *bytes, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) bytes[i] = uint8_t(value >> (24 - 8 * i));
}

inline bool readSequence(uint32_t &sequence) {
    char path[nativePathSize];
    if (!nativePath(path, sequencePath)) return false;
    std::FILE *file = std::fopen(path, "rb");
    if (!file) return errno == ENOENT;
    uint8_t bytes[5];
    const size_t count = std::fread(bytes, 1, sizeof(bytes), file);
    const bool valid = count == 4 && !std::ferror(file);
    std::fclose(file);
    if (valid) sequence = read32(bytes);
    return valid;
}

inline bool finish(std::FILE *file, bool valid) {
    const bool synced = valid && std::fflush(file) == 0 && fsync(fileno(file)) == 0;
    return std::fclose(file) == 0 && synced;
}

inline bool writeSequence(uint32_t sequence) {
    char path[nativePathSize];
    if (!nativePath(path, sequenceNextPath)) return false;
    std::FILE *file = std::fopen(path, "wb");
    if (!file) return false;
    uint8_t bytes[4];
    write32(bytes, sequence);
    if (finish(file, std::fwrite(bytes, 1, sizeof(bytes), file) == sizeof(bytes)) &&
        LittleFS.rename(sequenceNextPath, sequencePath)) return true;
    std::remove(path);
    return false;
}

struct PracticeData {
    PlaybackOptions playback{};
    PracticePresets presets{};
};

inline bool validPreset(const PracticePreset &preset, size_t length) {
    const auto &part = preset.part;
    return length <= PracticePreset::maxNameBytes && validName(preset.name, length) &&
        validPlaybackOptions(preset.playback) && part.track >= -1 && part.track < int(smfMaxTracks) &&
        part.channel >= -1 && part.channel < 16 && part.channel != 9 &&
        (part.track < 0 || part.channel < 0) && preset.countIn <= CountIn::EveryLoop &&
        (!preset.backing || part.selected()) && preset.hands.valid() && validPracticePedal(preset.restartPedal);
}

inline size_t presetIndex(const PracticePresets &presets, const char *name) {
    size_t index = 0;
    while (index < presets.count && std::strcmp(presets.entries[index].name, name) != 0) ++index;
    return index;
}

// Both the LittleFS sidecar and versioned backups use the same preset records.
template <typename Read>
inline bool readPresets(Read read, PracticePresets &presets, bool withControls) {
    uint8_t count;
    if (!read(&count, 1) || count > PracticePresets::capacity) return false;
    for (size_t i = 0; i < count; ++i) {
        uint8_t row[presetRecordSize];
        if (!read(row, sizeof(row)) || (row[2] & ~31) || row[4] > smfMaxTracks || row[5] > 16) return false;
        const size_t length = row[0];
        auto &preset = presets.entries[i];
        if (length > PracticePreset::maxNameBytes || !read(reinterpret_cast<uint8_t *>(preset.name), length))
            return false;
        preset.name[length] = '\0';
        preset.playback = {row[1], bool(row[2] & presetLoop), read32(row + 6), read32(row + 10)};
        preset.rhythm = row[2] & presetRhythm;
        preset.backing = row[2] & presetBacking;
        preset.previewNext = row[2] & presetPreview;
        preset.metronome = row[2] & presetMetronome;
        preset.countIn = CountIn(row[3]);
        preset.part = {int8_t(int(row[4]) - 1), int8_t(int(row[5]) - 1)};
        if (withControls) {
            uint8_t controls[presetControlsSize];
            if (!read(controls, sizeof(controls))) return false;
            preset.hands = {controls[0], controls[1]};
            preset.restartPedal = controls[2];
        }
        if (!validPreset(preset, length) || presetIndex(presets, preset.name) != i) return false;
        ++presets.count;
    }
    return true;
}

template <typename Write>
inline bool writePresets(Write write, const PracticePresets &presets, bool withControls) {
    const uint8_t count = presets.count;
    if (!write(&count, 1)) return false;
    for (size_t i = 0; i < presets.count; ++i) {
        const auto &preset = presets.entries[i];
        const size_t length = std::strlen(preset.name);
        const uint8_t flags = (preset.playback.loop ? presetLoop : 0) | (preset.rhythm ? presetRhythm : 0) |
            (preset.backing ? presetBacking : 0) | (preset.previewNext ? presetPreview : 0) |
            (preset.metronome ? presetMetronome : 0);
        uint8_t row[presetRecordSize]{uint8_t(length), uint8_t(preset.playback.speedPercent), flags,
            uint8_t(preset.countIn), uint8_t(preset.part.track + 1), uint8_t(preset.part.channel + 1)};
        write32(row + 6, preset.playback.startMs);
        write32(row + 10, preset.playback.endMs);
        const uint8_t controls[presetControlsSize]{preset.hands.left, preset.hands.right, preset.restartPedal};
        if (!write(row, sizeof(row)) || !write(reinterpret_cast<const uint8_t *>(preset.name), length) ||
            (withControls && !write(controls, sizeof(controls)))) return false;
    }
    return true;
}

inline bool readPractice(uint32_t id, PracticeData &data) {
    char relative[pathSize], path[nativePathSize];
    practicePathFor(id, relative);
    if (!nativePath(path, relative)) return false;
    std::FILE *file = std::fopen(path, "rb");
    if (!file) return errno == ENOENT;
    uint8_t bytes[practiceSize];
    const auto read = [&](uint8_t *output, size_t length) {
        return std::fread(output, 1, length, file) == length;
    };
    bool valid = read(bytes, sizeof(bytes)) && !std::memcmp(bytes, "PGP", 3) &&
        bytes[3] >= 1 && bytes[3] <= 3 && bytes[5] <= 1;
    if (valid) {
        data.playback = {bytes[4], bytes[5] != 0, read32(bytes + 6), read32(bytes + 10)};
        valid = validPlaybackOptions(data.playback) &&
            (bytes[3] == 1 || readPresets(read, data.presets, bytes[3] == 3));
    }
    valid = valid && std::fgetc(file) == EOF && !std::ferror(file);
    std::fclose(file);
    return valid;
}

inline bool writePractice(uint32_t id, const PlaybackOptions &options, const PracticePresets &presets = {}) {
    char relative[pathSize], staged[nativePathSize];
    practicePathFor(id, relative);
    if (!nativePath(staged, practiceNextPath)) return false;
    std::FILE *file = std::fopen(staged, "wb");
    if (!file) return false;
    const auto write = [&](const uint8_t *bytes, size_t length) {
        return std::fwrite(bytes, 1, length, file) == length;
    };
    const bool withControls = presets.hasFollowControls();
    uint8_t bytes[practiceSize]{'P', 'G', 'P', uint8_t(withControls ? 3 : presets.count ? 2 : 1),
        uint8_t(options.speedPercent), uint8_t(options.loop)};
    write32(bytes + 6, options.startMs);
    write32(bytes + 10, options.endMs);
    if (finish(file, write(bytes, sizeof(bytes)) && (!presets.count || writePresets(write, presets, withControls))) &&
        LittleFS.rename(practiceNextPath, relative)) return true;
    std::remove(staged);
    return false;
}

inline bool midiChunks(const char *path, size_t length) {
    std::FILE *file = std::fopen(path, "rb");
    if (!file) return false;
    uint8_t header[14];
    bool valid = std::fread(header, 1, sizeof(header), file) == sizeof(header) &&
        std::memcmp(header, "MThd", 4) == 0 && header[8] == 0 && header[9] <= 1 &&
        (header[12] || header[13]) && !(header[12] & 0x80);
    unsigned tracks = valid ? (header[10] << 8) | header[11] : 0;
    size_t offset = valid ? size_t(read32(header + 4)) : 0;
    valid = valid && offset >= 6 && offset <= length - 8 && tracks && (header[9] || tracks == 1);
    offset += 8;
    unsigned found = 0;
    while (valid && offset < length) {
        uint8_t chunk[8];
        valid = length - offset >= sizeof(chunk) && std::fseek(file, offset, SEEK_SET) == 0 &&
            std::fread(chunk, 1, sizeof(chunk), file) == sizeof(chunk);
        if (!valid) break;
        const uint32_t chunkLength = read32(chunk + 4);
        offset += sizeof(chunk);
        valid = chunkLength <= length - offset && std::memcmp(chunk, "MThd", 4) != 0;
        if (std::memcmp(chunk, "MTrk", 4) == 0) valid = valid && ++found <= tracks && chunkLength >= 4;
        if (!valid) break;
        offset += chunkLength;
    }
    std::fclose(file);
    return valid && offset == length && found == tracks;
}
// Only staged files use these numbered slots. Final filenames retain their existing format.
inline void backupSlotPath(size_t index, char (&relative)[pathSize]) {
    std::snprintf(relative, sizeof(relative), "%s/%lu.mid", backupDirectory, static_cast<unsigned long>(index));
}

inline bool removeIfPresent(const char *relative) {
    char path[nativePathSize];
    return nativePath(path, relative) && (std::remove(path) == 0 || errno == ENOENT);
}

inline bool clearBackupStage() {
    char path[nativePathSize];
    if (!nativePath(path, backupDirectory)) return false;
    // Never remove a journal from the cleanup path. It may be needed for recovery.
    if (rmdir(path) == 0 || errno == ENOENT) return true;
    for (size_t i = 0; i < MidiLibrary::maxFiles; ++i) {
        char relative[pathSize];
        backupSlotPath(i, relative);
        if (!removeIfPresent(relative)) return false;
    }
    return removeIfPresent(backupJournalNextPath) && rmdir(path) == 0;
}

inline bool writeBackupJournal(uint32_t first, uint32_t last) {
    char path[nativePathSize];
    if (!nativePath(path, backupJournalNextPath)) return false;
    std::FILE *file = std::fopen(path, "wb");
    if (!file) return false;
    uint8_t bytes[12]{'P', 'G', 'B', 1};
    write32(bytes + 4, first);
    write32(bytes + 8, last);
    return finish(file, std::fwrite(bytes, 1, sizeof(bytes), file) == sizeof(bytes)) &&
        LittleFS.rename(backupJournalNextPath, backupJournalPath);
}

inline bool rollbackBackup(uint32_t first, uint32_t last) {
    char path[nativePathSize];
    if (!nativePath(path, directory)) return false;
    // Close the directory before each deletion so directory offsets cannot skip entries.
    for (;;) {
        DIR *dir = opendir(path);
        if (!dir) return false;
        MidiEntry entry{};
        errno = 0;
        const dirent *file;
        while ((file = readdir(dir))) {
            if (decodeEntry(file->d_name, entry) && entry.id >= first && entry.id <= last) break;
        }
        const bool found = file != nullptr;
        const bool readError = !found && errno != 0;
        closedir(dir);
        if (readError) return false;
        if (!found) break;
        char relative[pathSize];
        pathFor(entry, relative);
        if (!removeIfPresent(relative)) return false;
    }
    for (uint32_t id = first; ; ++id) {
        char relative[pathSize];
        practicePathFor(id, relative);
        if (!removeIfPresent(relative)) return false;
        if (id == last) break;
    }
    return removeIfPresent(backupJournalPath);
}

inline bool recoverBackup(uint32_t sequence) {
    char path[nativePathSize];
    if (!nativePath(path, backupJournalPath)) return false;
    std::FILE *file = std::fopen(path, "rb");
    if (file) {
        uint8_t bytes[13]{};
        const bool valid = std::fread(bytes, 1, sizeof(bytes), file) == 12 && !std::ferror(file) &&
            std::memcmp(bytes, "PGB\1", 4) == 0;
        std::fclose(file);
        const uint32_t first = read32(bytes + 4), last = read32(bytes + 8);
        if (!valid || !first || first > last || last != sequence || last - first >= MidiLibrary::maxFiles ||
            !rollbackBackup(first, last)) return false;
    } else if (errno != ENOENT) {
        return false;
    }
    clearBackupStage();
    return true;
}

struct BackupInput {
    MidiRead read;
    void *context;
    size_t remaining;

    bool readExact(uint8_t *output, size_t length) {
        if (length > remaining) return false;
        remaining -= length;
        while (length) {
            const int received = read(context, output, length);
            if (received <= 0 || static_cast<size_t>(received) > length) return false;
            output += received;
            length -= received;
        }
        return true;
    }
};

inline MidiResult stageMidi(const char *relative, size_t length, BackupInput &input, MidiValidate validate) {
    char path[nativePathSize];
    if (!nativePath(path, relative)) return storageError;
    std::FILE *file = std::fopen(path, "wb");
    if (!file) return storageError;
    uint8_t chunk[512];
    while (length) {
        const size_t count = std::min(length, sizeof(chunk));
        if (!input.readExact(chunk, count)) {
            std::fclose(file);
            return badBackup;
        }
        if (std::fwrite(chunk, 1, count, file) != count) {
            std::fclose(file);
            return storageError;
        }
        length -= count;
    }
    if (!finish(file, true)) return storageError;
    if (validate) {
        fs::File midi = LittleFS.open(relative);
        if (!midi) return storageError;
        return validate(midi) ? ok() : badMidi;
    }
    size_t bytes;
    if (!fileSize(relative, bytes)) return storageError;
    return midiChunks(path, bytes) ? ok() : badMidi;
}

enum class MidiComparison { Same, Different, Failed };

inline MidiComparison compareMidi(const MidiEntry &existing, const char *staged) {
    char relative[pathSize], path[nativePathSize];
    pathFor(existing, relative);
    if (!nativePath(path, relative)) return MidiComparison::Failed;
    using FilePtr = std::unique_ptr<std::FILE, decltype(&std::fclose)>;
    const FilePtr left(std::fopen(path, "rb"), std::fclose);
    if (!nativePath(path, staged)) return MidiComparison::Failed;
    const FilePtr right(std::fopen(path, "rb"), std::fclose);
    if (!left || !right) return MidiComparison::Failed;
    uint8_t first[256], second[sizeof(first)];
    size_t remaining = existing.bytes;
    while (remaining) {
        const size_t count = std::min(sizeof(first), remaining);
        if (std::fread(first, 1, count, left.get()) != count || std::fread(second, 1, count, right.get()) != count)
            return MidiComparison::Failed;
        if (std::memcmp(first, second, count) != 0) return MidiComparison::Different;
        remaining -= count;
    }
    return MidiComparison::Same;
}

inline bool writeMidiBackup(const MidiEntry &entry, MidiBackupWrite write, void *context) {
    char relative[pathSize], path[nativePathSize];
    pathFor(entry, relative);
    if (!nativePath(path, relative)) return false;
    std::FILE *file = std::fopen(path, "rb");
    if (!file) return false;
    uint8_t chunk[512];
    size_t remaining = entry.bytes;
    bool complete = true;
    while (remaining && complete) {
        const size_t count = std::min(remaining, sizeof(chunk));
        complete = std::fread(chunk, 1, count, file) == count && write(context, chunk, count);
        remaining -= count;
    }
    complete = complete && std::fgetc(file) == EOF && !std::ferror(file);
    return std::fclose(file) == 0 && complete;
}
}  // namespace midi_library_detail
