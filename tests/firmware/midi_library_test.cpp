#include "../../firmware/piano_glint/src/midi_library.h"
#include "../../firmware/piano_glint/src/recording.h"
#include "fixtures/LittleFS.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

HostLittleFS LittleFS;

const std::vector<uint8_t> midi{
    'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 1, 244,
    'M', 'T', 'r', 'k', 0, 0, 0, 4, 0, 0xff, 0x2f, 0};

struct Input {
    const std::vector<uint8_t> &bytes;
    size_t offset = 0;

    static int read(void *context, uint8_t *buffer, size_t length) {
        auto &input = *static_cast<Input *>(context);
        const size_t count = std::min(length, input.bytes.size() - input.offset);
        std::copy_n(input.bytes.data() + input.offset, count, buffer);
        input.offset += count;
        return count;
    }
};

std::vector<MidiEntry> entries(MidiLibrary &library) {
    std::vector<MidiEntry> result;
    assert(library.list([](void *context, const MidiEntry &entry) {
        static_cast<std::vector<MidiEntry> *>(context)->push_back(entry);
        return true;
    }, &result).code == 200);
    return result;
}

struct Output {
    std::vector<uint8_t> bytes;

    static bool write(void *context, const uint8_t *data, size_t size) {
        auto &output = *static_cast<Output *>(context);
        output.bytes.insert(output.bytes.end(), data, data + size);
        return true;
    }
};

void testBackup(const std::string &root) {
    const auto newStorage = [&](const char *name) {
        LittleFS.root = root + name;
        assert(mkdir(LittleFS.root.c_str(), 0700) == 0);
    };
    newStorage("/backup-source");
    MidiLibrary source;
    source.begin(true);
    Output empty;
    assert(source.exportBackup(Output::write, &empty).code == 200);
    assert((empty.bytes == std::vector<uint8_t>{'P', 'G', 'L', 'M', 'I', 'D', 'I', '1', 0, 0}));
    Input emptyInput{empty.bytes};
    assert(source.importBackup(empty.bytes.size(), Input::read, &emptyInput).id == 0);

    for (unsigned i = 0; i < 2; ++i) {
        Input input{midi};
        assert(source.upload("重复的曲子", midi.size(), Input::read, &input).code == 200);
    }
    MidiRecorder recorder;
    recorder.begin(true, &source);
    assert(recorder.start(10, true).code == 200);
    recorder.feed({0x90, 68, 96}, 20);
    assert(recorder.stop(40).code == 200);
    assert(source.rename(3, "保存的录音.mid.mid").code == 200);
    const PlaybackOptions practice{75, true, 1, 18};
    assert(source.setPractice(3, practice).code == 200);
    const auto original = entries(source);
    Output backup;
    assert(source.exportBackup(Output::write, &backup).code == 200);
    assert(backup.bytes[8] == 0 && backup.bytes[9] == 3);
    assert(backup.bytes[10] == std::strlen("重复的曲子") && backup.bytes[11] == 0);
    assert(source.exportBackup([](void *, const uint8_t *, size_t) { return false; }, nullptr).code == 500);

    newStorage("/backup-target");
    MidiLibrary target;
    target.begin(true);
    Input existing{midi};
    assert(target.upload("设备自己的曲子", midi.size(), Input::read, &existing).id == 1);
    const auto restore = [&](const std::vector<uint8_t> &bytes) {
        Input input{bytes};
        return target.importBackup(bytes.size(), Input::read, &input);
    };
    auto corrupt = backup.bytes;
    corrupt[corrupt.size() - original[0].bytes] = 'X';
    assert(restore(corrupt).code == 400 && entries(target).size() == 1);
    corrupt = backup.bytes;
    corrupt.push_back(0);
    assert(restore(corrupt).code == 400 && entries(target).size() == 1);
    corrupt = backup.bytes;
    corrupt[12] = 0xff;
    assert(restore(corrupt).code == 400 && entries(target).size() == 1);
    corrupt = backup.bytes;
    corrupt.pop_back();
    Input interrupted{corrupt};
    assert(target.importBackup(backup.bytes.size(), Input::read, &interrupted).code == 400);
    assert(entries(target).size() == 1);
    assert(target.importBackup(MidiLibrary::maxBackupBytes + 1, Input::read, &interrupted).code == 413);

    const std::string tempPractice = LittleFS.root + "/pgl-midi/.practice.next";
    assert(mkdir(tempPractice.c_str(), 0700) == 0);
    assert(restore(backup.bytes).code == 500 && entries(target).size() == 1);
    assert(std::remove(tempPractice.c_str()) == 0);
    MidiLibrary rolledBack;
    rolledBack.begin(true);
    assert(entries(rolledBack).size() == 1 && !rolledBack.hasRecording());

    auto restored = restore(backup.bytes);
    assert(restored.code == 200 && restored.id == 3);
    const auto files = entries(target);
    assert(files.size() == 4 && files[3].id == 1);
    for (size_t i = 0; i < original.size(); ++i) {
        assert(std::strcmp(files[i].name, original[i].name) == 0);
        assert(files[i].recording == original[i].recording && files[i].bytes == original[i].bytes);
        assert(files[i].practice == original[i].practice);
    }
    fs::File recording;
    assert(target.openLatestRecording(recording).code == 200 && recording.seek(31) && recording.read() == 68);
    recording.close();
    restored = restore(backup.bytes);
    assert(restored.code == 200 && restored.id == 0 && entries(target).size() == 4);
    interrupted.offset = 0;
    assert(target.importBackup(backup.bytes.size(), Input::read, &interrupted).code == 400);
    MidiLibrary rebooted;
    rebooted.begin(true);
    assert(entries(rebooted).size() == 4 && entries(rebooted)[0].practice == practice);
    assert(std::strcmp(entries(rebooted)[3].name, "设备自己的曲子") == 0);

    for (size_t i = files.size(); i < MidiLibrary::maxFiles; ++i) {
        Input input{midi};
        assert(target.upload("填满曲库", midi.size(), Input::read, &input).code == 200);
    }
    restored = restore(backup.bytes);
    assert(restored.code == 200 && restored.id == 0);
    assert(target.rename(files[0].id, "改名的录音").code == 200);
    assert(restore(backup.bytes).code == 409 && entries(target).size() == MidiLibrary::maxFiles);
}

