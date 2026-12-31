// PianoGlint firmware entry point.
//
// Wires the USB host, BLE MIDI bridge, light engine, web server and song
// player together and runs the cooperative main loop that services them.

#include <Arduino.h>
#include <BLEDevice.h>
#include <EspUsbHost.h>
#include <Preferences.h>
#include <esp_heap_caps.h>
#include <esp_ota_ops.h>
#include <atomic>
#include <memory>
#include <new>
#include "src/device_actions.h"
#include "src/device_state.h"
#include "src/web_api.h"
#include "src/ble_midi.h"
#include "src/led_strip.h"
#include "src/onboard_led.h"
#include "src/midi_flow.h"
#include "src/recording.h"
#include "src/midi_library.h"
#include "src/midi_monitor.h"
#include "src/piano_keys.h"
#include "src/piano_roll.h"
#include "src/playback.h"
#include "src/rhythm_practice.h"
#include "src/practice_metronome.h"
#include "src/web_server.h"
#include "src/web_config.h"
#include "src/http_probe.h"
#include "src/firmware_version.h"

constexpr char serviceUuid[] = "03b80e5a-ede8-4b33-a751-6ce34ec4c700";
constexpr char midiUuid[] = "7772e5db-3868-4112-a1a9-f2669d106bf3";
constexpr uint8_t identityReply[]{0x80, 0x80, 0xf0, 0x4d, 0x4f, 0x4f, 0x4f, 0, 0, 0x80, 0xf7};

// A saved Wi-Fi network that keeps failing blinks red on the strip's last pixel
// and on the onboard LED, so a missing management page has a visible cause at
// the piano. The Wi-Fi state is sampled at 4 Hz to keep the web lock cheap.
bool networkSignalActive(uint32_t now) {
    static uint32_t checkedAt = 0;
    static bool down = false;
    if (now - checkedAt >= 250) {
        checkedAt = now;
        down = networkUnreachable();
    }
    const uint32_t phase = now % 2400;
    return down && (phase < 120 || (phase >= 260 && phase < 380));
}



// --- MIDI queues and forwarding ---
void raiseMaximum(std::atomic<unsigned> &maximum, unsigned value) {
    unsigned previous = maximum.load();
    while (value > previous && !maximum.compare_exchange_weak(previous, value)) {}
}

void enqueueMidi(QueueHandle_t queue, MidiQueueStats &stats, std::atomic<uint16_t> &missing,
                 MidiMessage message, uint32_t now);
void enqueueMidi(QueueHandle_t queue, MidiQueueStats &stats, std::atomic<uint16_t> &missing,
                 MidiMessage message, uint32_t now) {
    const TimedMidi event{message, now};
    if (canQueueMidi(message, uxQueueSpacesAvailable(queue)) && xQueueSend(queue, &event, 0) == pdTRUE) {
        raiseMaximum(stats.peak, uxQueueMessagesWaiting(queue));
        return;
    }
    ++stats.drops;
    if (isMidiRelease(message)) {
        ++stats.releaseDrops;
        missing.fetch_or(1U << (message.status & 0x0f));
    }
}

enum class LightSource : uint8_t { App, Piano, Cue, Clear };
struct LightEvent {
    LightSource source;
    MidiMessage message{};
    LightCommand command{};
    uint32_t receivedAt = 0;
};

void enqueueLight(LightEvent event);
void enqueueLight(LightEvent event) {
    if (xQueueSend(toLights, &event, 0) == pdTRUE) return;
    ++lightDrops;
    lostLightEvent = true;
}

bool notifyMidi(uint16_t client, const uint8_t *packet, size_t length) {
    auto *buffer = ble_hs_mbuf_from_flat(packet, length);
    return buffer && ble_gatts_notify_custom(client, midi->getHandle(), buffer) == 0;
}

// The app sends note lengths as light cues, not as MIDI note-off. Keep the
// velocity from the preceding note-on so a recorded audition keeps the same
// dynamics as the app display instead of flattening every cue to 100.
constexpr uint32_t appVelocityWindowMs = 30;
uint8_t appNoteVelocity[128]{};
uint32_t appNoteVelocityAt[128]{};

