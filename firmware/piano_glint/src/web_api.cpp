#include "web_api.h"

#include <esp_ota_ops.h>

#include "device_actions.h"
#include "library_commands.h"
#include "onboard_led.h"
#include "device_state.h"
#include "firmware_version.h"
#include "piano_roll.h"
#include "web_server.h"

// --- Web commands and status ---
void applyWebCommands(uint32_t now) {
    WebCommand command{};
    if (xQueueReceive(incomingControls, &command, 0) != pdTRUE) return;

    const char *error = nullptr;
    switch (command.kind) {
    case WebCommandKind::FirmwareIndicator:
        firmwareUpdating = command.firmwareProgress.stage != FirmwareUpdateStage::Idle;
        ledStrip.setFirmwareUpdateIndicator(pianoLights, command.firmwareProgress);
        break;
    case WebCommandKind::Configure:
        if (command.structural && isPlaying()) error = "请先停止练琴，再调整灯珠或键位";
        else {
            configuredAppearance = command.settings;
            pianoLights.configure(command.settings, now);
            if (command.replaceSceneBank) {
                scenes = command.sceneBank;
                sceneTrigger.configure(scenes.pedal, scenes.edge);
            }
            activeScene = -1;
        }
        break;
    case WebCommandKind::TestNote:
        if (command.lightTest != LightTest::Keyboard && isPlaying()) error = "请先停止练琴，再测试灯位";
        else if (!ledReady) error = "灯带驱动未就绪";
        else if (!pianoLights.testNote(command.note, now, command.lightTest)) error = "测试琴键无有效灯位";
        break;
    case WebCommandKind::LayoutPreview:
        if (command.previewEnabled && !ledReady) error = "灯带驱动未就绪";
        else if (!pianoLights.setLayoutPreview(command.previewEnabled, now)) error = "当前音域没有可试亮的灯位";
        else layoutPreviewActive = command.previewEnabled;
        break;
    case WebCommandKind::PalettePreview:
        if (command.previewEnabled && layoutPreviewActive) error = "请先关闭全键灯位预览";
        else if (command.previewEnabled && isPlaying()) error = "请先停止练琴，再试亮配色";
        else if (command.previewEnabled && !ledReady) error = "灯带驱动未就绪";
        else if (command.previewEnabled && !pianoLights.settings().brightness) error = "请先提高总亮度";
        else if (!pianoLights.setPalettePreview(command.previewEnabled, now)) error = "当前音域没有可试亮的灯位";
        break;
    case WebCommandKind::PreviewStandby:
        if (!ledReady) error = "灯带驱动未就绪";
        else if (!pianoLights.previewStandby(now)) error = "请先设置可见的灯光颜色和亮度";
        break;
    case WebCommandKind::Blackout:
        if (localSong && playbackFollow) endLocalSong = true;
        pianoLights.blackout();
        layoutPreviewActive = false;
        break;
    case WebCommandKind::StopSound:
        if (!usbEndpointReady) error = "USB MIDI 尚未就绪";
        else stopSoundRequested = true;
        break;
    case WebCommandKind::ConfigureScenes:
        if (activeScene >= 0) {
            LightSettings base = pianoLights.settings();
            static_cast<LightAppearance &>(base) = configuredAppearance;
            pianoLights.configure(base, now);
        }
        scenes = command.sceneBank;
        sceneTrigger.configure(scenes.pedal, scenes.edge);
        activeScene = -1;
        break;
    case WebCommandKind::NextScene:
        if (!applyNextScene(now)) error = "请先选择要切换的灯光预设";
        break;
    case WebCommandKind::StartPlayback:
        if (isPlaying()) {
            error = "请先停止当前播放或演奏";
        } else if (!usbEndpointReady || usbRouting != UsbRouting::Enabled) {
            error = "USB MIDI 尚未就绪";
        } else {
            if (command.follow) {
                error = prepareFollow(*command.song, command.playbackWindow, command.part, command.hands, now);
                if (error) break;
            }
            localSong.reset(command.song);
            playbackId = command.songId;
            playbackDuration = localSong->durationMs;
            playbackSpeed = command.playbackWindow.options.speedPercent;
            playbackRepeats = command.playbackWindow.options.loop;
            playbackFollow = command.follow;
            playbackPreviewNext = command.previewNext;
            playbackPreviewBrightness = command.previewBrightness;
            playbackRhythm = command.rhythm;
            playbackBeatVisual = command.beatVisual;
            playbackReviewId = 0;
            playbackBacking = command.backing;
            playbackHands = command.hands;
            playbackRestartPedal = command.restartPedal;
            restartTrigger.configure(command.restartPedal, PedalEdge::Press,
                command.restartPedal ? snapshotPianoKeys().heldPedal(command.restartPedal) : 0);
            localPart = command.part;
            playbackTrack = localPart.track;
            playbackChannel = localPart.channel;
            if (command.backing) backingPedal.configure(*localSong, command.playbackWindow, localPart);
            playbackStart = command.playbackWindow.options.startMs;
            playbackEnd = command.playbackWindow.endMs;
            if (command.rhythm) {
                practiceMetronome.configure(*localSong, command.playbackWindow, command.countIn, command.metronome);
                playbackCountdown = practiceMetronome.restart(now, true);
                publishPracticeClicks(now, practiceMetronome.audible(now));
            } else {
                playbackCountdown = 0;
                publishPracticeClicks(now, false);
            }
            rhythmRoundEnded = false;
            playbackError = "";
            appTookOver = false;
            endLocalSong = repeatAfterSilence = restartLocalSong = false;
            pianoLights.clear();
            playbackTimeline.begin(command.playbackWindow, now, playbackCountdown.load());
            playbackPosition = playbackTimeline.position(now);
            if (command.follow) {
                pianoLights.setLayoutPreview(false, now);
                pianoLights.setPalettePreview(false, now);
                layoutPreviewActive = false;
                if (command.rhythm) {
                    rhythmPractice.begin(followTimeline, command.playbackWindow.options.speedPercent);
                    rhythmEarly = rhythmOnTime = rhythmLate = rhythmMissed = 0;
                }
                prepareFollowCues(now);
            }
            playbackState = PlaybackState::Playing;
        }
        break;
    case WebCommandKind::StopPlayback:
        if (localSong) endLocalSong = true;
        break;
    case WebCommandKind::RestartPractice:
        if (!localSong || !playbackFollow || playbackId != command.songId || endLocalSong) {
            error = "当前跟弹已结束或已切换";
        } else requestPracticeRestart(now);
        break;
    case WebCommandKind::Pause:
    case WebCommandKind::Resume:
    case WebCommandKind::Disable:
        if (isPlaying()) {
            error = "请先停止练琴，再调整 USB 钢琴连接";
        } else if (command.kind == WebCommandKind::Pause) {
            if (usbRouting != UsbRouting::Disabled) usbRouting = UsbRouting::Paused;
        } else {
            if (command.kind == WebCommandKind::Resume && !usbHostStarted) {
                usbHostStarted = usb.begin();
                if (!usbHostStarted) {
                    error = "USB 主机尚未启动，请检查电源后重试";
                    break;
                }
                lastError = "";
            }
            usbRouting = command.kind == WebCommandKind::Resume ? UsbRouting::Enabled : UsbRouting::Disabled;
        }
        break;
    }
    palettePreviewActive = pianoLights.palettePreviewActive();
    xQueueSend(controlResults, &error, 0);
}

