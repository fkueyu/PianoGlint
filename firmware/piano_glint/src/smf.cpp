// Standard MIDI File parser implementation.
#include "smf.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <new>

namespace {

uint16_t bigEndian16(const uint8_t *data) {
    return static_cast<uint16_t>((uint16_t(data[0]) << 8) | data[1]);
}

uint32_t bigEndian32(const uint8_t *data) {
    return (uint32_t(bigEndian16(data)) << 16) | bigEndian16(data + 2);
}

enum class EventKind : uint8_t { None, Channel, Tempo, Meter, End };

struct Track {
    uint64_t tick = 0;
    uint32_t offset = 0;
    uint32_t end = 0;
    uint32_t cacheEnd = 0;
    uint32_t cacheStart = 0;
    uint32_t tempo = 0;
    uint8_t beats = 4, unit = 4;
    MidiMessage message{};
    uint8_t runningStatus = 0;
    EventKind pending = EventKind::None;
    uint8_t cache[64];
};

class Decoder {
public:
    Decoder(const SmfReader &source, SmfSong *output) : reader(source), song(output) {}

    SmfError run() {
        if (reader.size > smfMaxFileSize) return SmfError::TooLarge;
        if (!reader.read) return SmfError::ReadFailed;
        uint8_t header[14];
        if (!read(0, header, sizeof(header))) return error;
        if (std::memcmp(header, "MThd", 4) != 0) return SmfError::Malformed;

        const uint32_t headerSize = bigEndian32(header + 4);
        if (headerSize < 6 || headerSize > reader.size - 8) return SmfError::Malformed;
        const uint16_t format = bigEndian16(header + 8);
        const uint16_t declaredTracks = bigEndian16(header + 10);
        const uint16_t division = bigEndian16(header + 12);
        if (format > 1 || (division & 0x8000)) return SmfError::Unsupported;
        if (!division || !declaredTracks || (format == 0 && declaredTracks != 1)) return SmfError::Malformed;
        if (declaredTracks > smfMaxTracks) return SmfError::TooManyTracks;
        // Keep the per-track read caches off the HTTP task's stack.
        tracks.reset(new (std::nothrow) Track[declaredTracks]);
        if (!tracks) return SmfError::OutOfMemory;
        if (!readTracks(8 + headerSize, declaredTracks)) return error;

        uint64_t elapsed = 0;
        uint64_t tick = 0;
        const uint32_t timeScale = division * 1000u;
        const uint64_t timeLimit = uint64_t(smfMaxDurationMs) * timeScale;
        SmfTimingPoint timing;
        if (song) song->division = division;
        appendTiming(timing);
        size_t eventCount = 0;
        while (auto *track = nextTrack(declaredTracks)) {
            const uint64_t delta = track->tick - tick;
            tick = track->tick;
            // Keep fractional microseconds across all tempo changes and check
            // the duration before multiplying a possibly large tick count.
            if (delta > (timeLimit - elapsed) / timing.tempo) return SmfError::TooLong;
            elapsed += delta * timing.tempo;

            if (track->pending == EventKind::End) {
                track->pending = EventKind::None;
                continue;
            }
            if (track->pending == EventKind::Tempo || track->pending == EventKind::Meter) {
                timing.tick = tick * 64;
                timing.elapsed = elapsed * 64;
                if (track->pending == EventKind::Tempo) {
                    timing.tempo = track->tempo;
                } else {
                    timing.barStart = timing.tick;
                    timing.beats = track->beats;
                    timing.unit = track->unit;
                }
                appendTiming(timing);
            } else {
                if (eventCount == SmfSong::maxEvents) return SmfError::TooManyEvents;
                if (song) song->events[eventCount] = {uint32_t(elapsed / timeScale), track->message, uint8_t(track - tracks.get())};
                ++eventCount;
            }
            if (!readEvent(*track)) return error;
        }
        if (song) {
            song->eventCount = eventCount;
            song->durationMs = elapsed / timeScale;
        }
        return SmfError::None;
    }

private:
    const SmfReader &reader;
    SmfSong *song;
    std::unique_ptr<Track[]> tracks;
    SmfError error = SmfError::None;
    size_t timingCapacity = 0;

    void appendTiming(const SmfTimingPoint &point) {
        if (!song || !song->timingAvailable) return;
        if (song->timingCount && song->timing[song->timingCount - 1].tick == point.tick) {
            song->timing[song->timingCount - 1] = point;
            return;
        }
        if (song->timingCount == timingCapacity) {
            const size_t capacity = timingCapacity ? timingCapacity * 2 : 16;
            std::unique_ptr<SmfTimingPoint[]> expanded(new (std::nothrow) SmfTimingPoint[capacity]);
            if (!expanded) {
                song->timing.reset();
                song->timingCount = 0;
                song->timingAvailable = false;
                return;
            }
            if (song->timingCount) std::copy_n(song->timing.get(), song->timingCount, expanded.get());
            song->timing = std::move(expanded);
            timingCapacity = capacity;
        }
        song->timing[song->timingCount++] = point;
    }

    bool fail(SmfError value = SmfError::Malformed) {
        error = value;
        return false;
    }

    bool read(size_t offset, uint8_t *dst, size_t count) {
        if (offset > reader.size || count > reader.size - offset) return fail();
        if (!reader.read(reader.context, offset, dst, count)) return fail(SmfError::ReadFailed);
        return true;
    }