uint8_t appCueVelocity(uint8_t note, uint32_t now) {
    const uint32_t at = appNoteVelocityAt[note];
    return at && now - at <= appVelocityWindowMs ? appNoteVelocity[note] : 100;
}

void clearAppVelocities() {
    for (size_t i = 0; i < 128; ++i) appNoteVelocityAt[i] = 0;
}

// Synthesia multiplexes key lights (note_on velocity 1) and sound on one MIDI
// port. Its first guide note switches the BLE-MIDI App link to that split for
// the rest of the connection; 弹琴吧 keeps its own SysEx cue protocol.
void resetSynthesia() {
    portENTER_CRITICAL(&synthesiaLock);
    synthesiaRouter.reset();
    synthesiaSession = false;
    portEXIT_CRITICAL(&synthesiaLock);
}

void forwardSynthesiaMessage(const MidiMessage &message, uint32_t now) {
    SynthesiaRoute route;
    portENTER_CRITICAL(&synthesiaLock);
    route = synthesiaRouter.fromApp(message, now);
    portEXIT_CRITICAL(&synthesiaLock);
    if (route.toPiano && usbRouting == UsbRouting::Enabled)
        enqueueMidi(toPiano, usbQueueStats, missingUsbReleases, message, now);
    if (route.cueOn) {
        const LightCommand cue{false, message.first, SynthesiaRouter::lightCode(route.cueGroup)};
        enqueueLight({LightSource::Cue, {}, cue, now});
    }
    for (uint8_t i = 0; i < route.cueOffCount; ++i)
        enqueueLight({LightSource::Cue, {}, LightCommand{false, route.cueOffs[i], 0}, now});
    if (route.toLights) enqueueLight({LightSource::App, message, {}, now});
}

void receiveAppMidi(BleMidiDecoder &input, const uint8_t *packet, size_t size) {
    const uint32_t now = millis();
    input.receive(packet, size,
        [now](const MidiMessage &message) {
            lastMidiActivity = now;
            if (playbackState == PlaybackState::Playing) appTookOver = true;
            monitor.add(MidiMonitor::Source::App, message, now);
            if (!synthesiaSession.load() && (message.status & 0xf0) == 0x90 && message.second == 1) {
                portENTER_CRITICAL(&synthesiaLock);
                synthesiaSession = true;
                portEXIT_CRITICAL(&synthesiaLock);
            }
            if (synthesiaSession.load()) {
                forwardSynthesiaMessage(message, now);
                return;
            }
            if ((message.status & 0xf0) == 0x90 && message.second)
                appNoteVelocity[message.first] = message.second, appNoteVelocityAt[message.first] = now;
            // App playback pedal arrives as standard CC64. Record it on the cue
            // channel so a saved audition keeps the sustain it was played with,
            // without touching the physical piano's channels.
            if ((message.status & 0xf0) == 0xb0 && message.first == 64)
                recorder.feed({uint8_t(0xb0 | 15), 64, message.second}, now);
            if (usbRouting == UsbRouting::Enabled)
                enqueueMidi(toPiano, usbQueueStats, missingUsbReleases, message, now);
            enqueueLight({LightSource::App, message, {}, now});
        }, [] { needsIdentityReply = true; },
        [now](LightCommand command) {
            if (playbackState == PlaybackState::Playing) appTookOver = true;
            if (!command.clear) ++cueEvents;
            // The app sends note lengths as light cues, not as MIDI note-off.
            // Record the cue on a dedicated channel so an App audition can be saved
            // without stealing the physical piano's channels.
            if (command.clear) recorder.releaseChannel(15, now);
            else {
                const bool on = (command.code & 0x0f) != 0;
                recorder.feed({uint8_t((on ? 0x90 : 0x80) | 15), command.note,
                               uint8_t(on ? appCueVelocity(command.note, now) : 0)}, now);
            }
            enqueueLight({LightSource::Cue, {}, command, now});
        });
}