void testBackupRecovery(const std::string &root) {
    LittleFS.root = root + "/backup-recovery";
    assert(mkdir(LittleFS.root.c_str(), 0700) == 0);
    MidiLibrary library;
    library.begin(true);
    Input existing{midi};
    assert(library.upload("保留曲目", midi.size(), Input::read, &existing).id == 1);

    const auto write = [](const char *path, const std::vector<uint8_t> &bytes) {
        std::ofstream output(LittleFS.root + path, std::ios::binary);
        output.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
        assert(output.good());
    };
    // Model loss of power after two renames, before the third and before the journal was removed.
    assert(mkdir((LittleFS.root + "/pgl-midi/.backup").c_str(), 0700) == 0);
    write("/pgl-midi/.sequence", {0, 0, 0, 4});
    write("/pgl-midi/.backup/.journal", {'P', 'G', 'B', 1, 0, 0, 0, 2, 0, 0, 0, 4});
    write("/pgl-midi/00000002-u-部分导入.mid", midi);
    write("/pgl-midi/00000003-r-导入的录音.mid", midi);
    write("/pgl-midi/.00000003.practice", {'P', 'G', 'P', 1, 75, 1, 0, 0, 0, 1, 0, 0, 0, 2});
    write("/pgl-midi/.backup/2.mid", midi);

    MidiLibrary rebooted;
    rebooted.begin(true);
    assert(entries(rebooted).size() == 1 && !rebooted.hasRecording());
    assert(!LittleFS.exists("/pgl-midi/.00000003.practice") && !LittleFS.exists("/pgl-midi/.backup"));
    existing.offset = 0;
    assert(rebooted.upload("重启后新增", midi.size(), Input::read, &existing).id == 5);
}