void recordingStatus(cJSON *out, const RecordingStatus &status) {
    cJSON_AddStringToObject(out, "state", status.state);
    cJSON_AddBoolToObject(out, "available", status.available);
    cJSON_AddNumberToObject(out, "events", status.events);
    cJSON_AddNumberToObject(out, "seconds", status.seconds);
    cJSON_AddStringToObject(out, "reason", status.reason ? status.reason : "");
    cJSON_AddNumberToObject(out, "take", status.take);
}



// USB descriptor strings belong to the host task. Copy the active MIDI
// device's name there before making it available to the web task.
void updateUsbPianoName() {
    char name[sizeof(usbPianoName)]{};
    EspUsbHostMidiPortInfo port;
    EspUsbHostDeviceInfo device;
    if (usb.getMidiPortInfo(port) && usb.getDevice(port.address, device) && device.product) {
        String product(device.product);
        product.trim();
        const size_t length = product.length();
        if (length < sizeof(name) && pianoglint::utf8Length(product.c_str(), length) > 0) {
            memcpy(name, product.c_str(), length);
        }
    }
    portENTER_CRITICAL(&usbPianoNameLock);
    memcpy(usbPianoName, name, sizeof(name));
    portEXIT_CRITICAL(&usbPianoNameLock);
}

void addUsbPianoName(cJSON *out, const char *key) {
    char name[sizeof(usbPianoName)];
    portENTER_CRITICAL(&usbPianoNameLock);
    memcpy(name, usbPianoName, sizeof(name));
    portEXIT_CRITICAL(&usbPianoNameLock);
    cJSON_AddStringToObject(out, key, name[0] ? name : "钢琴");
}