class ConnectionCallbacks : public BLEServerCallbacks {
    void onConnect(BLEServer *server, ble_gap_conn_desc *connection) override {
        appConnected = true;
        server->updateConnParams(connection->conn_handle, 9, 12, 0, 200);
        Serial0.println("BLE_CONNECTED");
    }
    void onMtuChanged(BLEServer *, ble_gap_conn_desc *, uint16_t mtu) override {
        appMtu = mtu;
    }
    void onDisconnect(BLEServer *) override {
        appConnected = false;
        appMtu = 23;
        subscriber = BLE_HS_CONN_HANDLE_NONE;
        needsIdentityReply = false;
        decoder.reset();
        resetSession = true;
        resetSynthesia();
        recorder.releaseChannel(15, millis());
        clearAppVelocities();
        BLEDevice::startAdvertising();
        Serial0.println("BLE_DISCONNECTED");
    }
};

class MidiCallbacks : public BLECharacteristicCallbacks {
    void onSubscribe(BLECharacteristic *, ble_gap_conn_desc *connection, uint16_t enabled) override {
        subscriber = enabled ? connection->conn_handle : BLE_HS_CONN_HANDLE_NONE;
        needsIdentityReply = enabled != 0;
        decoder.reset();
        resetSynthesia();
        enqueueLight({LightSource::Clear});
        Serial0.printf("BLE_NOTIFICATIONS %u\n", enabled != 0);
    }

    void onWrite(BLECharacteristic *characteristic) override {
        const String packet = characteristic->getValue();
        receiveAppMidi(decoder, reinterpret_cast<const uint8_t *>(packet.c_str()), packet.length());
    }

};

ConnectionCallbacks connectionCallbacks;
MidiCallbacks midiCallbacks;



// --- Notes currently sounding ---
uint32_t sounding[16][4]{};
bool soundingNotes = false;
uint16_t sustainDown = 0, sostenutoDown = 0;

void clearSounding() {
    memset(sounding, 0, sizeof(sounding));
    sustainDown = sostenutoDown = 0;
    soundingNotes = false;
}

void trackSounding(const uint8_t *bytes, size_t length) {
    for (size_t i = 0; i < length; i += 4) {
        const uint8_t status = bytes[i + 1];
        const uint8_t kind = status & 0xf0;
        auto &channel = sounding[status & 0x0f];
        const uint16_t channelMask = 1U << (status & 0x0f);
        const uint8_t note = bytes[i + 2];
        if (kind == 0x90 && bytes[i + 3]) channel[note / 32] |= 1UL << (note % 32);
        else if (kind == 0x80 || kind == 0x90) channel[note / 32] &= ~(1UL << (note % 32));
        else if (kind == 0xb0) {
            if (note == 64 || note == 66) {
                uint16_t &pedal = note == 64 ? sustainDown : sostenutoDown;
                if (bytes[i + 3] >= 64) pedal |= channelMask;
                else pedal &= ~channelMask;
            } else if (note == 121) {
                sustainDown &= ~channelMask;
                sostenutoDown &= ~channelMask;
            } else if (note == 120 || note == 123) {
                memset(channel, 0, sizeof(channel));
            }
        }
    }
    soundingNotes = false;
    for (const auto &channel : sounding) {
        for (auto notes : channel) soundingNotes |= notes != 0;
    }
}


// --- Playback and scene helpers ---
bool isPlaying() {
    const uint32_t last = lastMidiActivity.load();
    return playbackState == PlaybackState::Playing || playing.load() ||
           uxQueueMessagesWaiting(toPiano) != 0 || (last && millis() - last < 750);
}


const char *requestControl(const WebCommand &command) {
    if (xQueueSend(incomingControls, &command, pdMS_TO_TICKS(100)) != pdTRUE)
        return "设备正忙，请重试";
    const char *error = nullptr;
    xQueueReceive(controlResults, &error, portMAX_DELAY);
    return error;
}


// --- Practice cues ---