std::vector<uint8_t> midiPaddedTo(size_t length) {
    const size_t junk = length - midi.size() - 8;
    auto result = midi;
    result.insert(result.end(), {'J', 'U', 'N', 'K', 0, uint8_t(junk >> 16), uint8_t(junk >> 8), uint8_t(junk)});
    result.resize(length);
    return result;
}

void testFullBackup(const std::string &root) {
    LittleFS.root = root + "/backup-full";
    assert(mkdir(LittleFS.root.c_str(), 0700) == 0);
    MidiLibrary full;
    full.begin(true);
    const auto padded = midiPaddedTo(32 * 1024);
    // Exactly 96 UTF-8 bytes per name as well as maximum MIDI bytes and item count.
    const std::string name(96, 'a');
    for (size_t i = 0; i < 24; ++i) {
        Input input{padded};
        assert(full.upload(name.c_str(), padded.size(), Input::read, &input).code == 200);
    }
    assert(full.freeBytes() == 0);
    Output backup;
    assert(full.exportBackup(Output::write, &backup).code == 200);
    assert(backup.bytes.size() == 789130);
    Input input{backup.bytes};
    const auto result = full.importBackup(backup.bytes.size(), Input::read, &input);
    assert(result.code == 200 && result.id == 0 && entries(full).size() == 24);
    assert(!LittleFS.exists("/pgl-midi/.backup"));

    // Same names and sizes alone cannot match a modified file.
    backup.bytes.back() = 1;
    input.offset = 0;
    assert(full.importBackup(backup.bytes.size(), Input::read, &input).code == 409);
    assert(full.freeBytes() == 0 && entries(full).size() == 24);
    assert(!LittleFS.exists("/pgl-midi/.backup"));
}

