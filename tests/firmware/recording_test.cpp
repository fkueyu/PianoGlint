#include "../../firmware/piano_glint/src/recording.h"
#include "../../firmware/piano_glint/src/midi_library.h"
#include "fixtures/LittleFS.h"

#include <algorithm>
#include <cassert>
#include <cstring>
#include <fstream>
#include <iterator>
#include <vector>

HostLittleFS LittleFS;

std::vector<uint8_t> readMidi(const std::string &path) {
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

void testDiscard() {
    MidiLibrary library;
    library.begin(true);
    MidiRecorder recorder;
    recorder.begin(true, &library);
    assert(recorder.start(1000, true).code == 200);
    recorder.feed({0x90, 60, 96}, 1010);
    assert(recorder.stop(1020).code == 200);

    fs::File download;
    assert(recorder.openDownload(download).code == 200);
    std::vector<uint8_t> saved;
    for (int byte; (byte = download.read()) != -1;) saved.push_back(static_cast<uint8_t>(byte));
    download.close();

    const auto active = recorder.start(2000, true);
    assert(active.code == 200);
    recorder.feed({0x90, 70, 100}, 2010);
    recorder.feed({0xb0, 64, 127}, 2020);
    auto discarded = recorder.discard(3500, active.status.take);
    assert(discarded.code == 200 && std::strcmp(discarded.status.state, "idle") == 0);
    assert(discarded.status.events == 0 && discarded.status.seconds == 0 && discarded.status.available);
    assert(std::strcmp(discarded.status.reason, "discarded") == 0);
    assert(recorder.discard(3501, active.status.take).code == 200);

    const auto nextTake = recorder.start(3510, true);
    assert(nextTake.code == 200 && nextTake.status.take != active.status.take);
    recorder.feed({0x90, 71, 100}, 3520);
    auto stale = recorder.discard(3521, active.status.take);
    assert(stale.code == 409 && std::strcmp(stale.status.state, "recording") == 0 && stale.status.events == 1);
    recorder.disconnect(4600);
    assert(std::strcmp(recorder.status(4600).state, "pending") == 0);
    const std::string blocked = LittleFS.root + "/pgl-midi/.sequence.next";
    assert(mkdir(blocked.c_str(), 0700) == 0);
    assert(recorder.stop(4700).code == 500);
    discarded = recorder.discard(4701, nextTake.status.take);
    assert(discarded.code == 200 && std::strcmp(discarded.status.state, "idle") == 0);
    assert(discarded.status.events == 0 && discarded.status.seconds == 0 && discarded.status.available);
    assert(std::remove(blocked.c_str()) == 0);

    unsigned songs = 0;
    assert(library.list([](void *context, const MidiEntry &) {
        ++*static_cast<unsigned *>(context);
        return true;
    }, &songs).code == 200 && songs == 1);
    assert(recorder.openDownload(download).code == 200);
    for (uint8_t byte : saved) assert(download.read() == byte);
    assert(download.read() == -1);
    download.close();

    assert(recorder.start(4702, true).code == 200);
    recorder.feed({0x90, 70, 0}, 4701);  // A queued event from the discarded take is ignored.
    recorder.feed({0x90, 75, 100}, 4710);
    assert(recorder.stop(4720).status.events == 1);
    assert(recorder.openDownload(download).code == 200 && download.seek(31) && download.read() == 75);
}

void testAppCues() {
    MidiRecorder recorder;
    recorder.begin(true);
    const auto started = recorder.start(100, true);
    assert(started.code == 200);
    recorder.feed({0x9f, 60, 100}, 110);  // App cue note-on (dedicated channel 15).
    recorder.feed({0x8f, 60, 0}, 120);    // App cue note-off.
    recorder.feed({0x9f, 64, 100}, 130);
    recorder.releaseChannel(15, 140);      // App clear closes any still-held notes.
    const auto state = recorder.status(140);
    assert(state.events == 4);
    assert(recorder.discard(150, state.take).code == 200);
}

void testAppPedal() {
    MidiRecorder recorder;
    recorder.begin(true);
    assert(recorder.start(0, true).code == 200);
    recorder.feed({0x9f, 60, 100}, 10);
    recorder.feed({0xbf, 64, 127}, 20);  // App pedal lands on the cue channel.
    recorder.feed({0xbf, 64, 0}, 30);
    recorder.feed({0x8f, 60, 0}, 40);
    assert(recorder.stop(50).code == 200);
    const auto midi = readMidi(LittleFS.root + "/pgl-last.mid");
    const std::vector<uint8_t> pedalOn{0xbf, 64, 127};
    const std::vector<uint8_t> pedalOff{0xbf, 64, 0};
    assert(std::search(midi.begin(), midi.end(), pedalOn.begin(), pedalOn.end()) != midi.end());
    assert(std::search(midi.begin(), midi.end(), pedalOff.begin(), pedalOff.end()) != midi.end());
    assert(std::remove((LittleFS.root + "/pgl-last.mid").c_str()) == 0);
}

int main(int argc, char **argv) {
    assert(argc == 2);
    LittleFS.root = argv[1];
    const std::string last = LittleFS.root + "/pgl-last.mid";
    const std::string next = last + ".next";
    MidiRecorder recorder;
    recorder.begin(true);

    const uint32_t start = 0xfffffff0;
    assert(recorder.start(start, false).code == 400);
    assert(recorder.start(start, true).code == 200);
    recorder.feed({0x90, 48, 90}, start - 1);  // A timestamp from before start is ignored.
    recorder.feed({0x91, 60, 96}, start + 30);
    recorder.feed({0xb1, 64, 127}, start + 200);
    recorder.feed({0xb1, 7, 64}, start + 250);  // Volume is outside the recording contract.
    recorder.disconnect(start + 460);
    recorder.feed({0x81, 60, 0}, start + 500);
    auto state = recorder.status(start + 500);
    assert(std::strcmp(state.state, "pending") == 0 && std::strcmp(state.reason, "disconnected") == 0);
    assert(state.events == 2 && state.seconds == 0 && !state.available);
    fs::File download;
    assert(recorder.openDownload(download).code == 400);
    assert(recorder.start(start + 550, true).code == 400);
    assert(recorder.stop(start + 570).code == 200);
    assert(recorder.openDownload(download).code == 200 && download);
    download.close();
    const std::vector<uint8_t> expected{
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 1, 244,
        'M', 'T', 'r', 'k', 0, 0, 0, 29,
        0, 0xff, 0x51, 3, 7, 0xa1, 0x20,
        30, 0x91, 60, 96, 0x81, 42, 0xb1, 64, 127,
        0x82, 4, 0x81, 60, 0, 0, 0xb1, 64, 0, 0, 0xff, 0x2f, 0};
    assert(readMidi(last) == expected);

    MidiRecorder rebooted;
    rebooted.begin(true);
    assert(rebooted.status(0).available);
    assert(rebooted.start(1000, true).code == 200);
    assert(rebooted.stop(1500).code == 200);
    assert(std::strcmp(rebooted.status(1500).reason, "empty") == 0);
    assert(readMidi(last) == expected);

    assert(rebooted.start(2000, true).code == 200);
    for (unsigned i = 0; i < 3073; ++i) rebooted.feed({0x90, 65, 100}, 2000 + i);
    state = rebooted.status(6000);
    assert(std::strcmp(state.reason, "capacity") == 0 && state.events == 3072 && state.seconds == 3);
    assert(mkdir(next.c_str(), 0700) == 0);  // Force the temporary file to fail to open.
    assert(rebooted.stop(6000).code == 500);
    assert(std::strcmp(rebooted.status(6000).state, "pending") == 0);
    assert(readMidi(last) == expected);
    assert(std::remove(next.c_str()) == 0);
    assert(rebooted.stop(7000).code == 200);
    assert(readMidi(last).size() == 22 + 7 + 12288 + 8);

    assert(rebooted.start(7000, true).code == 200);
    rebooted.feed({0x92, 64, 100}, 7001);
    rebooted.feed({0x92, 64, 0}, 7002);
    rebooted.tick(307100);
    state = rebooted.status(400000);
    assert(std::strcmp(state.reason, "timeout") == 0 && state.seconds == 300);
    assert(rebooted.stop(400000).code == 200);
    const std::vector<uint8_t> file = readMidi(last);
    assert(file.size() == 22 + 7 + 8 + 6);
    const std::vector<uint8_t> ending{0x92, 0xa7, 0x5e, 0xff, 0x2f, 0};
    assert(std::equal(ending.begin(), ending.end(), file.end() - ending.size()));
    assert(std::remove(last.c_str()) == 0);
    testAppCues();
    testDiscard();
    testAppPedal();
}