bool startBleBridge() {
    appConnected = false;
    appMtu = 23;
    subscriber = BLE_HS_CONN_HANDLE_NONE;
    midi = nullptr;
    BLEDevice::init("PianoGlint");
    BLESecurity::setAuthenticationMode(true, false, false);
    BLESecurity::setCapability(BLE_HS_IO_NO_INPUT_OUTPUT);
    BLEDevice::setMTU(185);
    auto *server = BLEDevice::createServer();
    if (!server) {
        Serial0.println("BLE_SERVER_FAILED");
        return false;
    }
    server->setCallbacks(&connectionCallbacks);
    auto *service = server->createService(serviceUuid);
    if (!service) {
        Serial0.println("BLE_SERVICE_FAILED");
        return false;
    }
    midi = service->createCharacteristic(midiUuid,
        BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE |
        BLECharacteristic::PROPERTY_WRITE_NR | BLECharacteristic::PROPERTY_NOTIFY);
    midi->setCallbacks(&midiCallbacks);
    service->start();
    auto *advertising = BLEDevice::getAdvertising();
    advertising->addServiceUUID(serviceUuid);
    advertising->setScanResponse(true);
    const bool ready = advertising->start();
    Serial0.println(ready ? "BRIDGE_ADVERTISING PianoGlint" : "BLE_ADVERTISING_FAILED");
    return ready;
}

void stopBleBridge() {
    appConnected = false;
    appMtu = 23;
    subscriber = BLE_HS_CONN_HANDLE_NONE;
    midi = nullptr;
    BLEDevice::deinit(true);
}

// --- Arduino entry points ---
void setup() {
    Serial0.setTxBufferSize(512);
    Serial0.begin(115200);
    Serial0.printf("BOOT version=%s slot=%s\n", pianoGlintVersion,
                   esp_ota_get_running_partition() ? esp_ota_get_running_partition()->label : "?");
    Serial0.printf("PSRAM bytes=%lu\n", static_cast<unsigned long>(ESP.getPsramSize()));
    toPiano = xQueueCreate(midiQueueCapacity, sizeof(TimedMidi));
    toClient = xQueueCreate(midiQueueCapacity, sizeof(TimedMidi));
    toLights = xQueueCreate(256, sizeof(LightEvent));
    if (!toPiano || !toClient || !toLights) {
        Serial0.println("QUEUE_INIT_FAILED");
        return;
    }
    Serial0.println(pianoLights.selfTestEffects() ? "SELFTEST_EFFECTS OK" : "SELFTEST_EFFECTS FAIL");
    ledReady = ledStrip.begin();
    if (!ledReady) lastError = "LED_INIT_ERR";
    preferencesReady = devicePreferences.begin("pgl-device");
    if (preferencesReady && !devicePreferences.getBool("usb_auto", true)) usbRouting = UsbRouting::Disabled;
    onboardLedBegin();
    usb.onMidiMessage([](const EspUsbHostMidiMessage &event) {
        if (usbRouting != UsbRouting::Enabled) return;
        if (event.status < 0x80 || event.status > 0xef) return;
        ++pianoEvents;
        const MidiMessage message{event.status, event.data1, event.data2};
        const uint32_t now = millis();
        lastMidiActivity = now;
        portENTER_CRITICAL(&pianoKeysLock);
        pianoKeys.feed(message);
        portEXIT_CRITICAL(&pianoKeysLock);
        portENTER_CRITICAL(&synthesiaLock);
        synthesiaRouter.fromPiano(message);
        portEXIT_CRITICAL(&synthesiaLock);
        monitor.add(MidiMonitor::Source::Piano, message, now);
        recorder.feed(message, now);
        enqueueLight({LightSource::Piano, message, {}, now});
        if (subscriber != BLE_HS_CONN_HANDLE_NONE)
            enqueueMidi(toClient, bleQueueStats, missingBleReleases, message, now);
    });
    usb.onDeviceConnected([](const EspUsbHostDeviceInfo &event) {
        if (!event.isHub) ++attachedUsb;
        updateUsbPianoName();
    });
    usb.onDeviceDisconnected([](const EspUsbHostDeviceInfo &event) {
        if (!event.isHub && attachedUsb) --attachedUsb;
        updateUsbPianoName();
    });
    usbHostStarted = usb.begin();
    if (!usbHostStarted) {
        Serial0.printf("USB_ERROR %s\n", usb.lastErrorName());
        lastError = "USB_HOST_START_ERR";
    }
    startBleBridge();
    pianoLights.startAnimation(millis());
    startWebManagement();
}