void testNamedPracticePresets(const std::string &root) {
    const auto newStorage = [&](const char *name) {
        LittleFS.root = root + name;
        assert(mkdir(LittleFS.root.c_str(), 0700) == 0);
    };
    newStorage("/preset-source");
    MidiLibrary source;
    source.begin(true);
    Input input{midi};
    assert(source.upload("练习曲", midi.size(), Input::read, &input).id == 1);
    const PlaybackOptions previous{90, true, 100, 180};
    assert(source.setPractice(1, previous).code == 200);

    PracticePreset first{}, second{};
    std::strcpy(first.name, "左手前奏");
    first.playback = {75, true, 120, 350};
    first.part.track = 2;
    first.rhythm = first.backing = first.previewNext = first.metronome = true;
    first.countIn = CountIn::EveryLoop;
    std::strcpy(second.name, "副歌慢练");
    second.playback = {50, true, 350, 850};
    second.part.channel = 3;
    second.backing = true;
    assert(source.savePracticePreset(1, first, false).code == 200);
    assert(source.savePracticePreset(1, second, false).code == 200);
    assert(source.savePracticePreset(1, second, false).code == 200);  // Retry is idempotent.
    second.playback.speedPercent = 60;
    assert(source.savePracticePreset(1, second, false).code == 409);
    assert(source.savePracticePreset(1, second, true).code == 200);
    assert(entries(source).front().practice == previous);
    assert(source.rename(1, "更名后的练习曲").code == 200);
    assert(source.setPractice(1, {100, false, 0, 0}).code == 200);
    Output oldBackup;
    assert(source.exportBackup(Output::write, &oldBackup).code == 200);
    assert(std::memcmp(oldBackup.bytes.data(), "PGLMIDI2", 8) == 0);
    second.hands = {1, 2};
    second.restartPedal = 67;
    assert(source.savePracticePreset(1, second, true).code == 200);

    MidiLibrary rebooted;
    rebooted.begin(true);
    PracticePresets original;
    assert(rebooted.listPracticePresets(1, original).code == 200 && original.count == 2);
    assert(original.entries[0] == first && original.entries[1] == second);
    assert(entries(rebooted).front().presetCount == 2);

    Output backup;
    assert(rebooted.exportBackup(Output::write, &backup).code == 200);
    assert(std::memcmp(backup.bytes.data(), "PGLMIDI3", 8) == 0);
    newStorage("/preset-target");
    MidiLibrary target;
    target.begin(true);
    const auto restore = [&](const std::vector<uint8_t> &bytes) {
        Input archived{bytes};
        return target.importBackup(bytes.size(), Input::read, &archived);
    };
    auto corrupt = backup.bytes;
    const size_t countOffset = 10 + 16 + std::strlen("更名后的练习曲");
    corrupt[countOffset] = PracticePresets::capacity + 1;
    assert(restore(corrupt).code == 400 && entries(target).empty());
    const std::string pending = LittleFS.root + "/pgl-midi/.practice.next";
    assert(mkdir(pending.c_str(), 0700) == 0);
    assert(restore(backup.bytes).code == 500 && entries(target).empty());
    assert(std::remove(pending.c_str()) == 0);
    assert(restore(backup.bytes).id == 1 && restore(backup.bytes).id == 0);
    const auto id = entries(target).front().id;
    PracticePresets restored;
    assert(target.listPracticePresets(id, restored).code == 200 && restored == original);
    assert(target.deletePracticePreset(id, first.name).code == 200);
    assert(target.listPracticePresets(id, restored).code == 200 && restored.count == 1 && restored.entries[0] == second);
    assert(target.remove(id).code == 200);
    assert(target.listPracticePresets(id, restored).code == 404);
    assert(restore(oldBackup.bytes).id == 1);
    assert(target.listPracticePresets(entries(target).front().id, restored).code == 200);
    assert(!restored.entries[1].hands.enabled() && restored.entries[1].restartPedal == 0);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    testNamedPracticePresets(argv[1]);
    LittleFS.root = argv[1];
    {
        std::ofstream old(LittleFS.root + "/pgl-last.mid", std::ios::binary);
        old.write(reinterpret_cast<const char *>(midi.data()), midi.size());
    }
    MidiLibrary library;
    library.begin(true);
    assert(entries(library).size() == 1 && entries(library)[0].id == 0 && library.hasRecording());
    assert(library.rename(0, "自己的曲子").code == 200);
    assert(library.rename(0, "../越界").code == 400);
    assert(library.rename(0, "\xc0\xaf非法").code == 400);

    MidiRecorder recorder;
    recorder.begin(true, &library);
    assert(recorder.start(10, true).code == 200);
    recorder.feed({0x90, 60, 96}, 20);
    assert(recorder.stop(30).code == 200);
    assert(recorder.start(35, true).code == 200);
    recorder.feed({0x90, 64, 96}, 40);
    assert(recorder.stop(50).code == 200);

    Input input{midi};
    auto result = library.upload("上传的曲子.MIDI", midi.size(), Input::read, &input);
    assert(result.code == 200 && result.id == 3);
    auto files = entries(library);
    assert(files.size() == 4 && files[0].id == 3 && files[1].id == 2 && files[2].id == 1 && files[3].id == 0);
    assert(std::strcmp(files[0].name, "上传的曲子") == 0 && !files[0].recording && files[0].bytes == midi.size());
    assert(std::strcmp(files[3].name, "自己的曲子") == 0 && files[3].recording);
    assert(files[0].practice == PlaybackOptions{});
    const PlaybackOptions slowLoop{75, true, 125, 900};
    assert(library.setPractice(3, slowLoop).code == 200);
    assert(library.setPractice(999, slowLoop).code == 404);
    assert(library.setPractice(3, {75, true, 900, 125}).code == 400);
    const std::string pendingPractice = LittleFS.root + "/pgl-midi/.practice.next";
    assert(mkdir(pendingPractice.c_str(), 0700) == 0);
    assert(library.setPractice(3, {100, false, 0, 0}).code == 500);
    assert(std::remove(pendingPractice.c_str()) == 0);
    assert(library.rename(3, "练习曲").code == 200);
    assert(entries(library)[0].practice == slowLoop);
    MidiLibrary restoredPractice;
    restoredPractice.begin(true);
    assert(entries(restoredPractice)[0].practice == slowLoop);
    fs::File file;
    assert(recorder.openDownload(file).code == 200);
    assert(file.seek(31) && file.read() == 64);
    file.close();

    input.offset = 0;
    assert(library.upload("短传输", midi.size() + 1, Input::read, &input).code == 400);
    input.offset = 0;
    assert(library.upload("校验失败", midi.size(), Input::read, &input, [](fs::File &) { return false; }).code == 400);
    auto badMidi = midi;
    badMidi[21] = 5;  // The track declares more bytes than the file contains.
    Input badInput{badMidi};
    assert(library.upload("坏轨道", badMidi.size(), Input::read, &badInput).code == 400);
    assert(library.upload("太大", 96 * 1024 + 1, Input::read, &input).code == 413);
    input.offset = 0;
    const std::string stagedSequence = LittleFS.root + "/pgl-midi/.sequence.next";
    assert(mkdir(stagedSequence.c_str(), 0700) == 0);
    assert(library.upload("不能提交", midi.size(), Input::read, &input).code == 500);
    assert(std::remove(stagedSequence.c_str()) == 0);
    assert(entries(library).size() == 4);

    assert(library.remove(3).code == 200);
    assert(library.open(3, file).code == 404);
    assert(!LittleFS.exists("/pgl-midi/.00000003.practice"));
    MidiLibrary rebooted;
    rebooted.begin(true);
    input.offset = 0;
    result = rebooted.upload("重启后", midi.size(), Input::read, &input);
    assert(result.code == 200 && result.id == 4);
    for (size_t i = entries(rebooted).size(); i < 24; ++i) {
        input.offset = 0;
        assert(rebooted.upload("同名可共存", midi.size(), Input::read, &input).code == 200);
    }
    assert(rebooted.upload("已满", midi.size(), Input::read, &input).code == 409);

    MidiRecorder pending;
    pending.begin(true, &rebooted);
    assert(pending.start(60, true).code == 200);
    pending.feed({0x90, 60, 127}, 80);
    auto stop = pending.stop(90);
    assert(stop.code == 409 && std::strcmp(stop.status.state, "pending") == 0);
    assert(rebooted.remove(0).code == 200);
    assert(pending.stop(100).code == 200);
    assert(entries(rebooted).size() == 24 && rebooted.open(0, file).code == 404);
    MidiLibrary afterDelete;
    afterDelete.begin(true);
    assert(afterDelete.open(0, file).code == 404);

    testBackup(argv[1]);
    testBackupRecovery(argv[1]);
    testFullBackup(argv[1]);

    LittleFS.root = std::string(argv[1]) + "/byte-cap";
    assert(mkdir(LittleFS.root.c_str(), 0700) == 0);
    MidiLibrary quota;
    quota.begin(true);
    constexpr size_t largeSize = 96 * 1024;
    const auto large = midiPaddedTo(largeSize);
    for (unsigned i = 0; i < 8; ++i) {
        Input largeInput{large};
        assert(quota.upload("占用空间", large.size(), Input::read, &largeInput).code == 200);
    }
    assert(quota.freeBytes() == 0 && quota.upload("超配额", midi.size(), Input::read, &input).code == 409);
    assert(quota.remove(1).code == 200 && quota.freeBytes() == largeSize);
}