void webDeviceStatus(cJSON *out) {
    constexpr uint32_t internalRam = MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL;
    const unsigned memory = heap_caps_get_free_size(internalRam);
    cJSON_AddStringToObject(out, "firmware", pianoGlintVersion);
    if (const auto *running = esp_ota_get_running_partition()) cJSON_AddStringToObject(out, "slot", running->label);
    cJSON_AddBoolToObject(out, "piano", attachedUsb.load() || usbEndpointReady.load());
    cJSON_AddBoolToObject(out, "piano_endpoint_ready", usbEndpointReady.load());
    const bool pianoReady = usbEndpointReady.load() && usbRouting == UsbRouting::Enabled;
    cJSON_AddBoolToObject(out, "piano_ready", pianoReady);
    if (pianoReady) addUsbPianoName(out, "piano_name");
    cJSON_AddBoolToObject(out, "app", appConnected.load());
    cJSON_AddBoolToObject(out, "app_ready", subscriber != BLE_HS_CONN_HANDLE_NONE);
    cJSON_AddBoolToObject(out, "synthesia", synthesiaSession.load());
    cJSON_AddBoolToObject(out, "led_ready", ledReady.load());
    cJSON_AddBoolToObject(out, "layout_preview", layoutPreviewActive.load());
    cJSON_AddBoolToObject(out, "palette_preview", palettePreviewActive.load());
    cJSON_AddBoolToObject(out, "busy", isPlaying());
    cJSON_AddNumberToObject(out, "memory", memory);
    cJSON_AddNumberToObject(out, "native_memory", memory);
    cJSON_AddNumberToObject(out, "native_largest", heap_caps_get_largest_free_block(internalRam));
    cJSON_AddNumberToObject(out, "psram_free", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    cJSON_AddNumberToObject(out, "queue", uxQueueMessagesWaiting(toPiano));
    cJSON_AddNumberToObject(out, "dropped", usbQueueStats.drops.load() + bleQueueStats.drops.load() + lightDrops.load());
    cJSON_AddNumberToObject(out, "errors", usbFailures.load() + bleFailures.load() + ledFailures.load());
    cJSON_AddNumberToObject(out, "mtu_app", appMtu.load());
    cJSON_AddNumberToObject(out, "mtu_piano", 64);
    cJSON_AddNumberToObject(out, "app_sent", usbSent.load());
    cJSON_AddNumberToObject(out, "piano_notifies", pianoEvents.load());
    cJSON_AddNumberToObject(out, "lamp_frames", cueEvents.load());
    cJSON_AddNumberToObject(out, "led_pin", onboardLedPin());
    cJSON_AddNumberToObject(out, "led_level", onboardLedLevel());
    const int ledState = onboardLedActiveState();
    const int ledTop = onboardLedTopState();
    cJSON_AddStringToObject(out, "led_state", ledState >= 0 ? onboardLedStateId(static_cast<size_t>(ledState)) : "");
    cJSON_AddStringToObject(out, "led_top", ledTop >= 0 ? onboardLedStateId(static_cast<size_t>(ledTop)) : "");
    cJSON_AddNumberToObject(out, "led_frames", ledStrip.frames);
    cJSON_AddNumberToObject(out, "led_errors", ledStrip.errors);
    cJSON_AddNumberToObject(out, "wrong_notes", wrongNotes.load());
    cJSON_AddNumberToObject(out, "usb_queue_peak", usbQueueStats.peak.load());
    cJSON_AddNumberToObject(out, "ble_queue_peak", bleQueueStats.peak.load());
    cJSON_AddNumberToObject(out, "usb_wait_max_ms", usbQueueStats.waitMax.load());
    cJSON_AddNumberToObject(out, "ble_wait_max_ms", bleQueueStats.waitMax.load());
    cJSON_AddNumberToObject(out, "usb_queue_drop", usbQueueStats.drops.load());
    cJSON_AddNumberToObject(out, "ble_queue_drop", bleQueueStats.drops.load());
    cJSON_AddNumberToObject(out, "led_queue_drop", lightDrops.load());
    cJSON_AddNumberToObject(out, "usb_release_drop", usbQueueStats.releaseDrops.load());
    cJSON_AddNumberToObject(out, "ble_release_drop", bleQueueStats.releaseDrops.load());
    cJSON_AddNumberToObject(out, "usb_send_fail", usbFailures.load());
    cJSON_AddNumberToObject(out, "ble_send_fail", bleFailures.load());
    cJSON_AddNumberToObject(out, "led_send_fail", ledFailures.load());
    cJSON_AddNumberToObject(out, "usb_recoveries", usbRecoveryCount.load());
    cJSON_AddNumberToObject(out, "stop_requests", stopCount.load());
    cJSON_AddNumberToObject(out, "silence_groups", silenceCount.load());
    cJSON_AddStringToObject(out, "last_error", lastError.load());
    if (auto *recording = cJSON_AddObjectToObject(out, "recording"))
        recordingStatus(recording, recorder.status(millis()));
    if (auto *playback = cJSON_AddObjectToObject(out, "playback")) playbackStatus(playback);
}

void webPianoStatus(cJSON *out) {
    const UsbRouting route = usbRouting;
    const bool ready = usbEndpointReady;
    const char *phase = route == UsbRouting::Disabled ? "disabled" : route == UsbRouting::Paused ? "paused" :
        ready ? "ready" : attachedUsb ? "initializing" : "idle";
    cJSON_AddStringToObject(out, "phase", phase);
    cJSON_AddBoolToObject(out, "enabled", route != UsbRouting::Disabled);
    cJSON_AddBoolToObject(out, "pending", false);
    cJSON_AddBoolToObject(out, "scanning", false);
    cJSON_AddStringToObject(out, "error", "");
    cJSON_AddArrayToObject(out, "devices");
    if (ready) {
        if (auto *target = cJSON_AddObjectToObject(out, "target")) {
            addUsbPianoName(target, "name");
            cJSON_AddStringToObject(target, "address", "USB");
        }
    } else {
        cJSON_AddNullToObject(out, "target");
    }
}

const char *webApplyConfig(const cJSON *config, bool structural, const SceneBank *bank) {
    static bool loaded = false;
    LightSettings settings;
    parseLightSettings(config, settings);
    WebCommand command{WebCommandKind::Configure, settings, 0, loaded && structural};
    if (bank) {
        command.sceneBank = *bank;
        command.replaceSceneBank = true;
    }
    const char *error = requestControl(command);
    loaded = true;
    return error;
}

const char *webApplyScenes(const SceneBank &bank) {
    WebCommand command{WebCommandKind::ConfigureScenes};
    command.sceneBank = bank;
    return requestControl(command);
}














static bool onboardLedJson(cJSON *out) {
    cJSON_AddNumberToObject(out, "pin", onboardLedPin());
    cJSON_AddNumberToObject(out, "level", onboardLedLevel());
    auto *rows = cJSON_AddArrayToObject(out, "states");
    if (!rows) return false;
    for (size_t i = 0; i < onboardLedStateCount(); ++i) {
        const auto &state = onboardLedState(i);
        auto *row = cJSON_CreateObject();
        auto *color = cJSON_CreateArray();
        if (!row || !color) {
            cJSON_Delete(row);
            cJSON_Delete(color);
            return false;
        }
        cJSON_AddItemToObject(row, "id", cJSON_CreateString(onboardLedStateId(i)));
        cJSON_AddItemToArray(color, cJSON_CreateNumber(state.color.r));
        cJSON_AddItemToArray(color, cJSON_CreateNumber(state.color.g));
        cJSON_AddItemToArray(color, cJSON_CreateNumber(state.color.b));
        cJSON_AddItemToObject(row, "color", color);
        cJSON_AddItemToObject(row, "mode", cJSON_CreateString(onboardLedModeName(state.mode)));
        cJSON_AddItemToArray(rows, row);
    }
    return true;
}

static const char *applyOnboardLed(const cJSON *body, cJSON *out) {
    if (const auto *test = pianoglint::get(body, "test")) {
        if (!cJSON_IsTrue(test) || pianoglint::size(body) != 1) return "请求参数无效";
        onboardLedTest(millis());
        cJSON_AddBoolToObject(out, "test", true);
        return nullptr;
    }
    const auto *pinValue = pianoglint::get(body, "pin");
    const auto *levelValue = pianoglint::get(body, "level");
    const auto *rows = pianoglint::get(body, "states");
    if (pianoglint::size(body) != 3 || !pianoglint::integer(pinValue, 0, 48) || !pianoglint::integer(levelValue, 5, 100))
        return "板载指示灯参数无效";
    if (!onboardLedPinAllowed(pinValue->valueint)) return "板载指示灯引脚无效";
    if (!cJSON_IsArray(rows) || pianoglint::size(rows) != static_cast<int>(onboardLedStateCount()))
        return "板载指示灯状态无效";
    OnboardStateConfig next[LedStateCount]{};
    bool seen[LedStateCount]{};
    const cJSON *row;
    cJSON_ArrayForEach(row, rows) {
        const char *id = pianoglint::string(pianoglint::get(row, "id"));
        int index = -1;
        for (size_t i = 0; i < onboardLedStateCount(); ++i) {
            if (id && std::strcmp(id, onboardLedStateId(i)) == 0) {
                index = static_cast<int>(i);
                break;
            }
        }
        const auto *color = pianoglint::get(row, "color");
        OnboardMode mode;
        if (index < 0 || seen[index] || !pianoglint::rgb(color) ||
            !onboardLedModeFromName(pianoglint::string(pianoglint::get(row, "mode")), mode))
            return "板载指示灯状态无效";
        next[index] = {{static_cast<uint8_t>(pianoglint::number(pianoglint::at(color, 0))), static_cast<uint8_t>(pianoglint::number(pianoglint::at(color, 1))),
                        static_cast<uint8_t>(pianoglint::number(pianoglint::at(color, 2)))},
                       mode};
        seen[index] = true;
    }
    if (!onboardLedConfigure(pinValue->valueint, levelValue->valueint, next, LedStateCount))
        return "板载指示灯无法启动";
    if (!onboardLedJson(out)) return pianoglint::memoryError;
    return nullptr;
}

const char *webControl(const char *path, const cJSON *body, cJSON *out) {
    if (strncmp(path, "/api/library/", 13) == 0) return webLibrary(path, body, out);
    if (strcmp(path, "/api/scenes/next") == 0) return requestControl({WebCommandKind::NextScene});
    if (strcmp(path, "/api/midi-monitor") == 0) return monitor.snapshot(out, millis());
    if (strcmp(path, "/api/piano/key") == 0) {
        if (!usbEndpointReady || usbRouting != UsbRouting::Enabled) return "钢琴 USB MIDI 尚未就绪";
        const auto keys = snapshotPianoKeys();
        auto *held = cJSON_AddArrayToObject(out, "held");
        if (!held || !cJSON_AddNumberToObject(out, "sequence", keys.sequence) ||
            !cJSON_AddNumberToObject(out, "note", keys.latest)) return "可用内存不足，请重试";
        for (size_t i = 0; i < LightSettings::noteCount; ++i) {
            if (!keys.held[i]) continue;
            auto *note = cJSON_CreateNumber(LightSettings::firstNote + i);
            if (!note || !cJSON_AddItemToArray(held, note)) {
                cJSON_Delete(note);
                return "可用内存不足，请重试";
            }
        }
        return nullptr;
    }
    if (strcmp(path, "/api/test") == 0) {
        if (const auto layout = cJSON_GetObjectItemCaseSensitive(body, "layout")) {
            WebCommand command{WebCommandKind::LayoutPreview};
            command.previewEnabled = cJSON_IsTrue(layout);
            const char *error = requestControl(command);
            if (!error) cJSON_AddBoolToObject(out, "layout_preview", layoutPreviewActive.load());
            return error;
        }
        if (const auto standby = cJSON_GetObjectItemCaseSensitive(body, "standby")) {
            if (!cJSON_IsTrue(standby) || cJSON_GetArraySize(body) != 1) return "待机预览参数无效";
            const char *error = requestControl({WebCommandKind::PreviewStandby});
            if (!error) cJSON_AddBoolToObject(out, "standby_preview", true);
            return error;
        }
        const cJSON *note = cJSON_GetObjectItemCaseSensitive(body, "note");
        const cJSON *palette = cJSON_GetObjectItemCaseSensitive(body, "palette");
        if (palette && (!note || cJSON_IsTrue(palette))) {
            WebCommand command{WebCommandKind::PalettePreview};
            command.previewEnabled = cJSON_IsTrue(palette);
            const char *error = requestControl(command);
            if (!error) cJSON_AddBoolToObject(out, "palette_preview", palettePreviewActive.load());
            return error;
        }
        if (!cJSON_IsNumber(note) || note->valueint != note->valuedouble ||
            note->valueint < 21 || note->valueint > 108) return "琴键必须是 MIDI 21–108";
        WebCommand command{WebCommandKind::TestNote, {}, static_cast<uint8_t>(note->valueint)};
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(body, "channels"))) command.lightTest = LightTest::Channels;
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(body, "keyboard"))) command.lightTest = LightTest::Keyboard;
        return requestControl(command);
    }
    if (strcmp(path, "/api/device/led") == 0) {
        if (!body) return onboardLedJson(out) ? nullptr : pianoglint::memoryError;
        return applyOnboardLed(body, out);
    }
    if (strcmp(path, "/api/control/clear") == 0) {
        const char *error = requestControl({WebCommandKind::Blackout});
        if (!error) cJSON_AddBoolToObject(out, "cleared", true);
        return error;
    }
    if (strcmp(path, "/api/control/stop-sound") == 0) {
        const char *error = requestControl({WebCommandKind::StopSound});
        if (!error) cJSON_AddBoolToObject(out, "requested", true);
        return error;
    }
    const bool startRecording = strcmp(path, "/api/record/start") == 0;
    const bool discardRecording = strcmp(path, "/api/record/discard") == 0;
    if (startRecording || discardRecording || strcmp(path, "/api/record/stop") == 0) {
        const uint32_t now = millis();
        if (!discardRecording && playbackState == PlaybackState::Playing) return "请先停止曲库播放或跟弹";
        RecordingResult result;
        if (discardRecording) result = recorder.discard(now, pianoglint::number(body, "take"));
        else if (startRecording)
            result = recorder.start(now, (usbEndpointReady.load() && usbRouting == UsbRouting::Enabled) ||
                                             appConnected.load());
        else result = recorder.stop(now);
        if (!result.error) recordingStatus(out, result.status);
        return result.error;
    }
    WebCommandKind command;
    if (strcmp(path, "/api/piano/retry") == 0) command = WebCommandKind::Resume;
    else if (strcmp(path, "/api/piano/pause") == 0) command = WebCommandKind::Pause;
    else if (strcmp(path, "/api/piano/forget") == 0) command = WebCommandKind::Disable;
    else return "无法识别该设备操作";
    const UsbRouting previous = usbRouting;
    const char *error = requestControl({command});
    if (error) return error;
    if (command != WebCommandKind::Pause && (!preferencesReady ||
            devicePreferences.putBool("usb_auto", command == WebCommandKind::Resume) == 0)) {
        usbRouting = previous;
        return "USB 转发偏好保存失败";
    }
    webPianoStatus(out);
    return nullptr;
}