int readConsole(uint32_t now, bool pianoReady) {
    // A local serial fixture can run the same decoder/USB path without a BLE central.
    static BleMidiDecoder replayDecoder;
    static uint8_t packet[512];
    static size_t length = 0;
    static int highNibble = -1;
    static bool receiving = false, bad = false;
    static uint32_t lastByte = 0;
    if (receiving && now - lastByte > 1000) {
        receiving = false;
        replayDecoder.reset();
    }
    for (unsigned i = 0; i < 96 && Serial0.available(); ++i) {
        const int byte = Serial0.read();
        if (!receiving) {
            if (byte != 'r') return byte;
            receiving = true;
            bad = false;
            length = 0;
            highNibble = -1;
        } else if (byte == '\n') {
            receiving = false;
            if (bad || highNibble >= 0 || length < 2 || !pianoReady || appConnected) {
                replayDecoder.reset();
                Serial0.println("MIDI_REPLAY_REJECTED");
            } else {
                receiveAppMidi(replayDecoder, packet, length);
                Serial0.printf("MIDI_REPLAY size=%u\n", unsigned(length));
            }
            return -1;
        } else if (byte != '\r') {
            const int value = byte >= '0' && byte <= '9' ? byte - '0' :
                              byte >= 'a' && byte <= 'f' ? byte - 'a' + 10 : -1;
            if (value < 0 || length == sizeof(packet)) bad = true;
            else if (highNibble < 0) highNibble = value;
            else {
                packet[length++] = (highNibble << 4) | value;
                highNibble = -1;
            }
        }
        lastByte = now;
    }
    return -1;
}


