// Practice count-in and metronome click scheduling.
#pragma once

#include "playback.h"

struct PracticeClick {
    uint32_t at = 0;
    bool accent = false;
};

// Where the beat grid is right now, for the strip's visual metronome.
struct BeatPhase {
    bool running = false;   // a beat grid is being tracked
    bool countIn = false;   // inside the count-in bar
    bool hasBeat = false;   // at least one beat already started
    bool accent = false;    // the most recent beat is a downbeat
    unsigned index = 0;     // count-in beat index (0-based)
    unsigned intro = 0;     // number of count-in beats
    uint32_t sinceMs = 0;   // ms since the most recent beat started
};

struct PracticeClicks {
    static constexpr size_t capacity = 40;
    PracticeClick beats[capacity]{};
    size_t count = 0;
    uint32_t cycle = 0;
};

class PracticeMetronome {
public:
    void configure(const SmfSong &file, PlaybackWindow selected, CountIn mode, bool audible) {
        song = &file;
        window = selected;
        countIn = mode;
        metronome = audible;
    }

    uint32_t restart(uint32_t now, bool first) {
        ++cycle;
        startedAt = now;
        const bool count = countIn == CountIn::EveryLoop || (first && countIn == CountIn::Once);
        introBeats = count ? timingAt(scoreTime(window.options.startMs)).beats : 0;
        lead = (count || metronome) ? 350 : 0;  // Time for the browser to queue the first sound.
        if (count) {
            const auto &meter = timingAt(scoreTime(window.options.startMs));
            beatUs = uint64_t{meter.tempo} * 4 * 100 / (meter.unit * window.options.speedPercent);
        }
        if (first && countIn == CountIn::Legacy) delay = 1500;
        else delay = lead + uint32_t((beatUs * introBeats + 999) / 1000);
        return delay;
    }

    bool audible(uint32_t now) const { return metronome || (introBeats && now - startedAt < delay); }

    PracticeClicks upcoming(uint32_t now) const {
        constexpr uint32_t horizon = 1600, minGap = 40;
        PracticeClicks clicks;
        clicks.cycle = cycle;
        const uint32_t elapsed = now - startedAt;
        const uint32_t limit = elapsed + horizon;
        uint32_t next = elapsed;
        const auto append = [&](uint32_t offset, bool accent) {
            clicks.beats[clicks.count++] = {startedAt + offset, accent};
            next = offset + minGap;
        };

        if (introBeats && elapsed < delay) {
            for (unsigned beat = 0; beat < introBeats; ++beat) {
                const uint32_t at = lead + uint32_t(beatUs * beat / 1000);
                if (at > limit) break;
                if (at >= next && clicks.count < PracticeClicks::capacity) append(at, beat == 0);
            }
        }
        if (!metronome || delay > limit) return clicks;

        const auto start = scoreTime(window.options.startMs);
        const auto end = scoreTime(window.endMs);
        const uint64_t speed = window.options.speedPercent;
        const uint64_t oneMs = scoreTime(1);
        while (clicks.count < PracticeClicks::capacity && next <= limit) {
            const uint32_t playedMs = next > delay ? next - delay : 0;
            const uint64_t target = start + playedMs * oneMs * speed / 100;
            if (target >= end) break;

            uint64_t beatAt;
            bool accent;
            if (!findBeat(target, end, beatAt, accent)) break;
            const uint64_t divisor = oneMs * speed;
            const uint32_t at = delay + uint32_t(((beatAt - start) * 100 + divisor - 1) / divisor);
            if (at > limit) break;
            append(at, accent);
        }
        return clicks;
    }

    BeatPhase phase(uint32_t now) const {
        BeatPhase out;
        out.intro = introBeats;
        const uint32_t beatMs = uint32_t((beatUs + 999) / 1000);
        const uint32_t elapsed = now - startedAt;
        if (introBeats && elapsed < delay) {
            out.running = true;
            out.countIn = true;
            if (elapsed < lead || !beatMs) {
                out.accent = true;
                return out;
            }
            const uint32_t offset = elapsed - lead;
            out.hasBeat = true;
            out.index = offset / beatMs;
            out.sinceMs = offset % beatMs;
            out.accent = out.index == 0;
            return out;
        }
        if (elapsed < delay) return out;  // lead-in before the first beat
        if (!song) return out;
        out.running = true;
        const uint64_t start = scoreTime(window.options.startMs);
        const uint64_t end = scoreTime(window.endMs);
        const uint64_t oneMs = scoreTime(1);
        const uint64_t speed = window.options.speedPercent;
        const uint64_t divisor = oneMs * speed;
        const uint64_t target = start + uint64_t(elapsed - delay) * oneMs * speed / 100;
        const uint64_t windowScore = scoreTime(600);
        const uint64_t from = target > windowScore ? target - windowScore : 0;
        const auto wallAt = [&](uint64_t at) {
            return delay + uint32_t(((at - start) * 100 + divisor - 1) / divisor);
        };
        // Beats are only a pulse wide, so walking the last 600 ms finds the one
        // that most recently started without keeping a second cursor.
        uint64_t at = 0, last = 0;
        bool accent = false, lastAccent = false, foundBeat = false;
        bool found = findBeat(from, end, at, accent);
        while (found && at <= target) {
            last = at;
            lastAccent = accent;
            foundBeat = true;
            found = findBeat(at + 1, end, at, accent);
        }
        if (!foundBeat) return out;
        out.hasBeat = true;
        out.accent = lastAccent;
        out.sinceMs = elapsed - wallAt(last);
        return out;
    }

private:
    uint64_t scoreTime(uint32_t ms) const { return uint64_t{ms} * song->division * 64000; }

    size_t timingIndex(uint64_t elapsed) const {
        const auto *points = song->timing.get();
        return std::upper_bound(points, points + song->timingCount, elapsed,
            [](uint64_t time, const SmfTimingPoint &point) { return time < point.elapsed; }) - points - 1;
    }

    const SmfTimingPoint &timingAt(uint64_t elapsed) const { return song->timing[timingIndex(elapsed)]; }

    bool findBeat(uint64_t target, uint64_t end, uint64_t &at, bool &accent) const {
        const auto *points = song->timing.get();
        const auto *last = points + song->timingCount;
        const auto *current = points + timingIndex(target);
        const uint64_t length = uint32_t{song->division} * 256 / current->unit;
        const uint64_t delta = target - current->elapsed;
        const uint64_t tick = current->tick + (delta + current->tempo - 1) / current->tempo;
        const uint64_t beat = (tick - current->barStart + length - 1) / length;
        const uint64_t beatTick = current->barStart + beat * length;

        // A meter change starts a new bar. Tempo changes in between only
        // affect the conversion from the chosen beat's tick to song time.
        const auto *meter = std::upper_bound(current + 1, last, current->barStart,
            [](uint64_t origin, const SmfTimingPoint &point) { return origin < point.barStart; });
        if (meter != last && meter->tick <= beatTick) {
            at = meter->elapsed;
            accent = true;
        } else {
            const auto *tempo = std::upper_bound(current, meter, beatTick,
                [](uint64_t position, const SmfTimingPoint &point) { return position < point.tick; }) - 1;
            at = tempo->elapsed + (beatTick - tempo->tick) * tempo->tempo;
            accent = beat % current->beats == 0;
        }
        return at < end;
    }

    const SmfSong *song = nullptr;
    PlaybackWindow window{};
    CountIn countIn = CountIn::Off;
    bool metronome = false;
    uint32_t cycle = 0, startedAt = 0, lead = 0, delay = 0;
    unsigned introBeats = 0;
    uint64_t beatUs = 0;
};
