#include "library_commands.h"

#include "device_actions.h"
#include "device_state.h"
#include "piano_roll.h"
#include "settings_backup.h"
#include "smf.h"
#include "web_config.h"

bool addFollowControls(cJSON *out, MidiHands hands, uint8_t pedal) {
    if (hands.enabled()) {
        const int selectors[]{hands.left, hands.right};
        auto value = pianoglint::own(cJSON_CreateIntArray(selectors, 2));
        if (!value || !cJSON_AddItemToObject(out, "hands", value.get())) return false;
        value.release();
    }
    return !pedal || cJSON_AddNumberToObject(out, "restart_pedal", pedal);
}

void playbackStatus(cJSON *out) {
    constexpr const char *states[]{"idle", "playing", "completed", "stopped", "error"};
    const auto state = playbackState.load();
    char id[12]{};
    if (state != PlaybackState::Idle) snprintf(id, sizeof(id), "%lu", (unsigned long)playbackId.load());
    cJSON_AddStringToObject(out, "state", states[static_cast<unsigned>(state)]);
    cJSON_AddStringToObject(out, "id", id);
    cJSON_AddStringToObject(out, "mode", playbackRhythm ? "rhythm" : playbackFollow ? "follow" : "play");
    cJSON_AddNumberToObject(out, "window_start_ms", playbackStart.load());
    cJSON_AddNumberToObject(out, "window_end_ms", playbackEnd.load());
    cJSON_AddNumberToObject(out, "countdown_ms", playbackCountdown.load());
    if (state == PlaybackState::Playing) {
        PracticeClicks snapshot;
        portENTER_CRITICAL(&practiceClicksLock);
        const bool active = practiceClicksActive;
        if (active) snapshot = practiceClicks;
        portEXIT_CRITICAL(&practiceClicksLock);
        if (active) {
            if (auto *clicks = cJSON_AddObjectToObject(out, "metronome")) {
                cJSON_AddNumberToObject(clicks, "cycle", snapshot.cycle);
                cJSON_AddNumberToObject(clicks, "clock_ms", millis());
                if (auto *beats = cJSON_AddArrayToObject(clicks, "beats")) {
                    for (size_t i = 0; i < snapshot.count; ++i) {
                        if (auto *beat = cJSON_CreateArray()) {
                            cJSON_AddItemToArray(beats, beat);
                            cJSON_AddItemToArray(beat, cJSON_CreateNumber(snapshot.beats[i].at));
                            cJSON_AddItemToArray(beat, cJSON_CreateBool(snapshot.beats[i].accent));
                        }
                    }
                }
            }
        }
    }
    const int track = playbackTrack, channel = playbackChannel;
    if (track >= 0) cJSON_AddNumberToObject(out, "track", track);
    if (channel >= 0) cJSON_AddNumberToObject(out, "channel", channel);
    if (playbackRhythm) {
        const uint32_t reviewId = playbackReviewId;
        if (state != PlaybackState::Playing && reviewId)
            cJSON_AddNumberToObject(out, "review_id", reviewId);
        if (auto *results = cJSON_AddObjectToObject(out, "rhythm")) {
            cJSON_AddNumberToObject(results, "early", rhythmEarly.load());
            cJSON_AddNumberToObject(results, "on_time", rhythmOnTime.load());
            cJSON_AddNumberToObject(results, "late", rhythmLate.load());
            cJSON_AddNumberToObject(results, "missed", rhythmMissed.load());
        }
    }
    cJSON_AddBoolToObject(out, "preview_next", playbackPreviewNext.load());
    cJSON_AddBoolToObject(out, "backing", playbackBacking.load());
    addFollowControls(out, playbackHands.load(), playbackRestartPedal.load());
    cJSON_AddNumberToObject(out, "position_ms", playbackPosition.load());
    cJSON_AddNumberToObject(out, "duration_ms", playbackDuration.load());
    cJSON_AddNumberToObject(out, "speed_percent", playbackSpeed.load());
    cJSON_AddBoolToObject(out, "loop", playbackRepeats.load());
    cJSON_AddStringToObject(out, "error", playbackError.load());
}


