// Device state types shared by the state declarations and the helpers that only
// need the shapes (SongPtr, PlaybackState, ...).
#pragma once

#include <Arduino.h>
#include <atomic>
#include <memory>

#include "smf.h"

struct MidiQueueStats {
    std::atomic<unsigned> drops{0};
    std::atomic<unsigned> releaseDrops{0};
    std::atomic<unsigned> peak{0};
    std::atomic<unsigned> waitMax{0};
};

enum class PlaybackState : uint8_t { Idle, Playing, Completed, Stopped, Error };

struct ReleaseSong {
    void operator()(SmfSong *song) const {
        song->~SmfSong();
        heap_caps_free(song);
    }
};
using SongPtr = std::unique_ptr<SmfSong, ReleaseSong>;
