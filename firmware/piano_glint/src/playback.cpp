// Local MIDI playback timeline and follow logic (declared in playback.h).
#include "playback.h"

bool selectPlaybackWindow(const SmfSong &song, PlaybackOptions options, PlaybackWindow &window) {
    if (!validPlaybackOptions(options)) return false;

    const uint32_t endMs = options.endMs ? options.endMs : song.durationMs;
    if (!options.loop) {
        options.startMs = options.endMs = 0;
        window = {options, song.durationMs, 0, song.eventCount};
        return true;
    }
    if (options.startMs >= endMs || endMs > song.durationMs) return false;

    const auto eventAtOrAfter = [&](uint32_t at) {
        const auto *event = std::lower_bound(song.events, song.events + song.eventCount, at,
            [](const SmfEvent &candidate, uint32_t time) { return candidate.atMs < time; });
        return static_cast<size_t>(event - song.events);
    };
    const size_t first = eventAtOrAfter(options.startMs);
    const size_t last = options.endMs ? eventAtOrAfter(endMs) : song.eventCount;
    if (first == last) return false;
    window = {options, endMs, first, last};
    return true;
}

void PlaybackTimeline::begin(PlaybackWindow selected, uint32_t now, uint32_t delayMs) {
    window = selected;
    restart(now, delayMs);
}

void PlaybackTimeline::restart(uint32_t now, uint32_t delayMs) {
    startedAt = now;
    startDelay = delayMs;
    nextEvent = window.firstEvent;
    originMs = window.options.startMs;
    gateMs = noGate;
}

void PlaybackTimeline::resumeFromGate(uint32_t now, uint32_t next) {
    originMs = gateMs;
    startedAt = now;
    startDelay = 0;
    gateMs = next;
}

uint32_t PlaybackTimeline::delayRemaining(uint32_t now) const {
    return startDelay - std::min(startDelay, now - startedAt);
}

uint32_t PlaybackTimeline::position(uint32_t now) const {
    const uint32_t wallTime = now - startedAt;
    const uint64_t elapsed = uint64_t{wallTime - std::min(wallTime, startDelay)} *
        window.options.speedPercent / 100;
    return std::min<uint64_t>(originMs + elapsed, std::min(window.endMs, gateMs));
}

const SmfEvent *PlaybackTimeline::takeDueEvent(const SmfSong &song, uint32_t now) {
    if (nextEvent == window.endEvent || delayRemaining(now)) return nullptr;
    const auto at = song.events[nextEvent].atMs;
    if (at >= gateMs || at > position(now)) return nullptr;
    return &song.events[nextEvent++];
}

const MidiMessage *PlaybackTimeline::takeDue(const SmfSong &song, uint32_t now) {
    const auto *event = takeDueEvent(song, now);
    return event ? &event->message : nullptr;
}

bool PlaybackTimeline::complete(uint32_t now) const {
    return gateMs == noGate && nextEvent == window.endEvent &&
           !delayRemaining(now) && position(now) == window.endMs;
}

void BackingPedal::configure(const SmfSong &song, PlaybackWindow window, MidiPart part) {
    uint16_t backing = 0, practice = 0;
    for (size_t i = 0; i < song.eventCount; ++i) {
        const auto &event = song.events[i];
        if (!isPitchedAttack(event.message)) continue;
        const uint16_t channel = 1U << (event.message.status & 0x0f);
        if (part.contains(event)) practice |= channel;
        else if (i >= window.firstEvent && i < window.endEvent) backing |= channel;
    }
    // A pedal applies to the whole channel, even across separate tracks.
    channels = backing & ~practice;
    std::fill_n(atStart, 16, 0);
    restore = 0;
    for (size_t i = 0; i < window.firstEvent; ++i) {
        const auto message = song.events[i].message;
        if (allows(message)) atStart[message.status & 0x0f] = message.second;
    }
    for (unsigned i = 0; i < 16; ++i) {
        if (atStart[i]) restore |= 1U << i;
    }
    restart();
}

