// Rhythm-practice judging: timing results and issue lists.
#pragma once

#include "playback.h"

struct RhythmResults {
    unsigned early = 0, onTime = 0, late = 0, missed = 0;
};

enum class RhythmIssueKind : uint8_t { WrongPitch, Missed };

struct RhythmIssue {
    uint32_t position;
    uint8_t pitch;
    RhythmIssueKind kind;
};

struct RhythmTiming {
    uint32_t position;
    int16_t offsetMs;
    uint8_t pitch;
};

template <typename Entry, size_t Capacity>
class RhythmLog {
public:
    static constexpr size_t capacity = Capacity;

    void push(Entry entry) {
        events[next] = entry;
        next = (next + 1) % capacity;
        if (count < capacity) ++count;
        else truncated = true;
    }

    void clear() { next = count = 0; truncated = false; }
    size_t size() const { return count; }
    bool overflowed() const { return truncated; }
    const Entry &at(size_t index) const {
        return events[(next + capacity - count + index) % capacity];
    }

private:
    Entry events[capacity]{};
    size_t next = 0, count = 0;
    bool truncated = false;
};

using RhythmIssueLog = RhythmLog<RhythmIssue, 64>;
using RhythmTimingLog = RhythmLog<RhythmTiming, 256>;

class RhythmPractice {
public:
    void begin(const FollowTimeline &follow, uint16_t speedPercent) {
        results = {};
        issues.clear();
        timing.clear();
        speed = speedPercent;
        tolerance = 45 * speedPercent / 100;
        limit = 150 * speedPercent / 100;
        restart(follow);
    }

    void restart(const FollowTimeline &follow) { setDeadline(follow); }

    // Keep the original clock moving. A midpoint divides neighbouring groups
    // when two notes are closer together than the maximum timing window.
    bool advance(FollowTimeline &follow, uint32_t position, bool end = false) {
        bool changed = false;
        while (!follow.complete() && (end || position > deadline)) {
            const auto &remaining = follow.remainingGroup();
            results.missed += remaining.count();
            for (size_t i = 0; i < remaining.size(); ++i) {
                if (remaining.test(i))
                    issues.push({follow.position(), uint8_t(LightSettings::firstNote + i), RhythmIssueKind::Missed});
            }
            follow.advance();
            setDeadline(follow);
            changed = true;
        }
        return changed;
    }

    bool feed(FollowTimeline &follow, MidiMessage message, uint32_t position) {
        const auto offset = int32_t(position) - int32_t(follow.position());
        const auto press = follow.press(message, offset >= -int32_t(limit) && position <= deadline);
        if (press == PracticePress::WrongPitch) issues.push({position, message.first, RhythmIssueKind::WrongPitch});
        if (press != PracticePress::Matched) return false;
        // The timeline uses original song time. Report elapsed playing time.
        const int32_t elapsedMs = offset * 100 / speed;
        timing.push({follow.position(), int16_t(elapsedMs), message.first});
        if (offset < -int32_t(tolerance)) ++results.early;
        else if (offset > int32_t(tolerance)) ++results.late;
        else ++results.onTime;
        return true;
    }

    RhythmResults results;
    RhythmIssueLog issues;
    RhythmTimingLog timing;

private:
    void setDeadline(const FollowTimeline &follow) {
        const auto at = follow.position();
        const auto next = follow.nextPosition();
        deadline = at + std::min(limit, (next - at) / 2);
    }

    uint32_t tolerance = 0, limit = 0, deadline = 0;
    uint16_t speed = 100;
};