// --- Light updates ---
void updateLights(uint32_t now, bool pianoReady) {
    static uint32_t testStarted = 0;
    static bool testing = false;
    const int serialCommand = readConsole(now, pianoReady);
    if (serialCommand == 'l') {
        testStarted = now;
        testing = true;
        Serial0.println("LED_TEST A0=red C4=blue C8=amber");
    } else if (serialCommand == 'w') {
        if (xTaskCreatePinnedToCore(probeWeb, "pgl-web-test", 6144, nullptr, 1, nullptr, 0) != pdPASS)
            Serial0.println("WEB_SELFTEST task unavailable");
    } else if (serialCommand == 's') {
        if (xTaskCreatePinnedToCore(probeWeb, "pgl-web-stop", 6144, &stopSoundRequested, 1, nullptr, 0) != pdPASS)
            Serial0.println("WEB_STOP_TEST task unavailable");
    } else if (serialCommand == 'm' && pianoReady && !isPlaying()) {
        if (xTaskCreatePinnedToCore(probeMusic, "pgl-music-test", 8192, nullptr, 1, nullptr, 0) != pdPASS)
            Serial0.println("MUSIC_SELFTEST task unavailable");
    }
    if (testing && now - testStarted >= 2000) testing = false;
    const bool following = localSong && playbackFollow;
    const bool rhythm = following && playbackRhythm;
    const bool waitWithBacking = following && !rhythm && playbackBacking;
    if (waitWithBacking && !repeatAfterSilence && playbackTimeline.waiting(now) && !waitCueShown) {
        waitCueShown = true;
        showFollowGroup(now);
    }
    LightEvent event{};
    for (unsigned i = 0; i < 64; ++i) {
        // Leave App events queued until the loop has finished the local session.
        if (localSong) {
            if (xQueuePeek(toLights, &event, 0) != pdTRUE) break;
            if (event.source == LightSource::App || event.source == LightSource::Cue) {
                appTookOver = true;
                break;
            }
        }
        if (xQueueReceive(toLights, &event, 0) != pdTRUE) break;
        testing = false;
        switch (event.source) {
        case LightSource::App: pianoLights.appCueMidi(event.message, now, event.receivedAt); break;
        case LightSource::Piano:
            if (!pianoReady || (following && static_cast<int32_t>(event.receivedAt - followStartedAt) < 0)) break;
            if (sceneTrigger.feed(event.message, following && restartTrigger.matches(event.message))) applyNextScene(now);
            if (following && restartTrigger.feed(event.message) && !endLocalSong && !restartLocalSong)
                requestPracticeRestart(now);
            if (following && (repeatAfterSilence || restartLocalSong)) {
                followTimeline.accept(event.message, false);
                pianoLights.pianoMidi(event.message, now);
            } else if (rhythm) {
                if (playbackTimeline.delayRemaining(event.receivedAt)) followTimeline.accept(event.message, false);
                else {
                    const auto position = playbackTimeline.position(event.receivedAt);
                    if (rhythmPractice.advance(followTimeline, position)) showFollowGroup(now);
                    rhythmPractice.feed(followTimeline, event.message, position);
                }
                pianoLights.pianoMidi(event.message, now);
            } else if (waitWithBacking) {
                pianoLights.pianoMidi(event.message, now);
                if (!playbackTimeline.waiting(event.receivedAt)) followTimeline.accept(event.message, false);
                else if (followTimeline.feed(event.message, false)) {
                    pianoLights.endPracticeCues();
                    waitCueShown = false;
                    playbackTimeline.resumeFromGate(event.receivedAt,
                        followTimeline.complete() ? PlaybackTimeline::noGate : followTimeline.position());
                }
            } else {
                if (following && followTimeline.complete()) break;
                pianoLights.pianoMidi(event.message, now);
                if (following && followTimeline.feed(event.message)) showFollowGroup(now);
            }
            break;
        case LightSource::Cue: pianoLights.command(event.command, now, event.receivedAt); break;
        case LightSource::Clear: if (!localSong) pianoLights.clear(); break;
        }
    }
    if (rhythm && !repeatAfterSilence && !restartLocalSong) {
        // USB callbacks deliver timestamped keys from another task. Give queued
        // presses a chance to be judged before expiring a group on the clock.
        constexpr uint32_t queueGraceMs = 10;
        if (now - followStartedAt >= queueGraceMs && uxQueueMessagesWaiting(toLights) == 0 &&
            !playbackTimeline.delayRemaining(now - queueGraceMs)) {
            const auto position = playbackTimeline.position(now - queueGraceMs);
            rhythmRoundEnded = position == playbackEnd && playbackTimeline.complete(now);
            if (rhythmPractice.advance(followTimeline, position, rhythmRoundEnded)) showFollowGroup(now);
        }
        rhythmEarly = rhythmPractice.results.early;
        rhythmOnTime = rhythmPractice.results.onTime;
        rhythmLate = rhythmPractice.results.late;
        rhythmMissed = rhythmPractice.results.missed;
    }
    const bool networkSignal = networkSignalActive(now);
    // Follow the master brightness but keep a floor so a dim setup still shows
    // the signal; zero brightness stays dark.
    const uint8_t master = pianoLights.settings().brightness;
    const uint8_t signalLevel = master && master < 24 ? 24 : master;
    ledStrip.setStatusPixel(pianoLights, LightRgb{signalLevel, 0, 0}, networkSignal);
    const bool loopActive = playbackState == PlaybackState::Playing && playbackRepeats;
    pianoLights.setLoopMarker(loopActive, loopActive && loopPulsedAt && now - loopPulsedAt < 220);
    if (playbackFollow && loopActive && (playbackRhythm || playbackBacking)) {
        const uint32_t position = playbackTimeline.position(now);
        const uint32_t next = followTimeline.nextPosition();
        pianoLights.setUpcomingApproach(next > position ? next - position : 0);
    }
    LightBeat beat;
    if (playbackBeatVisual && playbackRhythm && playbackState == PlaybackState::Playing) {
        const auto phase = practiceMetronome.phase(now);
        if (phase.running) {
            if (phase.countIn && phase.hasBeat) {
                beat.countIn = true;
                beat.index = phase.index;
                beat.total = phase.intro;
                beat.accent = phase.accent;
            } else if (phase.hasBeat && phase.sinceMs < 160) {
                beat.pulse = static_cast<uint8_t>(100 - phase.sinceMs * 100 / 160);
                beat.accent = phase.accent;
            }
        }
    }
    pianoLights.setBeat(beat);
    ledStrip.refresh(pianoLights, now, testing);
    playing = pianoLights.busy(now) || soundingNotes || sustainDown || sostenutoDown;
    wrongNotes = pianoLights.wrongCount();
    ledFailures = ledStrip.errors;
}