bool BackingPedal::allows(MidiMessage message) const {
    return (message.status & 0xf0) == 0xb0 && message.first == 64 &&
           (channels & (1U << (message.status & 0x0f)));
}

void BackingPedal::restart() { pending = restore; }

bool BackingPedal::takeRestore(MidiMessage &message) {
    if (!pending) return false;
    const unsigned channel = __builtin_ctz(pending);
    pending &= ~(1U << channel);
    message = {uint8_t(0xb0 | channel), 64, atStart[channel]};
    return true;
}

bool FollowTimeline::inRange(uint8_t note) {
    return note >= LightSettings::firstNote && note <= LightSettings::lastNote;
}

bool FollowTimeline::begin(const SmfSong &file, PlaybackWindow selected, Notes mapped, const PianoKeys &keys,
                           MidiPart part, MidiHands hands) {
    song = &file;
    window = selected;
    playable = mapped;
    piano = keys;
    this->part = part;
    this->hands = hands;
    restart();
    return !complete();
}

void FollowTimeline::restart() {
    nextEvent = window.firstEvent;
    advance();
}

// Notes at the same time form a chord. Each must be pressed once, in any order.
// Keep tracking releases across groups and loop boundaries, including MIDI Note On with velocity zero.
PracticePress FollowTimeline::press(MidiMessage message, bool withinWindow) {
    const bool noteOn = (message.status & 0xf0) == 0x90 && message.second && inRange(message.first);
    const size_t index = noteOn ? message.first - LightSettings::firstNote : 0;
    const bool fresh = noteOn && !piano.held[index];
    piano.feed(message);
    if (!fresh || complete()) return PracticePress::Ignored;
    if (!expected.all.test(index)) return PracticePress::WrongPitch;
    if (!withinWindow || !remaining.test(index)) return PracticePress::Ignored;
    remaining.reset(index);
    return PracticePress::Matched;
}

bool FollowTimeline::accept(MidiMessage message, bool withinWindow) {
    return press(message, withinWindow) == PracticePress::Matched;
}

bool FollowTimeline::feed(MidiMessage message, bool repeat) {
    if (!accept(message) || remaining.any()) return false;
    advance();
    if (complete() && repeat && window.options.loop) restart();
    return true;
}

FollowTimeline::Cues FollowTimeline::nextCues() const {
    uint32_t position = 0;
    return peekGroup(position, window.options.loop);
}

uint32_t FollowTimeline::nextPosition() const {
    uint32_t position = 0;
    return peekGroup(position, false).all.any() ? position : window.endMs;
}

void FollowTimeline::advance() {
    expected = readGroup(nextEvent, atMs);
    remaining = expected.all;
    if (complete()) atMs = window.endMs;
}

FollowTimeline::Cues FollowTimeline::readGroup(size_t &event, uint32_t &position) const {
    Cues notes;
    while (event < window.endEvent && notes.all.none()) {
        position = song->events[event].atMs;
        do {
            const auto &candidate = song->events[event++];
            if (!part.contains(candidate) || !isPitchedAttack(candidate.message) || !inRange(candidate.message.first))
                continue;
            const size_t index = candidate.message.first - LightSettings::firstNote;
            if (!playable.test(index)) continue;
            notes.all.set(index);
            const uint8_t hand = hands.hand(candidate);
            if (hand == 1) notes.left.set(index);
            if (hand == 2) notes.right.set(index);
        } while (event < window.endEvent && song->events[event].atMs == position);
    }
    // One physical key represents coincident attacks. Give the left hand priority.
    notes.right &= ~notes.left;
    return notes;
}

FollowTimeline::Cues FollowTimeline::peekGroup(uint32_t &position, bool wrap) const {
    if (complete()) return {};
    size_t event = nextEvent;
    auto notes = readGroup(event, position);
    if (notes.all.none() && wrap) {
        event = window.firstEvent;
        notes = readGroup(event, position);
    }
    return notes;
}
