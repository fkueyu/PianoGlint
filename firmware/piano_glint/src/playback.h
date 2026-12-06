// Local MIDI playback: options, count-in, playback timeline and follow logic.
#pragma once

#include "smf.h"
#include "piano_keys.h"

#include <algorithm>
#include <bitset>

enum class CountIn : uint8_t { Off, Once, EveryLoop, Legacy };

struct PlaybackOptions {
    static constexpr uint16_t minSpeed = 25;
    static constexpr uint16_t maxSpeed = 200;
    uint16_t speedPercent = 100;
    bool loop = false;
    uint32_t startMs = 0;
    uint32_t endMs = 0;  // Zero uses the end of the file.

    bool operator==(const PlaybackOptions &other) const {
        return speedPercent == other.speedPercent && loop == other.loop &&
               startMs == other.startMs && endMs == other.endMs;
    }
};

inline bool validPlaybackOptions(const PlaybackOptions &options) {
    return options.speedPercent >= PlaybackOptions::minSpeed && options.speedPercent <= PlaybackOptions::maxSpeed &&
           options.startMs <= smfMaxDurationMs &&
           (!options.endMs || (options.endMs > options.startMs && options.endMs <= smfMaxDurationMs));
}

struct PlaybackWindow {
    PlaybackOptions options{};
    uint32_t endMs = 0;
    size_t firstEvent = 0;
    size_t endEvent = 0;
};

bool selectPlaybackWindow(const SmfSong &song, PlaybackOptions options, PlaybackWindow &window);

class PlaybackTimeline {
public:
    static constexpr uint32_t noGate = UINT32_MAX;

    void begin(PlaybackWindow selected, uint32_t now, uint32_t delayMs = 0);
    void restart(uint32_t now, uint32_t delayMs = 0);
    void waitAt(uint32_t at) { gateMs = at; }
    void resumeFromGate(uint32_t now, uint32_t next = noGate);

    bool waiting(uint32_t now) const { return position(now) == gateMs; }
    uint32_t delayRemaining(uint32_t now) const;
    uint32_t position(uint32_t now) const;
    const SmfEvent *takeDueEvent(const SmfSong &song, uint32_t now);
    const MidiMessage *takeDue(const SmfSong &song, uint32_t now);
    bool complete(uint32_t now) const;
    bool repeats() const { return window.options.loop; }

private:
    PlaybackWindow window{};
    uint32_t startedAt = 0, startDelay = 0, originMs = 0, gateMs = noGate;
    size_t nextEvent = 0;
};

struct MidiPart {
    int8_t track = -1;
    int8_t channel = -1;

    bool selected() const { return track >= 0 || channel >= 0; }
    bool contains(const SmfEvent &event) const {
        return (track < 0 || event.track == track) &&
               (channel < 0 || (event.message.status & 0x0f) == channel);
    }
};

struct MidiHands {
    static constexpr uint8_t channelBase = smfMaxTracks;
    static constexpr uint8_t off = 255;
    uint8_t left = off, right = off;

    bool enabled() const { return left != off; }
    bool valid() const {
        if (!enabled()) return right == off;
        return left != right && left < channelBase + 16 && right < channelBase + 16 &&
               (left < channelBase) == (right < channelBase) &&
               left != channelBase + 9 && right != channelBase + 9;
    }

    uint8_t hand(const SmfEvent &event) const {
        if (!enabled()) return 0;
        const uint8_t source = left < channelBase ? event.track : channelBase + (event.message.status & 15);
        return source == left ? 1 : source == right ? 2 : 0;
    }
};

inline bool isPitchedAttack(MidiMessage message) {
    return (message.status & 0xf0) == 0x90 && message.status != 0x99 && message.second;
}

inline bool isBackingNote(const SmfEvent &event, MidiPart part) {
    const auto status = event.message.status;
    return !part.contains(event) && (status & 0x0f) != 9 &&
           ((status & 0xf0) == 0x80 || (status & 0xf0) == 0x90);
}

class BackingPedal {
public:
    void configure(const SmfSong &song, PlaybackWindow window, MidiPart part);
    bool allows(MidiMessage message) const;
    void restart();
    bool takeRestore(MidiMessage &message);

private:
    uint16_t channels = 0, restore = 0, pending = 0;
    uint8_t atStart[16]{};
};

enum class PracticePress : uint8_t { Ignored, WrongPitch, Matched };

class FollowTimeline {
public:
    using Notes = std::bitset<LightSettings::noteCount>;
    struct Cues {
        Notes all, left, right;
    };

    bool begin(const SmfSong &file, PlaybackWindow selected, Notes mapped, const PianoKeys &keys,
               MidiPart part = {}, MidiHands hands = {});
    void restart();
    void syncKeys(const PianoKeys &keys) { piano = keys; }
    PracticePress press(MidiMessage message, bool withinWindow);
    bool accept(MidiMessage message, bool withinWindow = true);
    bool feed(MidiMessage message, bool repeat = true);

    const Notes &group() const { return expected.all; }
    const Cues &cues() const { return expected; }
    Notes nextGroup() const { return nextCues().all; }
    Cues nextCues() const;
    uint32_t nextPosition() const;
    const Notes &remainingGroup() const { return remaining; }
    void advance();
    bool complete() const { return expected.all.none(); }
    uint32_t position() const { return atMs; }

private:
    static bool inRange(uint8_t note);
    Cues readGroup(size_t &event, uint32_t &position) const;
    Cues peekGroup(uint32_t &position, bool wrap) const;

    const SmfSong *song = nullptr;
    PlaybackWindow window{};
    PianoKeys piano{};
    MidiPart part;
    MidiHands hands;
    Cues expected;
    Notes playable, remaining;
    size_t nextEvent = 0;
    uint32_t atMs = 0;
};