// Conditions the onboard status LED renders, as the module's priority list.
uint16_t onboardLedActive(uint32_t now) {
    static uint32_t sampledAt = 0;
    static uint16_t sampled = 0;
    if (now - sampledAt >= 250) {
        sampledAt = now;
        uint16_t active = now < 2500 ? ledActiveBoot : 0;
        switch (deviceWifiState()) {
        case DeviceWifiState::Connected: active |= ledActiveConnected; break;
        case DeviceWifiState::Hotspot: active |= ledActiveHotspot; break;
        case DeviceWifiState::Failing: active |= ledActiveFailing; break;
        default: active |= ledActiveConnecting; break;
        }
        if (usbEndpointReady && usbRouting == UsbRouting::Enabled) active |= ledActivePiano;
        if (firmwareUpdating) active |= ledActiveUpdate;
        if (appConnected) active |= ledActiveApp;
        if (playbackState == PlaybackState::Playing) active |= ledActivePlaying;
        if (strcmp(recorder.status(now).state, "recording") == 0) active |= ledActiveRecording;
        sampled = active;
    }
    return sampled;
}

void loop() {
    const uint32_t ledNow = millis();
    onboardLedUpdate(ledNow, onboardLedActive(ledNow));
    if (!midi) { delay(100); return; }
    applyWebCommands(millis());
    const bool physicalReady = usbHostStarted && usb.midiReady();
    usbEndpointReady = physicalReady;
    const bool ready = physicalReady && usbRouting == UsbRouting::Enabled;
    sessionUpdate(ready);
    uint8_t output[64]{};
    if (physicalReady && silencePending && millis() - lastSilenceAttempt >= 20) {
        lastSilenceAttempt = millis();
        const auto batch = makeMidiSilence(silencePending, output, sizeof(output));
        if (usb.midiSend(output, batch.bytes)) {
            silencePending &= ~batch.channels;
            ++silenceCount;
        } else {
            ++usbFailures;
            lastError = "USB_SILENCE_FAIL";
            if (repeatAfterSilence) sessionFinishSong(PlaybackState::Error, "无法清理循环末尾的 MIDI 音符，已停止播放");
        }
    }
    const uint16_t client = subscriber;
    if (client != BLE_HS_CONN_HANDLE_NONE && needsIdentityReply.exchange(false)) {
        if (notifyMidi(client, identityReply, sizeof(identityReply))) {
            Serial0.println("APP_IDENTITY_SENT");
        } else {
            ++bleFailures;
            lastError = "BLE_IDENTITY_FAIL";
        }
    }
    TimedMidi timed{};
    size_t length = 0;
    uint16_t sentChannels = 0;
    const auto append = [&](MidiMessage message) {
        output[length++] = message.status >> 4;
        output[length++] = message.status;
        output[length++] = message.first;
        output[length++] = message.second;
        sentChannels |= 1U << (message.status & 0x0f);
    };
    const bool followBatch = playbackFollow;
    const bool backing = playbackBacking;
    const bool fileBatch = localSong && (!followBatch || playbackRhythm || backing) &&
        ready && !silencePending && !repeatAfterSilence;
    if (fileBatch) {
        const uint32_t now = millis();
        MidiMessage pedal;
        while (backing && !playbackTimeline.delayRemaining(now) && length < sizeof(output) && backingPedal.takeRestore(pedal))
            append(pedal);
        for (unsigned i = 0; i < 64 && length < sizeof(output); ++i) {
            const auto *event = playbackTimeline.takeDueEvent(*localSong, now);
            if (!event) break;
            if (!followBatch || (backing && (isBackingNote(*event, localPart) || backingPedal.allows(event->message))))
                append(event->message);
        }
    } else if (!localSong) {
        while ((!physicalReady || !silencePending) && length < sizeof(output) &&
               xQueueReceive(toPiano, &timed, 0) == pdTRUE) {
            raiseMaximum(usbQueueStats.waitMax, millis() - timed.queuedAt);
            append(timed.message);
        }
    }
    if (length) {
        if (ready && usb.midiSend(output, length)) {
            usbSent += length / 4;
            usedChannels |= sentChannels;
            trackSounding(output, length);
            if (fileBatch) {
                const uint32_t at = millis();
                for (size_t i = 0; i < length; i += 4) {
                    const MidiMessage event{output[i + 1], output[i + 2], output[i + 3]};
                    if (!followBatch) pianoLights.appMidi(event, at);
                    monitor.add(MidiMonitor::Source::File, event, at);
                }
            }
        } else {
            usbFailures += length / 4;
            lastError = ready ? "USB_SEND_FAIL" : "USB_WAITING";
            silencePending |= usedChannels | sentChannels;
            usedChannels = 0;
            clearSounding();
            if (fileBatch) sessionFinishSong(PlaybackState::Error, "USB MIDI 发送失败，已停止播放");
            if (ready) {
                ++usbRecoveryCount;
                xQueueReset(toPiano);
            }
        }
    }
    const uint16_t missedReturn = missingBleReleases.exchange(0);
    if (missedReturn) {
        xQueueReset(toClient);
        bleSilencePending |= bleUsedChannels | missedReturn;
        bleUsedChannels = 0;
        lastError = "BLE_RELEASE_QUEUE_FULL";
    }
    static uint32_t lastBleSilence = 0;
    if (client != BLE_HS_CONN_HANDLE_NONE && bleSilencePending && millis() - lastBleSilence >= 20) {
        lastBleSilence = millis();
        const uint8_t channel = __builtin_ctz(bleSilencePending);
        const uint8_t status = 0xb0 | channel;
        const uint16_t time = millis() & 0x1fff;
        const uint8_t high = 0x80 | (time >> 7), low = 0x80 | (time & 0x7f);
        const uint8_t clear[]{high, low, status, 64, 0, low, status, 66, 0, low, status, 120, 0};
        if (notifyMidi(client, clear, sizeof(clear))) bleSilencePending &= ~(1U << channel);
        else ++bleFailures;
    }
    for (unsigned i = 0; !bleSilencePending && i < 8 && xQueueReceive(toClient, &timed, 0) == pdTRUE; ++i) {
        const uint16_t client = subscriber;
        if (client == BLE_HS_CONN_HANDLE_NONE) continue;
        const auto message = timed.message;
        raiseMaximum(bleQueueStats.waitMax, millis() - timed.queuedAt);
        const uint16_t ms = timed.queuedAt & 0x1fff;
        const uint8_t packet[]{uint8_t(0x80 | (ms >> 7)), uint8_t(0x80 | (ms & 0x7f)),
            message.status, message.first, message.second};
        if (notifyMidi(client, packet, 3 + midiDataSize(message.status))) {
            ++bleSent;
            bleUsedChannels |= 1U << (message.status & 0x0f);
        } else {
            ++bleFailures;
            lastError = "BLE_NOTIFY_FAIL";
            if (isMidiRelease(message)) {
                ++bleQueueStats.releaseDrops;
                missingBleReleases.fetch_or(1U << (message.status & 0x0f));
                break;
            }
        }
    }
    updateLights(millis(), ready);
    recorder.tick(millis());
    static uint32_t lastReport = 0;
    if (millis() - lastReport >= 1000) {
        lastReport = millis();
        Serial0.printf("BRIDGE_COUNTS to_usb=%u usb_fail=%u piano_in=%u to_ble=%u ble_fail=%u queue_drop=%u cue_in=%u led_frames=%u led_fail=%u led_drop=%u\n",
                       usbSent.load(), usbFailures.load(), pianoEvents.load(), bleSent.load(), bleFailures.load(),
                       usbQueueStats.drops.load() + bleQueueStats.drops.load(), cueEvents.load(),
                       ledStrip.frames, ledStrip.errors, lightDrops.load());
        Serial0.printf("MIDI_FLOW usb_peak=%u usb_wait_ms=%u usb_drop=%u usb_release_drop=%u ble_peak=%u ble_wait_ms=%u ble_drop=%u ble_release_drop=%u usb_recoveries=%u stop_requests=%u silence_groups=%u\n",
                       usbQueueStats.peak.load(), usbQueueStats.waitMax.load(), usbQueueStats.drops.load(), usbQueueStats.releaseDrops.load(),
                       bleQueueStats.peak.load(), bleQueueStats.waitMax.load(), bleQueueStats.drops.load(), bleQueueStats.releaseDrops.load(),
                       usbRecoveryCount.load(), stopCount.load(), silenceCount.load());
    }
    delay(1);
}