bool parseSongId(const cJSON *body, uint32_t &id) {
    const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(body, "id"));
    if (!text || !*text || (*text == '0' && text[1])) return false;
    uint64_t value = 0;
    for (; *text; ++text) {
        if (*text < '0' || *text > '9') return false;
        value = value * 10 + (*text - '0');
        if (value > UINT32_MAX) return false;
    }
    id = value;
    return true;
}

SmfReader songReader(fs::File &file) {
    return {&file, file.size(), [](void *context, size_t offset, uint8_t *bytes, size_t length) {
        auto &input = *static_cast<fs::File *>(context);
        return input.seek(offset) && input.read(bytes, length) == length;
    }};
}

const char *webOpenSong(const cJSON *body, fs::File &file) {
    uint32_t id = 0;
    if (cJSON_GetArraySize(body) != 1 || !parseSongId(body, id)) return "请选择有效的 MIDI 曲目";
    return songLibrary.open(id, file).error;
}

const char *webUploadSong(const char *name, size_t size, MidiRead read, void *context) {
    return songLibrary.upload(name, size, read, context, [](fs::File &file) {
        return validateSmf(songReader(file)) == SmfError::None;
    }).error;
}

SongPtr loadLibrarySong(uint32_t id, const char *&error, bool collectTiming) {
    fs::File file;
    error = songLibrary.open(id, file).error;
    if (error) return {};
    void *memory = heap_caps_malloc(sizeof(SmfSong), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!memory) memory = heap_caps_malloc(sizeof(SmfSong), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (!memory) {
        error = "曲库内存不足，请确认已启用 OPI PSRAM";
        return {};
    }
    SongPtr song(new (memory) SmfSong);
    const SmfError decoded = decodeSmf(songReader(file), *song, collectTiming);
    file.close();
    if (decoded == SmfError::None) return song;
    error = smfErrorMessage(decoded);
    return {};
}

const char *webPreviewSong(const cJSON *body, WebWrite write, void *context) {
    uint32_t id = 0;
    const auto *tracks = pianoglint::get(body, "tracks");
    const auto *measures = pianoglint::get(body, "measures");
    if (cJSON_GetArraySize(body) != 1 + (tracks != nullptr) + (measures != nullptr) ||
        (tracks && !cJSON_IsBool(tracks)) || (measures && !cJSON_IsBool(measures)) ||
        !parseSongId(body, id)) return "请选择有效的 MIDI 曲目";
    const bool withMeasures = cJSON_IsTrue(measures);
    const char *error = nullptr;
    const auto song = loadLibrarySong(id, error, withMeasures);
    if (!song) return error;
    return writePianoRoll(*song, [&](const uint8_t *bytes, size_t length) {
        return write(context, bytes, length);
    }, cJSON_IsTrue(tracks), withMeasures) ? nullptr : "发送 MIDI 预览失败";
}

bool parseLibraryPractice(const cJSON *value, PlaybackOptions &options) {
    using namespace pianoglint;
    const auto *speed = get(value, "speed_percent");
    const auto *loop = get(value, "loop");
    const auto *start = get(value, "start_ms");
    const auto *end = get(value, "end_ms");
    if (!cJSON_IsObject(value) || !cJSON_IsBool(loop) ||
        !integer(speed, PlaybackOptions::minSpeed, PlaybackOptions::maxSpeed) ||
        !integer(start, 0, smfMaxDurationMs) || !integer(end, 0, smfMaxDurationMs)) return false;
    options = {uint16_t(number(speed)), cJSON_IsTrue(loop), uint32_t(number(start)), uint32_t(number(end))};
    return true;
}

const char *validateLibraryPractice(uint32_t id, const PlaybackOptions &options) {
    if (!validPlaybackOptions(options)) return "请检查 A、B 点，B 点须晚于 A 点";
    if (options.loop || options.startMs || options.endMs) {
        const char *error = nullptr;
        const auto song = loadLibrarySong(id, error, false);
        if (!song) return error;
        auto segment = options;
        segment.loop = true;
        PlaybackWindow window;
        if (!selectPlaybackWindow(*song, segment, window))
            return "循环片段超出曲目范围，或片段内没有 MIDI 事件";
    }
    return nullptr;
}

const char *saveLibraryPractice(uint32_t id, const cJSON *value) {
    PlaybackOptions options;
    if (pianoglint::size(value) != 4 || !parseLibraryPractice(value, options)) return "练习设置无效";
    if (const char *error = validateLibraryPractice(id, options)) return error;
    return songLibrary.setPractice(id, options).error;
}

bool parseFollowControls(const cJSON *mapping, const cJSON *pedal, MidiHands &hands, uint8_t &restartPedal) {
    using namespace pianoglint;
    if (mapping) {
        if (!cJSON_IsArray(mapping) || size(mapping) != 2) return false;
        const auto *left = cJSON_GetArrayItem(mapping, 0), *right = cJSON_GetArrayItem(mapping, 1);
        if (!integer(left, 0, MidiHands::channelBase + 15) || !integer(right, 0, MidiHands::channelBase + 15))
            return false;
        hands = {uint8_t(number(left)), uint8_t(number(right))};
        if (!hands.valid()) return false;
    }
    if (pedal) {
        if (!integer(pedal, 0, 67) || !validPracticePedal(number(pedal))) return false;
        restartPedal = uint8_t(number(pedal));
    }
    return true;
}

bool parseLibraryPreset(const cJSON *value, PracticePreset &preset) {
    using namespace pianoglint;
    const auto *rhythm = get(value, "rhythm");
    const auto *backing = get(value, "backing");
    const auto *preview = get(value, "preview_next");
    const auto *metronome = get(value, "metronome");
    const auto *countIn = get(value, "count_in");
    const auto *track = get(value, "track");
    const auto *channel = get(value, "channel");
    const auto *hands = get(value, "hands");
    const auto *pedal = get(value, "restart_pedal");
    if (size(value) != 9 + (track != nullptr) + (channel != nullptr) + (hands != nullptr) + (pedal != nullptr) ||
        !parseLibraryPractice(value, preset.playback) || !cJSON_IsBool(rhythm) || !cJSON_IsBool(backing) ||
        !cJSON_IsBool(preview) || !cJSON_IsBool(metronome) || !integer(countIn, 0, unsigned(CountIn::EveryLoop)) ||
        (track && (channel || !integer(track, 0, smfMaxTracks - 1))) ||
        (channel && (!integer(channel, 0, 15) || number(channel) == 9)) ||
        !parseFollowControls(hands, pedal, preset.hands, preset.restartPedal)) return false;
    preset.rhythm = cJSON_IsTrue(rhythm);
    preset.backing = cJSON_IsTrue(backing);
    preset.previewNext = cJSON_IsTrue(preview);
    preset.metronome = cJSON_IsTrue(metronome);
    preset.countIn = CountIn(int(number(countIn)));
    if (track) preset.part.track = number(track);
    if (channel) preset.part.channel = number(channel);
    return !preset.backing || preset.part.selected();
}

const char *webLibraryPresets(uint32_t id, const cJSON *body, cJSON *out) {
    using namespace pianoglint;
    const int fields = size(body);
    if (fields != 1) {
        if (isPlaying()) return "请先停止练琴或播放";
        const auto *remove = cJSON_GetStringValue(get(body, "remove"));
        if (fields == 2 && remove) {
            if (const auto result = songLibrary.deletePracticePreset(id, remove); result.error) return result.error;
        } else {
            const auto *name = cJSON_GetStringValue(get(body, "name"));
            const auto *replace = get(body, "replace");
            const size_t length = name ? strnlen(name, PracticePreset::maxNameBytes + 1) : 0;
            PracticePreset preset;
            if (fields != 4 || !length || length > PracticePreset::maxNameBytes || !cJSON_IsBool(replace) ||
                !parseLibraryPreset(get(body, "settings"), preset)) return "练习预设无效";
            if (const char *error = validateLibraryPractice(id, preset.playback)) return error;
            memcpy(preset.name, name, length);
            if (const auto result = songLibrary.savePracticePreset(id, preset, cJSON_IsTrue(replace)); result.error)
                return result.error;
        }
    }

    PracticePresets presets;
    if (const auto result = songLibrary.listPracticePresets(id, presets); result.error) return result.error;
    auto *list = cJSON_AddArrayToObject(out, "presets");
    if (!list) return "练习预设内存不足";
    for (size_t i = 0; i < presets.count; ++i) {
        const auto &preset = presets.entries[i];
        auto item = own(cJSON_CreateObject());
        auto *settings = item && cJSON_AddStringToObject(item.get(), "name", preset.name)
            ? cJSON_AddObjectToObject(item.get(), "settings") : nullptr;
        if (!settings ||
            !cJSON_AddNumberToObject(settings, "speed_percent", preset.playback.speedPercent) ||
            !cJSON_AddNumberToObject(settings, "start_ms", preset.playback.startMs) ||
            !cJSON_AddNumberToObject(settings, "end_ms", preset.playback.endMs) ||
            !cJSON_AddBoolToObject(settings, "loop", preset.playback.loop) ||
            !cJSON_AddBoolToObject(settings, "rhythm", preset.rhythm) ||
            !cJSON_AddBoolToObject(settings, "backing", preset.backing) ||
            !cJSON_AddBoolToObject(settings, "preview_next", preset.previewNext) ||
            !cJSON_AddBoolToObject(settings, "metronome", preset.metronome) ||
            !cJSON_AddNumberToObject(settings, "count_in", unsigned(preset.countIn)) ||
            (preset.part.track >= 0 && !cJSON_AddNumberToObject(settings, "track", preset.part.track)) ||
            (preset.part.channel >= 0 && !cJSON_AddNumberToObject(settings, "channel", preset.part.channel)) ||
            !addFollowControls(settings, preset.hands, preset.restartPedal) ||
            !append(list, std::move(item))) return "练习预设内存不足";
    }
    return nullptr;
}

const char *webLibrary(const char *path, const cJSON *body, cJSON *out) {
    const auto fields = cJSON_GetArraySize(body);
    if (strcmp(path, "/api/library/list") == 0) {
        if (fields) return "请求参数无效";
        const size_t freeBytes = songLibrary.freeBytes();
        auto *items = cJSON_AddArrayToObject(out, "items");
        if (!items || !cJSON_AddNumberToObject(out, "free_bytes", freeBytes)) return "曲库内存不足";
        return songLibrary.list([](void *context, const MidiEntry &entry) {
            auto *item = cJSON_CreateObject();
            if (!item) return false;
            char id[12];
            snprintf(id, sizeof(id), "%lu", (unsigned long)entry.id);
            if (!pianoglint::append(static_cast<cJSON *>(context), pianoglint::own(item)) ||
                !cJSON_AddStringToObject(item, "id", id) || !cJSON_AddStringToObject(item, "name", entry.name) ||
                !cJSON_AddNumberToObject(item, "size", entry.bytes) ||
                !cJSON_AddBoolToObject(item, "recording", entry.recording)) return false;
            if (entry.practice == PlaybackOptions{}) return true;
            auto *practice = cJSON_AddObjectToObject(item, "practice");
            return practice && cJSON_AddNumberToObject(practice, "speed_percent", entry.practice.speedPercent) &&
                   cJSON_AddBoolToObject(practice, "loop", entry.practice.loop) &&
                   cJSON_AddNumberToObject(practice, "start_ms", entry.practice.startMs) &&
                   cJSON_AddNumberToObject(practice, "end_ms", entry.practice.endMs);
        }, items).error;
    }
    if (strcmp(path, "/api/library/review") == 0) {
        const auto *value = cJSON_GetObjectItemCaseSensitive(body, "review_id");
        const double number = cJSON_GetNumberValue(value);
        if (fields != 1 || !cJSON_IsNumber(value) || !(number >= 1 && number <= UINT32_MAX) ||
            number != uint32_t(number)) return "练习记录无效";
        std::unique_ptr<RhythmReview> review(new (std::nothrow) RhythmReview);
        if (!review) return "练习记录内存不足";
        portENTER_CRITICAL(&rhythmReviewLock);
        if (latestReview.id == number && playbackReviewId == number) *review = latestReview;
        portEXIT_CRITICAL(&rhythmReviewLock);
        if (!review->id) return "此练习记录已更新";
        auto *issues = cJSON_AddArrayToObject(out, "issues");
        auto *timing = cJSON_AddArrayToObject(out, "timing");
        if (!issues || !timing || !cJSON_AddNumberToObject(out, "start_ms", review->start) ||
            !cJSON_AddNumberToObject(out, "end_ms", review->end) ||
            !cJSON_AddBoolToObject(out, "truncated", review->issues.overflowed()) ||
            !cJSON_AddBoolToObject(out, "timing_truncated", review->timing.overflowed())) return "练习记录内存不足";
        for (size_t i = 0; i < review->issues.size(); ++i) {
            const auto &issue = review->issues.at(i);
            auto row = pianoglint::own(cJSON_CreateArray());
            if (!row || !cJSON_AddItemToArray(row.get(), cJSON_CreateNumber(issue.position)) ||
                !cJSON_AddItemToArray(row.get(), cJSON_CreateNumber(issue.pitch)) ||
                !cJSON_AddItemToArray(row.get(), cJSON_CreateString(issue.kind == RhythmIssueKind::Missed ? "missed" : "wrong")) ||
                !pianoglint::append(issues, std::move(row))) return "练习记录内存不足";
        }
        for (size_t i = 0; i < review->timing.size(); ++i) {
            const auto &note = review->timing.at(i);
            auto row = pianoglint::own(cJSON_CreateArray());
            if (!row || !cJSON_AddItemToArray(row.get(), cJSON_CreateNumber(note.position)) ||
                !cJSON_AddItemToArray(row.get(), cJSON_CreateNumber(note.pitch)) ||
                !cJSON_AddItemToArray(row.get(), cJSON_CreateNumber(note.offsetMs)) ||
                !pianoglint::append(timing, std::move(row))) return "练习记录内存不足";
        }
        return nullptr;
    }
    if (strcmp(path, "/api/library/stop") == 0) {
        if (fields) return "请求参数无效";
        const char *error = requestControl({WebCommandKind::StopPlayback});
        if (!error) playbackStatus(out);
        return error;
    }
    uint32_t id = 0;
    if (!parseSongId(body, id)) return "请选择有效的 MIDI 曲目";
    if (strcmp(path, "/api/library/restart") == 0) {
        if (fields != 1) return "请求参数无效";
        WebCommand command{WebCommandKind::RestartPractice};
        command.songId = id;
        const char *error = requestControl(command);
        if (!error) playbackStatus(out);
        return error;
    }
    if (strcmp(path, "/api/library/presets") == 0) return webLibraryPresets(id, body, out);
    if (isPlaying()) return "请先停止练琴或播放";
    if (strcmp(path, "/api/library/rename") == 0) {
        const auto *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(body, "name"));
        return fields == 2 && name ? songLibrary.rename(id, name).error : "曲名无效";
    }
    if (strcmp(path, "/api/library/delete") == 0) return fields == 1 ? songLibrary.remove(id).error : "请求参数无效";
    if (strcmp(path, "/api/library/practice") == 0)
        return fields == 2 ? saveLibraryPractice(id, pianoglint::get(body, "practice")) : "请求参数无效";
    const bool follow = strcmp(path, "/api/library/follow") == 0;
    if (!follow && strcmp(path, "/api/library/play") != 0) return "无法识别曲库操作";
    using pianoglint::get;
    const auto *rhythm = follow ? get(body, "rhythm") : nullptr;
    const bool timed = cJSON_IsTrue(rhythm);
    const auto *backing = follow ? get(body, "backing") : nullptr;
    const auto *speed = !follow || timed || cJSON_IsTrue(backing) ? get(body, "speed_percent") : nullptr;
    const auto *previewNext = follow ? get(body, "preview_next") : nullptr;
    const auto *previewBrightness = follow ? get(body, "preview_brightness_percent") : nullptr;
    const auto *track = follow ? get(body, "track") : nullptr;
    const auto *channel = follow ? get(body, "channel") : nullptr;
    const auto *hands = follow ? get(body, "hands") : nullptr;
    const auto *pedal = follow ? get(body, "restart_pedal") : nullptr;
    const auto *metronome = timed ? get(body, "metronome") : nullptr;
    const auto *countIn = timed ? get(body, "count_in") : nullptr;
    const auto *beatVisual = timed ? get(body, "beat_visual") : nullptr;
    const auto *loop = get(body, "loop");
    if (fields != 1 + (speed != nullptr) + (loop != nullptr) + (previewNext != nullptr) + (rhythm != nullptr) +
                  (track != nullptr) + (channel != nullptr) + (backing != nullptr) +
                  (metronome != nullptr) + (countIn != nullptr) + (beatVisual != nullptr) +
                  (hands != nullptr) + (pedal != nullptr) + (previewBrightness != nullptr) ||
        (metronome && !cJSON_IsBool(metronome)) ||
        (beatVisual && !cJSON_IsBool(beatVisual)) ||
        (countIn && !pianoglint::integer(countIn, 0, unsigned(CountIn::EveryLoop))) ||
        (previewNext && !cJSON_IsBool(previewNext)) || (rhythm && !cJSON_IsBool(rhythm)) ||
        (backing && (!cJSON_IsBool(backing) || (!track && !channel))) ||
        (track && (channel || !pianoglint::integer(track, 0, smfMaxTracks - 1))) ||
        (channel && (!pianoglint::integer(channel, 0, 15) || pianoglint::number(channel) == 9)))
        return "请求参数无效";
    PlaybackOptions options;
    if (speed) {
        if (!pianoglint::integer(speed, PlaybackOptions::minSpeed, PlaybackOptions::maxSpeed)) return "播放速度应为 25%–200%";
        options.speedPercent = pianoglint::number(speed);
    }
    if (loop) {
        const auto *start = pianoglint::get(loop, "start_ms");
        const auto *end = pianoglint::get(loop, "end_ms");
        if (!cJSON_IsObject(loop) || pianoglint::size(loop) != 1 + (end != nullptr) ||
            !pianoglint::integer(start, 0, smfMaxDurationMs) ||
            (end && !pianoglint::integer(end, 1, smfMaxDurationMs))) return "循环片段的起止时间无效";
        options.loop = true;
        options.startMs = pianoglint::number(start);
        if (end) options.endMs = pianoglint::number(end);
    }
    if (!usbEndpointReady || usbRouting != UsbRouting::Enabled) return "钢琴 USB MIDI 尚未就绪";
    if (strcmp(recorder.status(millis()).state, "idle") != 0) return "请先完成当前录音";

    WebCommand command{WebCommandKind::StartPlayback};
    if (previewBrightness) {
        if (!cJSON_IsTrue(previewNext) || !pianoglint::integer(previewBrightness, 5, 50))
            return "预亮相对亮度应为 5%–50%";
        command.previewBrightness = uint8_t(pianoglint::number(previewBrightness));
    }
    if (!parseFollowControls(hands, pedal, command.hands, command.restartPedal))
        return "请选择两个不同的音轨或两个不同的 MIDI 通道，并检查重练踏板";
    command.countIn = countIn ? CountIn(int(pianoglint::number(countIn))) : CountIn::Legacy;
    command.metronome = cJSON_IsTrue(metronome);
    command.beatVisual = !beatVisual || cJSON_IsTrue(beatVisual);
    const bool needsTiming = command.metronome || command.beatVisual || command.countIn == CountIn::Once ||
        command.countIn == CountIn::EveryLoop;
    const char *error = nullptr;
    auto song = loadLibrarySong(id, error, needsTiming);
    if (!song) return error;
    if (!selectPlaybackWindow(*song, options, command.playbackWindow)) return "循环片段超出曲目范围，或片段内没有 MIDI 事件";
    if (needsTiming && !song->timingAvailable) return "内存不足，无法读取节拍。可关闭节拍器和预备拍后练习";
    command.song = song.release();
    command.songId = id;
    command.follow = follow;
    command.previewNext = cJSON_IsTrue(previewNext);
    command.rhythm = timed;
    command.backing = cJSON_IsTrue(backing);
    if (track) command.part.track = pianoglint::number(track);
    if (channel) command.part.channel = pianoglint::number(channel);
    const char *startError = requestControl(command);
    if (startError) ReleaseSong{}(command.song);
    else playbackStatus(out);
    return startError;
}

const char *webOpenRecording(fs::File &file) {
    return recorder.openDownload(file).error;
}

MidiResult webExportLibrary(WebWrite write, void *context) {
    return songLibrary.exportBackup(write, context);
}

MidiResult webRestoreLibrary(size_t size, MidiRead read, void *context) {
    return songLibrary.importBackup(size, read, context, [](fs::File &file) {
        return validateSmf(songReader(file)) == SmfError::None;
    });
}