// --- Web server setup ---
void startWebManagement() {
    incomingControls = xQueueCreate(1, sizeof(WebCommand));
    controlResults = xQueueCreate(1, sizeof(const char *));
    if (!incomingControls || !controlResults) {
        Serial0.println("WEB_CONTROL_INIT_ERR");
        return;
    }
    const WebHooks hooks{webApplyConfig, webDeviceStatus, webPianoStatus, isPlaying,
                          webControl, webOpenRecording, [](bool enabled) {
                              songLibrary.begin(enabled);
                              recorder.begin(enabled, &songLibrary);
                          }, webApplyScenes, [] { return activeScene.load(); }, webOpenSong, webUploadSong, webPreviewSong,
                          [] {
                              // OTA only needs local playback/follow and recording to be idle.
                              // Free-play notes, App cues or a held pedal must not block the update.
                              return playbackState == PlaybackState::Playing ||
                                     strcmp(recorder.status(millis()).state, "idle") != 0;
                          },
                          webExportLibrary, webRestoreLibrary, [](FirmwareUpdateProgress progress) {
                              WebCommand command{WebCommandKind::FirmwareIndicator};
                              command.firmwareProgress = progress;
                              return requestControl(command);
                          },
                          [] { ledStrip.beginFirmwareFlash(); }, [] { ledStrip.endFirmwareFlash(); }};
    if (!startS3Web(hooks)) Serial0.println("WEB_INIT_ERR");
}