    bool readTracks(size_t cursor, size_t declaredTracks) {
        size_t index = 0;
        while (cursor < reader.size) {
            uint8_t header[8];
            if (!read(cursor, header, sizeof(header))) return false;
            cursor += sizeof(header);
            const uint32_t size = bigEndian32(header + 4);
            if (size > reader.size - cursor) return fail();
            if (std::memcmp(header, "MTrk", 4) == 0) {
                if (index == declaredTracks) return fail();
                auto &track = tracks[index++];
                track.offset = cursor;
                track.end = cursor + size;
            } else if (std::memcmp(header, "MThd", 4) == 0) {
                return fail();
            }
            cursor += size;
        }
        if (index != declaredTracks) return fail();
        for (size_t i = 0; i < index; ++i) {
            if (!readEvent(tracks[i])) return false;
        }
        return true;
    }

    Track *nextTrack(size_t count) {
        Track *next = nullptr;
        for (size_t i = 0; i < count; ++i) {
            auto &track = tracks[i];
            // Resolve simultaneous events by track order, keeping each track's order.
            if (track.pending != EventKind::None && (!next || track.tick < next->tick)) next = &track;
        }
        return next;
    }

    bool byte(Track &track, uint8_t &value) {
        if (track.offset >= track.end) return fail();
        if (track.offset >= track.cacheEnd) {
            const auto count = std::min<size_t>(sizeof(track.cache), track.end - track.offset);
            if (!read(track.offset, track.cache, count)) return false;
            track.cacheStart = track.offset;
            track.cacheEnd = track.offset + count;
        }
        value = track.cache[track.offset++ - track.cacheStart];
        return true;
    }

    bool dataByte(Track &track, uint8_t &value) {
        if (!byte(track, value)) return false;
        if (value & 0x80) return fail();
        return true;
    }

    bool variableLength(Track &track, uint32_t &value) {
        value = 0;
        for (unsigned i = 0; i < 4; ++i) {
            uint8_t part;
            if (!byte(track, part)) return false;
            value = (value << 7) | (part & 0x7f);
            if (!(part & 0x80)) return true;
        }
        return fail();
    }

    bool channel(Track &track, uint8_t first) {
        MidiMessage message{};
        if (first & 0x80) {
            track.runningStatus = first;
            if (!dataByte(track, message.first)) return false;
        } else {
            if (!track.runningStatus) return fail();
            message.first = first;
        }
        message.status = track.runningStatus;
        if (midiDataSize(message.status) == 2 && !dataByte(track, message.second)) return false;
        track.message = message;
        track.pending = EventKind::Channel;
        return true;
    }

    bool readEvent(Track &track) {
        track.pending = EventKind::None;
        while (track.pending == EventKind::None) {
            uint32_t delta;
            uint8_t status;
            if (!variableLength(track, delta) || !byte(track, status)) return false;
            track.tick += delta;
            if (status < 0xf0) return channel(track, status);

            // SMF meta and SysEx events cancel running status for this track.
            track.runningStatus = 0;
            uint8_t type = 0;
            if (status == 0xff) {
                if (!dataByte(track, type)) return false;
            } else if (status != 0xf0 && status != 0xf7) {
                return fail();
            }
            uint32_t length;
            if (!variableLength(track, length)) return false;
            if (length > track.end - track.offset) return fail();

            if (status == 0xff && type == 0x2f) {
                if (length || track.offset != track.end) return fail();
                track.pending = EventKind::End;
            } else if (status == 0xff && type == 0x51) {
                if (length != 3) return fail();
                uint8_t high, mid, low;
                if (!byte(track, high) || !byte(track, mid) || !byte(track, low)) return false;
                track.tempo = (uint32_t(high) << 16) | (uint32_t(mid) << 8) | low;
                if (!track.tempo) return fail();
                track.pending = EventKind::Tempo;
            } else if (status == 0xff && type == 0x58 && length == 4) {
                uint8_t meter[4];
                for (auto &value : meter) if (!byte(track, value)) return false;
                if (meter[0] && meter[1] <= 6) {
                    track.beats = meter[0];
                    track.unit = 1u << meter[1];
                    track.pending = EventKind::Meter;
                }
            } else {
                track.offset += length;
            }
        }
        return true;
    }
};

} // namespace

SmfError decodeSmf(const SmfReader &reader, SmfSong &song, bool collectTiming) {
    song.eventCount = 0;
    song.durationMs = 0;
    song.division = 0;
    song.timing.reset();
    song.timingCount = 0;
    song.timingAvailable = collectTiming;
    return Decoder(reader, &song).run();
}

SmfError validateSmf(const SmfReader &reader) { return Decoder(reader, nullptr).run(); }

const char *smfErrorMessage(SmfError error) {
    switch (error) {
    case SmfError::None: return nullptr;
    case SmfError::ReadFailed: return "读取 MIDI 文件失败";
    case SmfError::TooLarge: return "MIDI 文件大小不能超过 96 KiB";
    case SmfError::Malformed: return "MIDI 文件损坏或不完整";
    case SmfError::Unsupported: return "仅支持使用 PPQN 时间单位的标准 MIDI 0/1 格式";
    case SmfError::TooManyTracks: return "MIDI 文件最多支持 32 个音轨";
    case SmfError::TooManyEvents: return "MIDI 文件最多支持 6000 条通道消息";
    case SmfError::TooLong: return "MIDI 文件最长支持 30 分钟";
    case SmfError::OutOfMemory: return "可用内存不足，无法读取 MIDI 文件";
    }
    return "无法读取 MIDI 文件";
}
