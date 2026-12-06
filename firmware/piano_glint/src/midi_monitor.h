// Rolling MIDI monitor buffer for the device page.
#pragma once

#include <Arduino.h>
#include <cJSON.h>
#include <atomic>

#include "ble_midi.h"

class MidiMonitor {
public:
    enum class Source : uint8_t { App, Piano, File };

    void add(Source source, MidiMessage message, uint32_t now) {
        const uint32_t requested = lastPoll;
        if (!requested || now - requested > 4000) return;
        portENTER_CRITICAL(&lock);
        events[next] = {source, message, now};
        next = (next + 1) % capacity;
        if (used < capacity) ++used;
        portEXIT_CRITICAL(&lock);
    }

    const char *snapshot(cJSON *out, uint32_t now) {
        Event copy[capacity];
        portENTER_CRITICAL(&lock);
        const size_t count = used;
        for (size_t i = 0; i < count; ++i) copy[i] = events[(next + capacity - count + i) % capacity];
        portEXIT_CRITICAL(&lock);
        lastPoll = now;
        auto *array = cJSON_AddArrayToObject(out, "events");
        if (!array) return "无法读取 MIDI 监视数据";
        constexpr const char *sources[]{"app", "piano", "file"};
        for (size_t i = 0; i < count; ++i) {
            const auto &item = copy[i];
            if (now - item.ms > 4000) continue;
            auto *row = cJSON_CreateObject();
            if (!row) return "无法读取 MIDI 监视数据";
            cJSON_AddItemToArray(array, row);
            cJSON_AddStringToObject(row, "source", sources[static_cast<unsigned>(item.source)]);
            cJSON_AddNumberToObject(row, "ms", item.ms);
            cJSON_AddNumberToObject(row, "status", item.message.status);
            cJSON_AddNumberToObject(row, "data1", item.message.first);
            cJSON_AddNumberToObject(row, "data2", item.message.second);
        }
        return nullptr;
    }

private:
    static constexpr size_t capacity = 24;
    struct Event {
        Source source;
        MidiMessage message;
        uint32_t ms;
    };
    Event events[capacity]{};
    size_t next = 0, used = 0;
    portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
    std::atomic<uint32_t> lastPoll{0};
};
